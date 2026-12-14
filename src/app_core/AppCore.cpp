/**
 * @file AppCore.cpp
 * @ingroup vmxdeck_app_core
 * @brief The one object a native host app binds to.
 */

/* ==== Application Includes ================================================ */
#include <embr/boot/update/Package.h>
#include <vmxdeck/app_core/AppCore.h>

/* ==== Library Includes ==================================================== */
#include <vmxdeck/client_auth/HostKey.h>
#include <vmxdeck/client_auth/PairingStore.h>
#include <vmxdeck/host_service/BoardCatalog.h>
#include <vmxdeck/host_service/ClientHost.h>
#include <vmxdeck/host_service/PairingLink.h>
#include <vmxdeck/local_mixer/LocalMixerObserver.h>
#include <vmxdeck/mixer_host/MixerHost.h>
#include <vmxdeck/mixer_mock/MockVolumeMixer.h>
#include <vmxdeck/volume_memory/AppVolumeMemory.h>
#include <vmxdeck/web_assets/WebAssets.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <charconv>
#include <chrono>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace vmxdeck::app_core
{

/* ==== Forward Declarations ================================================ */

namespace
{
vmxdeck::host_service::SerialSourceConfig
serialConfig(const AppSettings &settings);
vmxdeck::host_service::TcpSourceConfig tcpConfig(const AppSettings &settings);
vmxdeck::host_service::WebSourceConfig webConfig(const AppSettings &settings);
vmxdeck::host_service::ClientHostConfig
hostConfig(const std::shared_ptr<vmxdeck::client_auth::PairingStore> &pPairing);
uint16_t endpointPort(std::string_view endpoint);
int64_t  unixMs(std::chrono::system_clock::time_point time);
bool     sameSerial(const AppSettings &a, const AppSettings &b);
bool     sameTcp(const AppSettings &a, const AppSettings &b);
bool     sameWeb(const AppSettings &a, const AppSettings &b);

/** @brief Why the last `AppCore::create()` failed. */
struct CreateError
{
    std::mutex  mutex;
    std::string message;
};
CreateError &createError();
void         storeError(
    std::mutex  &mutex,
    std::string &target,
    const char  *pMessage
) noexcept;
} // namespace

/* ==== Internal Types ====================================================== */

struct AppCore::Impl
{
    std::shared_ptr<vmxdeck::mixer_host::MixerHost>     pMixerHost;
    std::shared_ptr<vmxdeck::client_auth::PairingStore> pPairing =
        std::make_shared<vmxdeck::client_auth::PairingStore>();
    vmxdeck::local_mixer::LocalMixerObserver observer;
    vmxdeck::host_service::ClientHost        clientHost;
    vmxdeck::volume_memory::AppVolumeMemory  appVolumes;

    mutable std::mutex mutex; /**< Guards the members below. */
    AppSettings        settings;
    std::string        lastError;
    bool               bRunning = false;

    /** @brief The host key, kept beside the pairing file (guarded by
     *         `mutex`). */
    std::shared_ptr<const vmxdeck::client_auth::HostKey> pHostKey;

    /** @brief The firmware the app offers its decks (guarded by `mutex`). */
    std::optional<embr::boot::Package> firmwarePackage;

    std::mutex wakeMutex; /**< Guards the wake handler. */
    WakeFn     pWake        = nullptr;
    void      *pWakeContext = nullptr;

    explicit Impl(
        const std::shared_ptr<vmxdeck::mixer_host::MixerHost> &pHost
    )
    : pMixerHost(pHost), observer(pHost),
      clientHost(pHost, hostConfig(pPairing)), appVolumes(pHost)
    {
        observer.setWakeCallback([this] { wake(); });
        clientHost.setWakeCallback([this] { wake(); });
    }

    /**
     * @brief Loads (or makes) the host key in `host-key.txt` beside the
     *        pairing file; with no pairing file, a key for this run only.
     */
    void loadHostKey(
        const std::string &pairingFile
    )
    {
        std::filesystem::path keyFile;
        if (!pairingFile.empty())
        {
            keyFile = std::filesystem::path(pairingFile).parent_path() /
                      "host-key.txt";
        }
        std::string error;
        auto pKey = vmxdeck::client_auth::HostKey::loadOrCreate(keyFile, error);
        if (!pKey)
        {
            // An unreadable key file is kept; this run uses its own key.
            pKey = vmxdeck::client_auth::HostKey::loadOrCreate({}, error);
        }
        if (!error.empty())
        {
            storeError(mutex, lastError, ("Host key: " + error).c_str());
        }
        {
            const std::scoped_lock lock(mutex);
            pHostKey = pKey;
        }
        clientHost.setHostKey(std::move(pKey));
    }

    ~Impl()
    {
        clientHost.setWakeCallback(nullptr);
        observer.setWakeCallback(nullptr);
        appVolumes.stop();
        clientHost.stop();
        observer.stop();
    }

    /**
     * @brief Starts remembering app volumes in @p file, or stops when it is
     *        empty.
     */
    void setAppVolumesFile(
        const std::string &file
    )
    {
        if (file.empty())
        {
            appVolumes.stop();
            return;
        }
        appVolumes.start(file);
        if (!appVolumes.lastError().empty())
        {
            storeError(
                mutex, lastError,
                ("App volumes: " + appVolumes.lastError()).c_str()
            );
        }
    }

    Impl(const Impl &)            = delete;
    Impl &operator=(const Impl &) = delete;
    Impl(Impl &&)                 = delete;
    Impl &operator=(Impl &&)      = delete;

    void wake()
    {
        const std::scoped_lock lock(wakeMutex);
        if (pWake != nullptr)
        {
            pWake(pWakeContext);
        }
    }

    /** @brief Records the network sources' errors, if they have any. */
    bool noteSourceResult(
        bool bOk
    )
    {
        if (!bOk)
        {
            const auto  snap = clientHost.snapshot();
            std::string error;
            for (const auto *pError : {&snap.tcp.error, &snap.web.error})
            {
                if (!pError->empty())
                {
                    error += (error.empty() ? "" : "; ") + *pError;
                }
            }
            const std::scoped_lock lock(mutex);
            lastError =
                error.empty() ? std::string("a client source failed") : error;
        }
        return bOk;
    }
};

/* ==== Public Function Implementations ===================================== */

AppCore::AppCore
(
    std::shared_ptr<Impl> pImpl
)
: m_pImpl(std::move(pImpl))
{
}

AppCore
AppCore::create
(
    bool bMockMixer
) noexcept
{
    try
    {
        const auto pHost =
            bMockMixer
                ? std::make_shared<vmxdeck::mixer_host::MixerHost>(
                      std::make_shared<vmxdeck::mixer_mock::MockVolumeMixer>()
                  )
                : vmxdeck::mixer_host::MixerHost::createSystem();
        return AppCore(std::make_shared<Impl>(pHost));
    }
    catch (const std::exception &e)
    {
        storeError(createError().mutex, createError().message, e.what());
    }
    catch (...)
    {
        storeError(
            createError().mutex, createError().message,
            "unknown error creating the mixer"
        );
    }
    return {};
}

std::string
AppCore::lastCreateError() noexcept
{
    try
    {
        const std::scoped_lock lock(createError().mutex);
        return createError().message;
    }
    catch (...)
    {
        return {};
    }
}

bool
AppCore::isValid() const noexcept
{
    return m_pImpl != nullptr;
}

bool
AppCore::start
(
    const AppSettings &settings
) noexcept
{
    if (!m_pImpl)
    {
        return false;
    }
    try
    {
        {
            const std::scoped_lock lock(m_pImpl->mutex);
            if (m_pImpl->bRunning)
            {
                return true;
            }
            m_pImpl->bRunning = true;
            m_pImpl->settings = settings;
            m_pImpl->lastError.clear();
        }
        m_pImpl->pPairing->setFile(settings.pairingFile);
        m_pImpl->loadHostKey(settings.pairingFile);
        m_pImpl->clientHost.setRequirePairing(settings.bRequirePairing);
        m_pImpl->observer.start();
        m_pImpl->setAppVolumesFile(settings.appVolumesFile);
        m_pImpl->clientHost.setSerialSource(serialConfig(settings));
        (void)m_pImpl->clientHost.setTcpSource(tcpConfig(settings));
        (void)m_pImpl->clientHost.setWebSource(webConfig(settings));
        return m_pImpl->noteSourceResult(m_pImpl->clientHost.start());
    }
    catch (const std::exception &e)
    {
        storeError(m_pImpl->mutex, m_pImpl->lastError, e.what());
        return false;
    }
    catch (...)
    {
        return false;
    }
}

void
AppCore::stop() noexcept
{
    if (!m_pImpl)
    {
        return;
    }
    try
    {
        {
            const std::scoped_lock lock(m_pImpl->mutex);
            if (!m_pImpl->bRunning)
            {
                return;
            }
            m_pImpl->bRunning = false;
        }
        m_pImpl->appVolumes.stop();
        m_pImpl->clientHost.stop();
        m_pImpl->observer.stop();
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Nothing may escape into the binding.
    }
}

bool
AppCore::isRunning() const noexcept
{
    if (!m_pImpl)
    {
        return false;
    }
    const std::scoped_lock lock(m_pImpl->mutex);
    return m_pImpl->bRunning;
}

bool
AppCore::applySettings
(
    const AppSettings &settings
) noexcept
{
    if (!m_pImpl)
    {
        return false;
    }
    try
    {
        AppSettings old;
        bool        bRunning = false;
        {
            const std::scoped_lock lock(m_pImpl->mutex);
            old               = m_pImpl->settings;
            m_pImpl->settings = settings;
            bRunning          = m_pImpl->bRunning;
            m_pImpl->lastError.clear();
        }
        if (old.pairingFile != settings.pairingFile)
        {
            m_pImpl->pPairing->setFile(settings.pairingFile);
            m_pImpl->loadHostKey(settings.pairingFile);
        }
        if (bRunning && old.appVolumesFile != settings.appVolumesFile)
        {
            m_pImpl->setAppVolumesFile(settings.appVolumesFile);
        }
        m_pImpl->clientHost.setRequirePairing(settings.bRequirePairing);
        if (!sameSerial(old, settings))
        {
            m_pImpl->clientHost.setSerialSource(serialConfig(settings));
        }
        bool bOk = true;
        if (!sameTcp(old, settings))
        {
            bOk = m_pImpl->clientHost.setTcpSource(tcpConfig(settings)) && bOk;
        }
        if (!sameWeb(old, settings))
        {
            bOk = m_pImpl->clientHost.setWebSource(webConfig(settings)) && bOk;
        }
        return !bRunning || m_pImpl->noteSourceResult(bOk);
    }
    catch (const std::exception &e)
    {
        storeError(m_pImpl->mutex, m_pImpl->lastError, e.what());
        return false;
    }
    catch (...)
    {
        return false;
    }
}

// Can only throw building a default AppSettings string when out of memory.
AppSettings
AppCore::settings() const noexcept // NOLINT(bugprone-exception-escape)
{
    if (!m_pImpl)
    {
        return {};
    }
    try
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        return m_pImpl->settings;
    }
    catch (...)
    {
        return {};
    }
}

