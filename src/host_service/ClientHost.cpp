/**
 * @file ClientHost.cpp
 * @ingroup vmxdeck_host_service
 * @brief Serves wire clients over serial, TCP and WebSocket from one shared
 *        mixer.
 */

/* ==== Application Includes ================================================ */
#include "HostStatusModel.h"
#include "HostWorker.h"
#include <vmxdeck/host_service/ClientHost.h>
#include <vmxdeck/secure_identity/secure_identity.h>

/* ==== Library Includes ==================================================== */
#include <embr/link/secure/SecureHostTransport.h>
#include <embr/link/serial/SerialPortWatcher.h>
#include <embr/link/serial/SerialTransport.h>
#include <embr/link/transport/TcpListener.h>
#include <vmx/VolumeMixer.h>
#include <vmxdeck/host_service/DeckFirmwareUpdate.h>
#include <vmxdeck/server/ServerSession.h>
#include <vmxdeck/server/VmxBridge.h>
#include <vmxdeck/web_service/WebListener.h>
#include <vmxdeck/wire_protocol/usb_identity.h>
#include <vmxdeck/wire_protocol/vmx_serial_if.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace vmxdeck::host_service
{

/* ==== Internal Types ====================================================== */

namespace
{

/** @brief One client's session, and the serial port it is pinned to. */
struct ClientEntry
{
    ClientKind                                      kind = ClientKind::Serial;
    std::string                                     portPath;
    std::string                                     pairedDeviceId;
    std::unique_ptr<vmxdeck::server::ServerSession> pSession;
};

FirmwareUpdateStep firmwareUpdateStep(const DeckUpdateProgress &progress);
uint8_t            firmwareUpdatePercent(const DeckUpdateProgress &progress);

} // namespace

struct ClientHost::Impl
{
    std::shared_ptr<vmx::VolumeMixer>              pMixer;
    ClientHostConfig                               config; // worker-owned
    const std::function<void(const std::string &)> logFn;
    HostStatusModel                                model{kMaxQueuedEvents};
    std::atomic<bool>                              bRunning{false};
    /** Shared by every session, so epochs never repeat while the host
        lives (a client can tell a new session from an old one). */
    std::atomic<uint32_t> epochCounter{0U};

    // Worker-owned.
    std::unique_ptr<embr::link::SerialPortWatcher>     pWatcher;
    std::unique_ptr<embr::link::TcpListener>           pListener;
    std::unique_ptr<vmxdeck::web_service::WebListener> pWebListener;
    uint64_t serialGeneration = 0U; /**< Bumped when the source stops, so
                                         callbacks still queued are ignored. */
    uint64_t tcpGeneration    = 0U;
    uint64_t webGeneration    = 0U;
    uint64_t nextClientId     = 1U;

    /** Guards clients (written on the worker, read by snapshot()). */
    mutable std::mutex              clientsMutex;
    std::map<uint64_t, ClientEntry> clients;

    // Declared last: destroyed first, so no task outlives the members above.
    HostWorker worker;

    /** @brief The firmware update's thread; `bUpdating` while it runs (the
     *         serial source stays paused). */
    std::thread       updateThread;
    std::atomic<bool> bUpdating{false};

    Impl(
        std::shared_ptr<vmx::VolumeMixer> pSharedMixer,
        ClientHostConfig                  cfg
    )
    : pMixer(std::move(pSharedMixer)), config(std::move(cfg)),
      logFn(config.logCallback)
    {
    }

    void log(const std::string &line) const;

    // ---- On the worker ----
    void startSerial();
    bool
    startFirmwareUpdate(uint64_t clientId, const embr::boot::Package &package);
    void runFirmwareUpdate(
        DeckFirmwareUpdateConfig   cfg,
        const embr::boot::Package &package,
        FirmwareUpdateStatus       status
    );
    /** @param bReportOff False when a restart follows (no passing `Off`). */
    void stopSerial(bool bReportOff = true);
    bool startTcp();
    /** @param bReportOff False when a restart follows (no passing `Off`). */
    void stopTcp(bool bReportOff = true);
    bool startWeb();
    /** @param bReportOff False when a restart follows (no passing `Off`). */
    void stopWeb(bool bReportOff = true);
    void onSerialPortAdded(const embr::link::SerialPortInfo &info);
    void onSerialPortRemoved(const std::string &path);
    /** @brief Adds a single-use network client (TCP or web). */
    void onNetworkAccepted(
        ClientKind                              kind,
        std::shared_ptr<embr::link::ITransport> pTransport
    );
    void onSessionStatus(
        uint64_t                                    id,
        const vmxdeck::server::ServerSessionStatus &status
    );
    /** @brief Creates, registers and starts a client's session. */
    void addClient(
        ClientStatus                            status,
        std::string                             portPath,
        std::shared_ptr<embr::link::ITransport> pTransport
    );
    /** @brief Stops and forgets client @p id. */
    void removeClient(uint64_t id);
    void removeClientsOfDevice(const std::string &deviceId);
    /** @brief Stops and forgets every client of @p kind. */
    void removeClients(ClientKind kind);
    /** @brief Recomputes the serial source's state from its clients. */
    void                      refreshSerialState();
    [[nodiscard]] std::string serialEndpoint() const;
};

/* ==== Public Function Implementations ===================================== */

embr::link::SerialMatchCriteria
vmxDeckDeviceCriteria()
{
    return {
        .manufacturer = VMXDECK_USB_MANUFACTURER_STR,
        .product      = VMXDECK_USB_PRODUCT_STR,
        .serialPrefix = VMXDECK_USB_SERIAL_PREFIX_STR,
    };
}

ClientHost::ClientHost
(
    std::shared_ptr<vmx::VolumeMixer> pMixer,
    ClientHostConfig                  config
)
{
    if (!pMixer)
    {
        throw std::invalid_argument("ClientHost needs a mixer");
    }
    m_pImpl = std::make_unique<Impl>(std::move(pMixer), std::move(config));
    if (m_pImpl->config.pPairing)
    {
        m_pImpl->config.pPairing->setChangeCallback(
            [pImpl = m_pImpl.get()] { pImpl->model.notifyPairingChanged(); }
        );
    }
}

ClientHost::~ClientHost()
{
    try
    {
        if (m_pImpl->config.pPairing)
        {
            m_pImpl->config.pPairing->setChangeCallback({});
        }
        stop();
        if (m_pImpl->updateThread.joinable())
        {
            m_pImpl->updateThread.join();
        }
        m_pImpl->worker.shutdown();
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Destructor must never propagate exceptions.
    }
}

bool
ClientHost::start()
{
    bool bOk = true;
    m_pImpl->worker.run(
        [this, &bOk]
        {
            if (m_pImpl->bRunning.exchange(true))
            {
                return;
            }
            m_pImpl->startSerial();
            const bool bTcpOk = m_pImpl->startTcp();
            const bool bWebOk = m_pImpl->startWeb();
            bOk               = bTcpOk && bWebOk;
        }
    );
    return bOk;
}

void
ClientHost::stop()
{
    m_pImpl->worker.run(
        [this]
        {
            if (!m_pImpl->bRunning.exchange(false))
            {
                return;
            }
            m_pImpl->stopSerial();
            m_pImpl->stopTcp();
            m_pImpl->stopWeb();
        }
    );
}

void
ClientHost::runHousekeeping()
{
    if (!m_pImpl->bRunning.load())
    {
        return;
    }
    m_pImpl->worker.run(
        [this]
        {
            if (!m_pImpl->bRunning.load())
            {
                return;
            }
            std::vector<vmxdeck::server::ServerSession *> sessions;
            {
                const std::scoped_lock lock(m_pImpl->clientsMutex);
                sessions.reserve(m_pImpl->clients.size());
                for (const auto &[id, entry] : m_pImpl->clients)
                {
                    if (entry.pSession)
                    {
                        sessions.push_back(entry.pSession.get());
                    }
                }
            }
            for (auto *pSession : sessions)
            {
                pSession->runHousekeeping();
            }
        }
    );
    // Drain status updates (such as Rejected -> removeClient) posted back to
    // the worker during runHousekeeping().
    m_pImpl->worker.run([] {});
}

bool
ClientHost::isRunning() const
{
    return m_pImpl->bRunning.load();
}

void
ClientHost::setSerialSource
(
    SerialSourceConfig config
)
{
    m_pImpl->worker.run(
        [this, &config]
        {
            const bool bRunning = m_pImpl->bRunning.load();
            if (bRunning)
            {
                m_pImpl->stopSerial(false);
            }
            m_pImpl->config.serial = std::move(config);
            if (bRunning)
            {
                m_pImpl->startSerial();
            }
        }
    );
}

bool
ClientHost::setTcpSource
(
    TcpSourceConfig config
)
{
    bool bOk = true;
    m_pImpl->worker.run(
        [this, &config, &bOk]
        {
            const bool bRunning = m_pImpl->bRunning.load();
            if (bRunning)
            {
                m_pImpl->stopTcp(false);
            }
            m_pImpl->config.tcp = std::move(config);
            if (bRunning)
            {
                bOk = m_pImpl->startTcp();
            }
        }
    );
    return bOk;
}

bool
ClientHost::setWebSource
(
    WebSourceConfig config
)
{
    bool bOk = true;
    m_pImpl->worker.run(
        [this, &config, &bOk]
        {
            const bool bRunning = m_pImpl->bRunning.load();
            if (bRunning)
            {
                m_pImpl->stopWeb(false);
            }
            m_pImpl->config.web = std::move(config);
            if (bRunning)
            {
                bOk = m_pImpl->startWeb();
            }
        }
    );
    return bOk;
}

void
ClientHost::setRequirePairing
(
    bool bRequire
)
{
    m_pImpl->worker.run([this, bRequire]
                        { m_pImpl->config.bRequirePairing = bRequire; });
}

void
ClientHost::setHostKey
(
    std::shared_ptr<const embr::link::HostKey> pKey
)
{
    m_pImpl->worker.run([this, &pKey]
                        { m_pImpl->config.pHostKey = std::move(pKey); });
}

bool
ClientHost::revokePairedDevice
(
    const std::string &deviceId
)
{
    bool bOk = false;
    m_pImpl->worker.run(
        [this, &deviceId, &bOk]
        {
            if (!m_pImpl->config.pPairing)
            {
                return;
            }
            bOk = m_pImpl->config.pPairing->revoke(deviceId);
            m_pImpl->removeClientsOfDevice(deviceId);
        }
    );
    return bOk;
}

bool
ClientHost::approveClient
(
    uint64_t clientId
)
{
    bool bOk = false;
    m_pImpl->worker.run(
        [this, clientId, &bOk]
        {
            vmxdeck::server::ServerSession *pSession = nullptr;
            {
                const std::scoped_lock lock(m_pImpl->clientsMutex);
                const auto             it = m_pImpl->clients.find(clientId);
                if (it != m_pImpl->clients.end())
                {
                    pSession = it->second.pSession.get();
                }
            }
            // Sessions are removed only on this worker, so it stays valid.
            bOk = (pSession != nullptr) && pSession->approvePairing();
        }
    );
    return bOk;
}

ClientHostSnapshot
ClientHost::snapshot() const
{
    auto                   snap = m_pImpl->model.snapshot();
    const std::scoped_lock lock(m_pImpl->clientsMutex);
    for (auto &client : snap.clients)
    {
        const auto it = m_pImpl->clients.find(client.id);
        if ((it != m_pImpl->clients.end()) && it->second.pSession)
        {
            client.stats = it->second.pSession->stats();
        }
    }
    return snap;
}

std::vector<ClientHostEvent>
ClientHost::takeEvents()
{
    return m_pImpl->model.takeEvents();
}

void
ClientHost::setWakeCallback
(
    std::function<void()> callback
)
{
    m_pImpl->model.setWakeCallback(std::move(callback));
}

/* ==== Private Function Implementations ==================================== */

void
ClientHost::Impl::log
(
    const std::string &line
) const
{
    if (logFn)
    {
        logFn(line);
    }
}

bool
ClientHost::updateFirmware
(
    uint64_t                   clientId,
    const embr::boot::Package &package
)
{
    bool bStarted = false;
    m_pImpl->worker.run(
        [this, clientId, &package, &bStarted]
        { bStarted = m_pImpl->startFirmwareUpdate(clientId, package); }
    );
    return bStarted;
}

bool
ClientHost::Impl::startFirmwareUpdate
(
    uint64_t                   clientId,
    const embr::boot::Package &package
)
{
    if (!bRunning.load() || bUpdating.load())
    {
        return false;
    }
    std::string port;
    {
        const std::scoped_lock lock(clientsMutex);
        const auto             it = clients.find(clientId);
        if ((it == clients.end()) || (it->second.kind != ClientKind::Serial))
        {
            return false;
        }
        port = it->second.portPath;
    }
    if (updateThread.joinable())
    {
        updateThread.join(); // the last one, already finished
    }

    FirmwareUpdateStatus status;
    status.step     = FirmwareUpdateStep::Starting;
    status.clientId = clientId;
    status.port     = port;
    status.version  = package.versionString();
    model.setFirmwareUpdate(status);
    log("Firmware update: installing " + status.version + " on " + port);

    bUpdating.store(true);
    stopSerial(false);
    model.setSerial(
        {
            .state    = SerialSourceState::WaitingForDevice,
            .endpoint = serialEndpoint(),
        }
    );

    DeckFirmwareUpdateConfig cfg = config.firmwareUpdate;
    cfg.port                     = port;
    if (!cfg.enumerator)
    {
        cfg.enumerator = config.serial.enumerator;
    }
    updateThread = std::thread(
        [this, cfg = std::move(cfg), pkg = package, status]() mutable
        {
            try
            {
                runFirmwareUpdate(std::move(cfg), pkg, status);
            }
            catch (...) // NOLINT(bugprone-empty-catch): it catches the job's
            {           // own errors; only allocation can get here
            }
        }
    );
    return true;
}

void
ClientHost::Impl::runFirmwareUpdate
(
    DeckFirmwareUpdateConfig   cfg,
    const embr::boot::Package &package,
    FirmwareUpdateStatus       status
)
{
    DeckUpdateResult result;
    try
    {
        DeckFirmwareUpdate job(std::move(cfg));
        result = job.run(
            package,
            [this, &status](const DeckUpdateProgress &progress)
            {
                status.step    = firmwareUpdateStep(progress);
                status.percent = firmwareUpdatePercent(progress);
                model.setFirmwareUpdate(status);
            }
        );
    }
    catch (const std::exception &e)
    {
        result.bOk     = false;
        result.message = e.what();
    }
    status.step =
        result.bOk ? FirmwareUpdateStep::Succeeded : FirmwareUpdateStep::Failed;
    if (result.bOk)
    {
        status.percent = 100U;
    }
    status.message = result.message;
    log("Firmware update: " + result.message);
    model.setFirmwareUpdate(status);

    worker.post(
        [this]
        {
            bUpdating.store(false);
            if (bRunning.load())
            {
                startSerial();
            }
        }
    );
}

void
ClientHost::Impl::startSerial()
{
    if (bUpdating.load())
    {
        return; // paused for a firmware update; it restarts the source
    }
    const auto &cfg = config.serial;
    if (!cfg.bEnabled)
    {
        model.setSerial({.state = SerialSourceState::Off, .endpoint = {}});
        return;
    }
    const auto endpoint = serialEndpoint();
    log("ServerSession started on " + endpoint);
    model.setSerial(
        {.state = SerialSourceState::WaitingForDevice, .endpoint = endpoint}
    );

    pWatcher = std::make_unique<embr::link::SerialPortWatcher>(
        embr::link::SerialPortWatcherConfig{
            .criteria     = vmxDeckDeviceCriteria(),
            .fixedPort    = cfg.port,
            .pollInterval = cfg.pollInterval,
            .enumerator   = cfg.enumerator,
        }
    );
    const uint64_t generation = serialGeneration;
    pWatcher->setCallbacks(
        {
            .onPortAdded =
                [this, generation](const embr::link::SerialPortInfo &info)
            {
                worker.post(
                    // NOLINTNEXTLINE(bugprone-exception-escape): the worker catches
                    [this, generation, info]
                    {
                        if (generation == serialGeneration)
                        {
                            onSerialPortAdded(info);
                        }
                    }
                );
            },
            .onPortRemoved =
                [this, generation](const embr::link::SerialPortInfo &info)
            {
                worker.post(
                    [this, generation, path = info.port]
                    {
                        if (generation == serialGeneration)
                        {
                            onSerialPortRemoved(path);
                        }
                    }
                );
            },
        }
    );
    pWatcher->start();
    if (cfg.port.empty() && pWatcher->ports().empty())
    {
        log("Waiting for VMX Deck USB-C / serial device...");
    }
}

void
ClientHost::Impl::stopSerial
(
    bool bReportOff
)
{
    serialGeneration++;
    if (pWatcher)
    {
        pWatcher->stop();
        pWatcher.reset();
    }
    removeClients(ClientKind::Serial);
    if (bReportOff)
    {
        model.setSerial({.state = SerialSourceState::Off, .endpoint = {}});
    }
}

bool
ClientHost::Impl::startTcp()
{
    const auto &cfg = config.tcp;
    if (!cfg.bEnabled)
    {
        model.setTcp(
            {.state = TcpSourceState::Off, .endpoint = {}, .error = {}}
        );
        return true;
    }
    const uint64_t generation = tcpGeneration;
    auto           acceptHandler =
        [this, generation](std::shared_ptr<embr::link::ITransport> pTransport)
    {
        worker.post(
            [this, generation, pTransport = std::move(pTransport)]
            {
                if (generation == tcpGeneration)
                {
                    onNetworkAccepted(ClientKind::Tcp, pTransport);
                }
                else
                {
                    pTransport->stop();
                }
            }
        );
    };
    if (cfg.acceptor)
    {
        const auto endpoint =
            "tcp://" + cfg.bindHost + ":" + std::to_string(cfg.port);
        if (!cfg.acceptor(std::move(acceptHandler)))
        {
            model.setTcp(
                {
                    .state    = TcpSourceState::Error,
                    .endpoint = {},
                    .error    = "could not listen on " + endpoint,
                }
            );
            return false;
        }
        log("ServerSession started on " + endpoint);
        model.setTcp(
            {
                .state    = TcpSourceState::Listening,
                .endpoint = endpoint,
                .error    = {},
            }
        );
        return true;
    }
    pListener =
        std::make_unique<embr::link::TcpListener>(embr::link::TcpListenerConfig{
            .bindHost       = cfg.bindHost,
            .port           = cfg.port,
            .maxConnections = cfg.maxConnections,
        });
    pListener->setAcceptHandler(std::move(acceptHandler));
    if (!pListener->start())
    {
        const auto endpoint = pListener->endpointDescription();
        pListener.reset();
        model.setTcp(
            {
                .state    = TcpSourceState::Error,
                .endpoint = {},
                .error    = "could not listen on " + endpoint,
            }
        );
        return false;
    }
    const auto endpoint = pListener->endpointDescription();
    log("ServerSession started on " + endpoint);
    model.setTcp(
        {
            .state    = TcpSourceState::Listening,
            .endpoint = endpoint,
            .error    = {},
        }
    );
    return true;
}

void
ClientHost::Impl::stopTcp
(
    bool bReportOff
)
{
    tcpGeneration++;
    if (pListener)
    {
        pListener->stop();
        pListener.reset();
    }
    removeClients(ClientKind::Tcp);
    if (bReportOff)
    {
        model.setTcp(
            {.state = TcpSourceState::Off, .endpoint = {}, .error = {}}
        );
    }
}

bool
ClientHost::Impl::startWeb()
{
    const auto &cfg = config.web;
    if (!cfg.bEnabled)
    {
        model.setWeb(
            {.state = WebSourceState::Off, .endpoint = {}, .error = {}}
        );
        return true;
    }
    pWebListener = std::make_unique<vmxdeck::web_service::WebListener>(
        vmxdeck::web_service::WebListenerConfig{
            .bindHost       = cfg.bindHost,
            .port           = cfg.port,
            .maxConnections = cfg.maxConnections,
            .assets         = cfg.assets,
        }
    );
    const uint64_t generation = webGeneration;
    pWebListener->setAcceptHandler(
        [this, generation](std::shared_ptr<embr::link::ITransport> pTransport)
        {
            worker.post(
                [this, generation, pTransport = std::move(pTransport)]
                {
                    if (generation == webGeneration)
                    {
                        onNetworkAccepted(ClientKind::Web, pTransport);
                    }
                    else
                    {
                        pTransport->stop();
                    }
                }
            );
        }
    );
    if (!pWebListener->start())
    {
        const auto error = pWebListener->lastError();
        pWebListener.reset();
        model.setWeb(
            {
                .state    = WebSourceState::Error,
                .endpoint = {},
                .error    = error,
            }
        );
        return false;
    }
    const auto endpoint = pWebListener->endpointDescription();
    log("Web mixer served on " + endpoint);
    model.setWeb(
        {
            .state    = WebSourceState::Listening,
            .endpoint = endpoint,
            .error    = {},
        }
    );
    return true;
}

void
ClientHost::Impl::stopWeb
(
    bool bReportOff
)
{
    webGeneration++;
    if (pWebListener)
    {
        pWebListener->stop();
        pWebListener.reset();
    }
    removeClients(ClientKind::Web);
    if (bReportOff)
    {
        model.setWeb(
            {.state = WebSourceState::Off, .endpoint = {}, .error = {}}
        );
    }
}

void
ClientHost::Impl::onSerialPortAdded
(
    const embr::link::SerialPortInfo &info
)
{
    const bool bAuto = config.serial.port.empty();
    if (bAuto)
    {
        log("Auto-detected VMX Deck device: " +
            embr::link::formatSerialPortInfo(info));
    }
    embr::link::SerialConfig serialCfg;
    serialCfg.port           = info.port;
    serialCfg.baudRate       = config.serial.baudRate;
    serialCfg.bAutoReconnect = true;
    auto pTransport = std::make_shared<embr::link::SerialTransport>(serialCfg);

    ClientStatus status;
    status.kind     = ClientKind::Serial;
    status.state    = ClientState::WaitingForLink;
    status.endpoint = pTransport->endpointDescription();
    status.port     = info.port;
    if (bAuto)
    {
        status.deviceDescription = embr::link::formatSerialPortInfo(info);
        status.usbProduct        = info.product;
        status.usbSerialNumber   = info.serialNumber;
    }
    addClient(std::move(status), info.port, std::move(pTransport));
}

void
ClientHost::Impl::onSerialPortRemoved
(
    const std::string &path
)
{
    std::vector<uint64_t> ids;
    {
        const std::scoped_lock lock(clientsMutex);
        for (const auto &[id, entry] : clients)
        {
            if ((entry.kind == ClientKind::Serial) && (entry.portPath == path))
            {
                ids.push_back(id);
            }
        }
    }
    for (const auto id : ids)
    {
        removeClient(id);
    }
    refreshSerialState();
    // Log the waiting line once, when this removal took the last serial
    // client. Not from the watcher's port list: by the time this runs, later
    // removals may already have emptied it, and each would log the line.
    bool bAnySerialLeft = false;
    {
        const std::scoped_lock lock(clientsMutex);
        bAnySerialLeft = std::ranges::any_of(
            clients, [](const auto &item)
            { return item.second.kind == ClientKind::Serial; }
        );
    }
    if (config.serial.port.empty() && !ids.empty() && !bAnySerialLeft)
    {
        log("Waiting for VMX Deck USB-C / serial device...");
    }
}

void
ClientHost::Impl::onNetworkAccepted
(
    ClientKind                              kind,
    std::shared_ptr<embr::link::ITransport> pTransport
)
{
    if (config.pHostKey)
    {
        // Encrypted unless pairing is off or the client is on this computer.
        const bool bRequireSecure =
            config.bRequirePairing && !pTransport->isLoopbackPeer();
        pTransport = std::make_shared<embr::link::SecureHostTransport>(
            vmxDeckSecureIdentity, std::move(pTransport), config.pHostKey,
            bRequireSecure
        );
    }
    ClientStatus status;
    status.kind     = kind;
    status.state    = ClientState::LinkUp;
    status.endpoint = pTransport->endpointDescription();
    addClient(std::move(status), {}, std::move(pTransport));
}

void
ClientHost::Impl::onSessionStatus
(
    uint64_t                                    id,
    const vmxdeck::server::ServerSessionStatus &status
)
{
    using vmxdeck::server::SessionStatusKind;
    const auto current = model.client(id);
    if (!current)
    {
        return; // already removed
    }
    if (((status.kind == SessionStatusKind::LinkDown) ||
         (status.kind == SessionStatusKind::Rejected)) &&
        (current->kind != ClientKind::Serial))
    {
        removeClient(id); // a network connection is single-use
        return;
    }
    if (status.kind == SessionStatusKind::Authenticated)
    {
        {
            const std::scoped_lock lock(clientsMutex);
            const auto             it = clients.find(id);
            if (it != clients.end())
            {
                it->second.pairedDeviceId = status.deviceId;
            }
        }
        (void)model.updateClient(
            id,
            [&status](ClientStatus &client)
            {
                client.pairedDeviceId   = status.deviceId;
                client.pairedDeviceName = status.deviceName;
                client.pairingRequestName.clear();
            }
        );
        return;
    }
    if (status.kind == SessionStatusKind::ClientInfoReceived)
    {
        (void)model.updateClient(
            id,
            [&status](ClientStatus &client)
            {
                client.clientCapabilities = status.clientCapabilities;
                client.firmwareVersion    = status.firmwareVersion;
                client.bootloaderVersion  = status.bootloaderVersion;
                client.boardId            = status.boardId;
                client.bHasBootloader = (status.clientCapabilities &
                                         VMXDECK_CLIENT_CAP_BOOTLOADER) != 0U;
                client.bConfirmed     = (status.clientCapabilities &
                                         VMXDECK_CLIENT_CAP_CONFIRMED) != 0U;
            }
        );
        return;
    }
    if (status.kind == SessionStatusKind::PairingRequested)
    {
        (void)model.updateClient(
            id, [&status](ClientStatus &client)
            { client.pairingRequestName = status.requestedName; }
        );
        return;
    }
    (void)model.updateClient(
        id,
        [&status](ClientStatus &client)
        {
            switch (status.kind)
            {
                case SessionStatusKind::LinkUp:
                    client.state    = ClientState::LinkUp;
                    client.endpoint = status.endpoint;
                    break;
                case SessionStatusKind::SessionOpened:
                    client.state              = ClientState::Connected;
                    client.epoch              = status.epoch;
                    client.clientCapabilities = status.clientCapabilities;
                    client.bHasBootloader =
                        (status.clientCapabilities &
                         VMXDECK_CLIENT_CAP_BOOTLOADER) != 0U;
                    client.bConfirmed = (status.clientCapabilities &
                                         VMXDECK_CLIENT_CAP_CONFIRMED) != 0U;
                    break;
                case SessionStatusKind::SessionClosed:
                    client.state      = ClientState::LinkUp;
                    client.lastReason = status.reason;
                    break;
                case SessionStatusKind::LinkDown:
                case SessionStatusKind::Authenticated:
                case SessionStatusKind::PairingRequested:
                case SessionStatusKind::ClientInfoReceived:
                case SessionStatusKind::Rejected:
                default:
                    client.state      = ClientState::WaitingForLink;
                    client.lastReason = status.reason;
                    break;
            }
        }
    );
    if (current->kind == ClientKind::Serial)
    {
        refreshSerialState();
    }
}

void
ClientHost::Impl::addClient
(
    ClientStatus                            status,
    std::string                             portPath,
    std::shared_ptr<embr::link::ITransport> pTransport
)
{
    const uint64_t id = nextClientId++;
    status.id         = id;

    vmxdeck::server::ServerSessionConfig sessionCfg;
    sessionCfg.defaultPeakPeriod   = config.defaultPeakPeriod;
    sessionCfg.heartbeatTimeout    = config.heartbeatTimeout;
    sessionCfg.maxVolume           = config.maxVolume;
    sessionCfg.clock               = config.clock;
    sessionCfg.bManualHousekeeping = config.bManualHousekeeping;
    sessionCfg.logCallback         = logFn;
    sessionCfg.epochSource         = [this]
    {
        return ++epochCounter;
    };
    sessionCfg.pPairing     = config.pPairing;
    sessionCfg.bRequireAuth = config.bRequirePairing &&
                              (status.kind != ClientKind::Serial) &&
                              !pTransport->isLoopbackPeer();
    sessionCfg.statusCallback =
        [this, id](const vmxdeck::server::ServerSessionStatus &sessionStatus)
    {
        worker.post(
            // NOLINTNEXTLINE(bugprone-exception-escape): the worker catches
            [this, id, sessionStatus] { onSessionStatus(id, sessionStatus); }
        );
    };
    auto pSession = std::make_unique<vmxdeck::server::ServerSession>(
        std::move(pTransport),
        std::make_shared<vmxdeck::server::VmxBridge>(pMixer),
        std::move(sessionCfg)
    );

    // Registered before it starts, so its first status finds it.
    const ClientKind kind = status.kind;
    model.addClient(status);
    {
        const std::scoped_lock lock(clientsMutex);
        clients.emplace(
            id, ClientEntry{
                    .kind           = kind,
                    .portPath       = std::move(portPath),
                    .pairedDeviceId = {},
                    .pSession       = nullptr,
                }
        );
    }
    if (!pSession->start())
    {
        // A TCP client gone before its session started, for example.
        {
            const std::scoped_lock lock(clientsMutex);
            clients.erase(id);
        }
        model.removeClient(id);
        return;
    }
    const std::scoped_lock lock(clientsMutex);
    clients.at(id).pSession = std::move(pSession);
}

void
ClientHost::Impl::removeClientsOfDevice
(
    const std::string &deviceId
)
{
    std::vector<uint64_t> ids;
    {
        const std::scoped_lock lock(clientsMutex);
        for (const auto &[id, entry] : clients)
        {
            if (entry.pairedDeviceId == deviceId)
            {
                ids.push_back(id);
            }
        }
    }
    for (const auto id : ids)
    {
        log("Disconnecting a client of revoked device " + deviceId);
        removeClient(id);
    }
}

void
ClientHost::Impl::removeClient
(
    uint64_t id
)
{
    std::unique_ptr<vmxdeck::server::ServerSession> pSession;
    {
        const std::scoped_lock lock(clientsMutex);
        const auto             it = clients.find(id);
        if (it == clients.end())
        {
            return;
        }
        pSession = std::move(it->second.pSession);
        clients.erase(it);
    }
    if (pSession)
    {
        pSession->stop();
    }
    model.removeClient(id);
}

void
ClientHost::Impl::removeClients
(
    ClientKind kind
)
{
    std::vector<uint64_t> ids;
    {
        const std::scoped_lock lock(clientsMutex);
        for (const auto &[id, entry] : clients)
        {
            if (entry.kind == kind)
            {
                ids.push_back(id);
            }
        }
    }
    for (const auto id : ids)
    {
        removeClient(id);
    }
}

void
ClientHost::Impl::refreshSerialState()
{
    auto status = model.serial();
    if (status.state == SerialSourceState::Off)
    {
        return;
    }
    bool bServing = false;
    for (const auto &client : model.clients())
    {
        if ((client.kind == ClientKind::Serial) &&
            (client.state != ClientState::WaitingForLink))
        {
            bServing = true;
            break;
        }
    }
    status.state = bServing ? SerialSourceState::Serving
                            : SerialSourceState::WaitingForDevice;
    model.setSerial(status);
}

std::string
ClientHost::Impl::serialEndpoint() const
{
    const auto &cfg = config.serial;
    return "serial://" + (cfg.port.empty() ? std::string("auto") : cfg.port) +
           "@" + std::to_string(cfg.baudRate);
}

/* ==== Private Function Implementations ==================================== */

namespace
{

FirmwareUpdateStep
firmwareUpdateStep
(
    const DeckUpdateProgress &progress
)
{
    switch (progress.stage)
    {
        case DeckUpdateStage::Touching: return FirmwareUpdateStep::Restarting;
        case DeckUpdateStage::WaitingForBootloader:
            return FirmwareUpdateStep::WaitingForBootloader;
        case DeckUpdateStage::WaitingForApp:
            return FirmwareUpdateStep::WaitingForDeck;
        case DeckUpdateStage::Done: return FirmwareUpdateStep::Succeeded;
        case DeckUpdateStage::Updating:
        default: break;
    }
    switch (progress.update.stage)
    {
        case embr::boot::UpdateStage::WaitingForConsent:
            return FirmwareUpdateStep::WaitingForConsent;
        case embr::boot::UpdateStage::Erasing:
            return FirmwareUpdateStep::Erasing;
        case embr::boot::UpdateStage::Writing:
            return FirmwareUpdateStep::Writing;
        case embr::boot::UpdateStage::Verifying:
            return FirmwareUpdateStep::Verifying;
        case embr::boot::UpdateStage::Rebooting:
        case embr::boot::UpdateStage::Done:
            return FirmwareUpdateStep::WaitingForDeck;
        case embr::boot::UpdateStage::Checking:
        default: return FirmwareUpdateStep::Checking;
    }
}

uint8_t
firmwareUpdatePercent
(
    const DeckUpdateProgress &progress
)
{
    // Writing is most of an update: 10-90 %.
    constexpr uint32_t kWriteStart = 10U;
    constexpr uint32_t kWriteSpan  = 80U;
    switch (firmwareUpdateStep(progress))
    {
        case FirmwareUpdateStep::Idle:
        case FirmwareUpdateStep::Starting:
        case FirmwareUpdateStep::Restarting: return 0U;
        case FirmwareUpdateStep::WaitingForBootloader: return 2U;
        case FirmwareUpdateStep::Checking:
        case FirmwareUpdateStep::WaitingForConsent: return 5U;
        case FirmwareUpdateStep::Erasing: return 8U;
        case FirmwareUpdateStep::Writing:
            return static_cast<uint8_t>(
                kWriteStart + ((progress.update.total == 0U)
                                   ? 0U
                                   : (kWriteSpan * progress.update.done) /
                                         progress.update.total)
            );
        case FirmwareUpdateStep::Verifying: return 92U;
        case FirmwareUpdateStep::WaitingForDeck: return 96U;
        case FirmwareUpdateStep::Succeeded:
        case FirmwareUpdateStep::Failed:
        default: return 100U;
    }
}

} // namespace

} // namespace vmxdeck::host_service