std::string
AppCore::lastError() const noexcept
{
    if (!m_pImpl)
    {
        return lastCreateError();
    }
    try
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        return m_pImpl->lastError;
    }
    catch (...)
    {
        return {};
    }
}

void
AppCore::setWakeHandler
(
    WakeFn pFn,
    void  *pContext
) noexcept
{
    if (!m_pImpl)
    {
        return;
    }
    const std::scoped_lock lock(m_pImpl->wakeMutex);
    m_pImpl->pWake        = pFn;
    m_pImpl->pWakeContext = pContext;
}

vmxdeck::local_mixer::LocalMixerSnapshot
AppCore::mixerSnapshot() const noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.snapshot()
                       : vmxdeck::local_mixer::LocalMixerSnapshot{};
    }
    catch (...)
    {
        return {};
    }
}

std::vector<vmxdeck::local_mixer::LocalMixerEvent>
AppCore::takeMixerEvents() noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.takeEvents()
                       : std::vector<vmxdeck::local_mixer::LocalMixerEvent>{};
    }
    catch (...)
    {
        return {};
    }
}

std::vector<vmxdeck::local_mixer::LocalPeak>
AppCore::takePeaks() noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.takePeaks()
                       : std::vector<vmxdeck::local_mixer::LocalPeak>{};
    }
    catch (...)
    {
        return {};
    }
}

void
AppCore::setPeakPeriodMs
(
    uint32_t periodMs
) noexcept
{
    try
    {
        if (m_pImpl)
        {
            m_pImpl->observer.setPeakPeriod(
                std::chrono::milliseconds(periodMs)
            );
        }
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Nothing may escape into the binding.
    }
}

vmxdeck::local_mixer::LocalCommandStatus
AppCore::setDeviceVolume
(
    const std::string &deviceId,
    float              volume
) noexcept
{
    try
    {
        return m_pImpl
                   ? m_pImpl->observer.setDeviceVolume(deviceId, volume)
                   : vmxdeck::local_mixer::LocalCommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::local_mixer::LocalCommandStatus::BackendFailed;
    }
}

vmxdeck::local_mixer::LocalCommandStatus
AppCore::setDeviceMute
(
    const std::string &deviceId,
    bool               bMuted
) noexcept
{
    try
    {
        return m_pImpl
                   ? m_pImpl->observer.setDeviceMute(deviceId, bMuted)
                   : vmxdeck::local_mixer::LocalCommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::local_mixer::LocalCommandStatus::BackendFailed;
    }
}

vmxdeck::local_mixer::LocalCommandStatus
AppCore::setSessionVolume
(
    const std::string &deviceId,
    const std::string &sessionId,
    float              volume
) noexcept
{
    try
    {
        return m_pImpl
                   ? m_pImpl->observer.setSessionVolume(
                         deviceId, sessionId, volume
                     )
                   : vmxdeck::local_mixer::LocalCommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::local_mixer::LocalCommandStatus::BackendFailed;
    }
}

vmxdeck::local_mixer::LocalCommandStatus
AppCore::setSessionMute
(
    const std::string &deviceId,
    const std::string &sessionId,
    bool               bMuted
) noexcept
{
    try
    {
        return m_pImpl
                   ? m_pImpl->observer.setSessionMute(
                         deviceId, sessionId, bMuted
                     )
                   : vmxdeck::local_mixer::LocalCommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::local_mixer::LocalCommandStatus::BackendFailed;
    }
}

vmxdeck::host_service::ClientHostSnapshot
AppCore::clientSnapshot() const noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->clientHost.snapshot()
                       : vmxdeck::host_service::ClientHostSnapshot{};
    }
    catch (...)
    {
        return {};
    }
}

std::vector<vmxdeck::host_service::ClientHostEvent>
AppCore::takeClientEvents() noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->clientHost.takeEvents()
                       : std::vector<vmxdeck::host_service::ClientHostEvent>{};
    }
    catch (...)
    {
        return {};
    }
}

PairingOffer
AppCore::beginPairing() noexcept
{
    PairingOffer offer;
    if (!m_pImpl)
    {
        return offer;
    }
    try
    {
        const auto code = m_pImpl->pPairing->beginPairing();
        if (!code)
        {
            return offer;
        }
        offer.bValid          = true;
        offer.code            = code->text();
        offer.expiresAtUnixMs = unixMs(code->expiresAt);

        const auto web = m_pImpl->clientHost.snapshot().web;
        if (web.state == vmxdeck::host_service::WebSourceState::Listening)
        {
            offer.url = vmxdeck::host_service::PairingLink::webUrl(
                settings().webBindHost, endpointPort(web.endpoint), offer.code,
                hostKeyFingerprint()
            );
        }
        if (!offer.url.empty())
        {
            auto qr = vmxdeck::host_service::PairingLink::qrCode(offer.url);
            offer.qrSize    = qr.size;
            offer.qrModules = std::move(qr.modules);
        }
    }
    catch (const std::exception &e)
    {
        storeError(m_pImpl->mutex, m_pImpl->lastError, e.what());
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Out of memory: whatever the offer holds so far.
    }
    return offer;
}

void
AppCore::cancelPairing() noexcept
{
    try
    {
        if (m_pImpl)
        {
            m_pImpl->pPairing->cancelPairing();
        }
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Nothing may escape into the binding.
    }
}

std::string
AppCore::hostKeyFingerprint() const noexcept
{
    try
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        return m_pImpl->pHostKey ? m_pImpl->pHostKey->fingerprint()
                                 : std::string{};
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        return {};
    }
}

bool
AppCore::setFirmwarePackage
(
    const std::string &path
) noexcept
{
    if (!m_pImpl)
    {
        return false;
    }
    try
    {
        auto                   package = embr::boot::Package::load(path);
        const std::scoped_lock lock(m_pImpl->mutex);
        m_pImpl->firmwarePackage = std::move(package);
        return true;
    }
    catch (...)
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        m_pImpl->firmwarePackage.reset();
        return false;
    }
}

uint32_t
AppCore::firmwarePackageVersion() const noexcept
{
    if (!m_pImpl)
    {
        return 0U;
    }
    const std::scoped_lock lock(m_pImpl->mutex);
    return m_pImpl->firmwarePackage ? m_pImpl->firmwarePackage->header().version
                                    : 0U;
}

bool
AppCore::canUpdateFirmware
(
    const vmxdeck::host_service::ClientStatus &client
) const noexcept
{
    using vmxdeck::host_service::ClientKind;
    try
    {
        const uint32_t packageVersion = firmwarePackageVersion();
        return m_pImpl && (packageVersion != 0U) &&
               (client.kind == ClientKind::Serial) && client.bHasBootloader &&
               (client.firmwareVersion != 0U) &&
               (client.firmwareVersion < packageVersion) &&
               !vmxdeck::host_service::isFirmwareUpdateRunning(
                   m_pImpl->clientHost.snapshot().firmwareUpdate.step
               );
    }
    catch (...)
    {
        return false;
    }
}

bool
AppCore::updateFirmware
(
    uint64_t clientId
) noexcept
{
    if (!m_pImpl)
    {
        return false;
    }
    try
    {
        std::optional<embr::boot::Package> package;
        {
            const std::scoped_lock lock(m_pImpl->mutex);
            package = m_pImpl->firmwarePackage;
        }
        return package &&
               m_pImpl->clientHost.updateFirmware(clientId, *package);
    }
    catch (...)
    {
        return false;
    }
}

namespace
{

FirmwarePackageInfo
s_packageInfo
(
    const embr::boot::Package &package
)
{
    const auto         &header = package.header();
    FirmwarePackageInfo info;
    info.bValid  = true;
    info.version = header.version;
    info.boardId = header.boardId;
    info.bDebug  = (header.flags & EMBR_BOOT_IMAGE_FLAG_DEBUG) != 0U;
    info.bSigned = package.isSigned();
    static constexpr std::string_view kHex = "0123456789abcdef";
    for (const uint8_t byte : header.gitSha)
    {
        info.gitSha += kHex[byte >> 4U];
        info.gitSha += kHex[byte & 0x0FU];
    }
    if (info.gitSha.find_first_not_of('0') == std::string::npos)
    {
        info.gitSha.clear();
    }
    return info;
}

} // namespace

FirmwarePackageInfo
AppCore::bundledFirmware() const noexcept
{
    if (!m_pImpl)
    {
        return {};
    }
    try
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        return m_pImpl->firmwarePackage
                   ? s_packageInfo(*m_pImpl->firmwarePackage)
                   : FirmwarePackageInfo{};
    }
    catch (...)
    {
        return {};
    }
}

bool
AppCore::canInstallFirmware
(
    const vmxdeck::host_service::ClientStatus &client
) const noexcept
{
    using vmxdeck::host_service::ClientKind;
    try
    {
        return m_pImpl && (client.kind == ClientKind::Serial) &&
               client.bHasBootloader &&
               !vmxdeck::host_service::isFirmwareUpdateRunning(
                   m_pImpl->clientHost.snapshot().firmwareUpdate.step
               );
    }
    catch (...)
    {
        return false;
    }
}

bool
AppCore::firmwareFitsClient
(
    const FirmwarePackageInfo                 &package,
    const vmxdeck::host_service::ClientStatus &client
) noexcept
{
    return package.bValid &&
           ((client.boardId == 0U) || (client.boardId == package.boardId));
}

FirmwareInstallKind
AppCore::firmwareInstallKind
(
    const vmxdeck::host_service::ClientStatus &client,
    uint32_t                                   packageVersion
) noexcept
{
    if ((client.firmwareVersion == 0U) ||
        (packageVersion > client.firmwareVersion))
    {
        return FirmwareInstallKind::Update;
    }
    return (packageVersion == client.firmwareVersion)
               ? FirmwareInstallKind::Reinstall
               : FirmwareInstallKind::Downgrade;
}

bool
AppCore::installFirmware
(
    uint64_t           clientId,
    const std::string &path
) noexcept
{
    if (!m_pImpl)
    {
        return false;
    }
    try
    {
        const auto package = embr::boot::Package::load(path);
        const auto clients = m_pImpl->clientHost.snapshot().clients;
        const auto client  = std::ranges::find_if(
            clients, [clientId](const auto &c) { return c.id == clientId; }
        );
        if ((client == clients.end()) ||
            !firmwareFitsClient(s_packageInfo(package), *client))
        {
            return false;
        }
        return m_pImpl->clientHost.updateFirmware(clientId, package);
    }
    catch (...)
    {
        return false;
    }
}

FirmwarePackageInfo
AppCore::inspectFirmwarePackage
(
    const std::string &path
) noexcept
{
    try
    {
        return s_packageInfo(embr::boot::Package::load(path));
    }
    catch (...)
    {
        return {};
    }
}

std::string
AppCore::boardName
(
    uint32_t boardId
) noexcept
{
    try
    {
        return vmxdeck::host_service::boardName(boardId);
    }
    catch (...)
    {
        return {};
    }
}

std::string
AppCore::boardReleaseTag
(
    uint32_t boardId
) noexcept
{
    try
    {
        return vmxdeck::host_service::boardReleaseTag(boardId);
    }
    catch (...)
    {
        return {};
    }
}

std::string
AppCore::formatFirmwareVersion
(
    uint32_t version
) noexcept
{
    try
    {
        return (version == 0U) ? std::string("unknown")
                               : embr::boot::Package::formatVersion(version);
    }
    catch (...)
    {
        return {};
    }
}

std::vector<PairedClient>
AppCore::pairedClients() const noexcept
{
    std::vector<PairedClient> out;
    if (!m_pImpl)
    {
        return out;
    }
    try
    {
        for (const auto &device : m_pImpl->pPairing->devices())
        {
            out.push_back(
                {
                    .id             = device.id,
                    .name           = device.name,
                    .pairedAtUnixMs = unixMs(device.pairedAt),
                    .lastSeenUnixMs = unixMs(device.lastSeen),
                }
            );
        }
    }
    catch (...)
    {
        out.clear();
    }
    return out;
}

bool
AppCore::revokePairedClient
(
    const std::string &id
) noexcept
{
    try
    {
        return m_pImpl && m_pImpl->clientHost.revokePairedDevice(id);
    }
    catch (...)
    {
        return false;
    }
}

bool
AppCore::approveClient
(
    uint64_t clientId
) noexcept
{
    try
    {
        return m_pImpl && m_pImpl->clientHost.approveClient(clientId);
    }
    catch (...)
    {
        return false;
    }
}

/* ==== Static Function Implementations ===================================== */

namespace
{

vmxdeck::host_service::SerialSourceConfig
serialConfig
(
    const AppSettings &settings
)
{
    vmxdeck::host_service::SerialSourceConfig cfg;
    cfg.bEnabled = settings.bSerialEnabled;
    cfg.port     = settings.serialPort;
    cfg.baudRate = settings.serialBaudRate;
    return cfg;
}

vmxdeck::host_service::TcpSourceConfig
tcpConfig
(
    const AppSettings &settings
)
{
    return {
        .bEnabled       = settings.bTcpEnabled,
        .bindHost       = settings.tcpBindHost,
        .port           = settings.tcpPort,
        .maxConnections = settings.maxTcpClients,
    };
}

vmxdeck::host_service::WebSourceConfig
webConfig
(
    const AppSettings &settings
)
{
    return {
        .bEnabled       = settings.bWebEnabled,
        .bindHost       = settings.webBindHost,
        .port           = settings.webPort,
        .maxConnections = settings.maxTcpClients,
        .assets         = vmxdeck::web_assets::findWebAsset,
    };
}

vmxdeck::host_service::ClientHostConfig
hostConfig
(
    const std::shared_ptr<vmxdeck::client_auth::PairingStore> &pPairing
)
{
    vmxdeck::host_service::ClientHostConfig cfg;
    cfg.pPairing = pPairing;
    return cfg;
}

/** @brief The port at the end of `scheme://host:port`; 0 if none. */
uint16_t
endpointPort
(
    std::string_view endpoint
)
{
    const auto colon = endpoint.rfind(':');
    if (colon == std::string_view::npos)
    {
        return 0U;
    }
    uint16_t   port = 0U;
    const auto tail = endpoint.substr(colon + 1U);
    const auto [pEnd, ec] =
        std::from_chars(tail.data(), tail.data() + tail.size(), port);
    return ((ec == std::errc()) && (pEnd == tail.data() + tail.size())) ? port
                                                                        : 0U;
}

int64_t
unixMs
(
    std::chrono::system_clock::time_point time
)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               time.time_since_epoch()
    )
        .count();
}

bool
sameSerial
(
    const AppSettings &a,
    const AppSettings &b
)
{
    return (a.bSerialEnabled == b.bSerialEnabled) &&
           (a.serialPort == b.serialPort) &&
           (a.serialBaudRate == b.serialBaudRate);
}

bool
sameTcp
(
    const AppSettings &a,
    const AppSettings &b
)
{
    return (a.bTcpEnabled == b.bTcpEnabled) &&
           (a.tcpBindHost == b.tcpBindHost) && (a.tcpPort == b.tcpPort) &&
           (a.maxTcpClients == b.maxTcpClients);
}

bool
sameWeb
(
    const AppSettings &a,
    const AppSettings &b
)
{
    return (a.bWebEnabled == b.bWebEnabled) &&
           (a.webBindHost == b.webBindHost) && (a.webPort == b.webPort) &&
           (a.maxTcpClients == b.maxTcpClients);
}

CreateError &
createError()
{
    static CreateError error;
    return error;
}

void
storeError
(
    std::mutex  &mutex,
    std::string &target,
    const char  *pMessage
) noexcept
{
    try
    {
        const std::scoped_lock lock(mutex);
        target = pMessage;
    }
    catch (...) // NOLINT(bugprone-empty-catch)
    {
        // Out of memory: keep the previous message.
    }
}

} // namespace

} // namespace vmxdeck::app_core
