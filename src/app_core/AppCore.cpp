/**
 * @file AppCore.cpp
 * @ingroup vmxdeck_app_core
 * @brief The one object a native host app binds to.
 */

/* ==== Application Includes ================================================ */
#include <embr/boot/update/Package.h>
#include <embr/boot/update/ReleaseCatalog.h>
#include <vmxdeck/app_core/AppCore.h>
#include <vmxdeck/secure_identity/secure_identity.h>

/* ==== Library Includes ==================================================== */
#include <embr/link/pairing/HostKey.h>
#include <embr/link/pairing/PairingStore.h>
#include <vmx/VolumeMixer.h>
#include <vmx/mock/MockVolumeMixer.h>
#include <vmxdeck/host_service/BoardCatalog.h>
#include <vmxdeck/host_service/ClientHost.h>
#include <vmxdeck/host_service/PairingLink.h>
#include <vmxdeck/mixer_model/MixerModel.h>
#include <vmxdeck/web_assets/WebAssets.h>

/* ==== Standard Library Includes =========================================== */
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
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
hostConfig(const std::shared_ptr<embr::link::PairingStore> &pPairing);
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
    std::shared_ptr<vmx::VolumeMixer>         pMixer;
    std::shared_ptr<embr::link::PairingStore> pPairing =
        std::make_shared<embr::link::PairingStore>(VMXDECK_PAIRING_FILE_TAG);
    vmxdeck::mixer_model::MixerModel  observer;
    vmxdeck::host_service::ClientHost clientHost;

    mutable std::mutex mutex; /**< Guards the members below. */
    AppSettings        settings;
    std::string        lastError;
    bool               bRunning = false;

    /** @brief The host key, kept beside the pairing file (guarded by
     *         `mutex`). */
    std::shared_ptr<const embr::link::HostKey> pHostKey;

    /** @brief Bundled firmware packages indexed by board ID (guarded by
     *         `mutex`). */
    std::map<uint32_t, embr::boot::Package> firmwarePackagesByBoard;

    /** @brief Looks up the package for @p boardId; callers must hold
     *         `mutex`. Falls back to the sole package when @p boardId == 0. */
    [[nodiscard]] const embr::boot::Package *findPackageLocked(
        uint32_t boardId
    ) const noexcept
    {
        if (boardId != 0U)
        {
            const auto it = firmwarePackagesByBoard.find(boardId);
            return (it != firmwarePackagesByBoard.end()) ? &it->second
                                                         : nullptr;
        }
        return (firmwarePackagesByBoard.size() == 1U)
                   ? &firmwarePackagesByBoard.begin()->second
                   : nullptr;
    }

    std::mutex wakeMutex; /**< Guards the wake handler. */
    WakeFn     pWake        = nullptr;
    void      *pWakeContext = nullptr;

    explicit Impl(
        const std::shared_ptr<vmx::VolumeMixer> &pSharedMixer
    )
    : pMixer(pSharedMixer), observer(pSharedMixer),
      clientHost(pSharedMixer, hostConfig(pPairing))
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
        auto        pKey = embr::link::HostKey::loadOrCreate(
            keyFile, VMXDECK_HOST_KEY_FILE_TAG, error
        );
        if (!pKey)
        {
            // An unreadable key file is kept; this run uses its own key.
            pKey = embr::link::HostKey::loadOrCreate(
                {}, VMXDECK_HOST_KEY_FILE_TAG, error
            );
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
        clientHost.stop();
        observer.stop();
    }

    /** @brief Reports a problem with the app volume file, if there is one. */
    void noteVolumeMemoryError()
    {
        const std::string error = pMixer->volumeMemoryError();
        if (!error.empty())
        {
            storeError(mutex, lastError, ("App volumes: " + error).c_str());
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
    bool               bMockMixer,
    const std::string &appVolumesFile
) noexcept
{
    try
    {
        vmx::VolumeMixerOptions options;
        options.volumeMemoryFile = appVolumesFile;
        const std::shared_ptr<vmx::VolumeMixer> pMixer =
            bMockMixer ? std::shared_ptr<vmx::VolumeMixer>(
                             std::make_shared<vmx::mock::MockVolumeMixer>()
                         )
                       : std::shared_ptr<vmx::VolumeMixer>(
                             vmx::createVolumeMixer(options)
                         );
        return AppCore(std::make_shared<Impl>(pMixer));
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
        m_pImpl->noteVolumeMemoryError();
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

vmxdeck::mixer_model::Snapshot
AppCore::mixerSnapshot() const noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.snapshot()
                       : vmxdeck::mixer_model::Snapshot{};
    }
    catch (...)
    {
        return {};
    }
}

std::vector<vmxdeck::mixer_model::Event>
AppCore::takeMixerEvents() noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.takeEvents()
                       : std::vector<vmxdeck::mixer_model::Event>{};
    }
    catch (...)
    {
        return {};
    }
}

std::vector<vmxdeck::mixer_model::Peak>
AppCore::takePeaks() noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.takePeaks()
                       : std::vector<vmxdeck::mixer_model::Peak>{};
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

vmxdeck::mixer_model::CommandStatus
AppCore::setDeviceVolume
(
    const std::string &deviceId,
    float              volume
) noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.setDeviceVolume(deviceId, volume)
                       : vmxdeck::mixer_model::CommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::mixer_model::CommandStatus::BackendFailed;
    }
}

vmxdeck::mixer_model::CommandStatus
AppCore::setDeviceMute
(
    const std::string &deviceId,
    bool               bMuted
) noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.setDeviceMute(deviceId, bMuted)
                       : vmxdeck::mixer_model::CommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::mixer_model::CommandStatus::BackendFailed;
    }
}

vmxdeck::mixer_model::CommandStatus
AppCore::setSessionVolume
(
    const std::string &deviceId,
    const std::string &sessionId,
    float              volume
) noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.setSessionVolume(
                             deviceId, sessionId, volume
                         )
                       : vmxdeck::mixer_model::CommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::mixer_model::CommandStatus::BackendFailed;
    }
}

vmxdeck::mixer_model::CommandStatus
AppCore::setSessionMute
(
    const std::string &deviceId,
    const std::string &sessionId,
    bool               bMuted
) noexcept
{
    try
    {
        return m_pImpl ? m_pImpl->observer.setSessionMute(
                             deviceId, sessionId, bMuted
                         )
                       : vmxdeck::mixer_model::CommandStatus::UnknownTarget;
    }
    catch (...)
    {
        return vmxdeck::mixer_model::CommandStatus::BackendFailed;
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
    if (!m_pImpl)
    {
        return {};
    }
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
AppCore::setFirmwareDirectory
(
    const std::string &dirPath
) noexcept
{
    if (!m_pImpl)
    {
        return false;
    }
    try
    {
        std::map<uint32_t, embr::boot::Package> loaded;
        std::error_code                         ec;
        if (!dirPath.empty() && std::filesystem::is_directory(dirPath, ec))
        {
            for (const auto &entry :
                 std::filesystem::directory_iterator(dirPath, ec))
            {
                if (ec)
                {
                    break;
                }
                if (!entry.is_regular_file(ec) ||
                    (entry.path().extension() != ".embr"))
                {
                    continue;
                }
                try
                {
                    auto pkg = embr::boot::Package::load(entry.path());
                    loaded.insert_or_assign(
                        pkg.header().boardId, std::move(pkg)
                    );
                }
                catch (...) // NOLINT(bugprone-empty-catch)
                {
                    // Skip unreadable or invalid package files in directory.
                }
            }
        }
        const std::scoped_lock lock(m_pImpl->mutex);
        m_pImpl->firmwarePackagesByBoard = std::move(loaded);
        return !m_pImpl->firmwarePackagesByBoard.empty();
    }
    catch (...)
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        m_pImpl->firmwarePackagesByBoard.clear();
        return false;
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
        m_pImpl->firmwarePackagesByBoard.insert_or_assign(
            package.header().boardId, std::move(package)
        );
        return true;
    }
    catch (...)
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        m_pImpl->firmwarePackagesByBoard.clear();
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
    return (m_pImpl->firmwarePackagesByBoard.size() == 1U)
               ? m_pImpl->firmwarePackagesByBoard.begin()
                     ->second.header()
                     .version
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
        if (!m_pImpl || (client.kind != ClientKind::Serial) ||
            !client.bHasBootloader || (client.firmwareVersion == 0U) ||
            vmxdeck::host_service::isFirmwareUpdateRunning(
                m_pImpl->clientHost.snapshot().firmwareUpdate.step
            ))
        {
            return false;
        }
        const std::scoped_lock lock(m_pImpl->mutex);
        const auto *const pPkg = m_pImpl->findPackageLocked(client.boardId);
        return (pPkg != nullptr) &&
               (client.firmwareVersion < pPkg->header().version);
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
        const auto clients = m_pImpl->clientHost.snapshot().clients;
        const auto client  = std::ranges::find_if(
            clients, [clientId](const auto &c) { return c.id == clientId; }
        );
        if (client == clients.end())
        {
            return false;
        }
        std::optional<embr::boot::Package> package;
        {
            const std::scoped_lock lock(m_pImpl->mutex);
            const auto *const      pPkg =
                m_pImpl->findPackageLocked(client->boardId);
            if (pPkg != nullptr)
            {
                package = *pPkg;
            }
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
packageInfo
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
        return !m_pImpl->firmwarePackagesByBoard.empty()
                   ? packageInfo(
                         m_pImpl->firmwarePackagesByBoard.begin()->second
                     )
                   : FirmwarePackageInfo{};
    }
    catch (...)
    {
        return {};
    }
}

FirmwarePackageInfo
AppCore::bundledFirmwareForBoard
(
    uint32_t boardId
) const noexcept
{
    if (!m_pImpl)
    {
        return {};
    }
    try
    {
        const std::scoped_lock lock(m_pImpl->mutex);
        const auto *const      pPkg = m_pImpl->findPackageLocked(boardId);
        return (pPkg != nullptr) ? packageInfo(*pPkg) : FirmwarePackageInfo{};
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
            !firmwareFitsClient(packageInfo(package), *client))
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
        return packageInfo(embr::boot::Package::load(path));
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

FirmwareReleaseListResult
AppCore::parseGitHubFirmwareReleases
(
    const std::string &releasesJson
) noexcept
{
    FirmwareReleaseListResult result;
    try
    {
        const embr::boot::ReleaseCatalog catalog("vmxdeck");
        const auto parsed = catalog.parseGitHubReleases(releasesJson);
        result.releases.reserve(parsed.size());
        for (const auto &item : parsed)
        {
            result.releases.push_back(
                {
                    .version     = item.version,
                    .versionCode = item.versionCode,
                    .boardTag    = item.boardTag,
                    .tag         = item.tag,
                    .assetName   = item.assetName,
                    .assetUrl    = item.assetUrl,
                    .sumsUrl     = item.sumsUrl,
                    .publishedAt = item.publishedAt,
                }
            );
        }
        result.bOk = true;
    }
    catch (const std::exception &err)
    {
        result.bOk = false;
        result.releases.clear();
        try
        {
            result.error = err.what();
        }
        catch (...) // NOLINT(bugprone-empty-catch)
        {
            // Out of memory: leave error empty rather than terminating.
        }
    }
    catch (...)
    {
        result.bOk = false;
        result.releases.clear();
        try
        {
            result.error = "failed to parse firmware releases";
        }
        catch (...) // NOLINT(bugprone-empty-catch)
        {
            // Out of memory: leave error empty rather than terminating.
        }
    }
    return result;
}

std::vector<FirmwareReleaseInfo>
AppCore::filterFirmwareReleasesForBoard
(
    const std::vector<FirmwareReleaseInfo> &releases,
    const std::string                      &boardTag,
    uint32_t                                excludeVersionCode
) noexcept
{
    try
    {
        std::vector<embr::boot::FirmwareRelease> input;
        input.reserve(releases.size());
        for (const auto &item : releases)
        {
            input.push_back(
                {
                    .version     = item.version,
                    .versionCode = item.versionCode,
                    .boardTag    = item.boardTag,
                    .tag         = item.tag,
                    .assetName   = item.assetName,
                    .assetUrl    = item.assetUrl,
                    .sumsUrl     = item.sumsUrl,
                    .publishedAt = item.publishedAt,
                }
            );
        }
        const auto filtered = embr::boot::ReleaseCatalog::filterForBoard(
            input, boardTag, excludeVersionCode
        );
        std::vector<FirmwareReleaseInfo> out;
        out.reserve(filtered.size());
        for (const auto &item : filtered)
        {
            out.push_back(
                {
                    .version     = item.version,
                    .versionCode = item.versionCode,
                    .boardTag    = item.boardTag,
                    .tag         = item.tag,
                    .assetName   = item.assetName,
                    .assetUrl    = item.assetUrl,
                    .sumsUrl     = item.sumsUrl,
                    .publishedAt = item.publishedAt,
                }
            );
        }
        return out;
    }
    catch (...)
    {
        return {};
    }
}

FirmwareChecksumStatus
AppCore::verifyFirmwareDownload
(
    const std::string &assetName,
    const std::string &sumsText,
    const uint8_t     *pPayload,
    size_t             payloadSize
) noexcept
{
    if ((pPayload == nullptr) && (payloadSize > 0U))
    {
        return FirmwareChecksumStatus::Mismatch;
    }
    try
    {
        const std::span<const uint8_t> bytes =
            (payloadSize > 0U) ? std::span<const uint8_t>(pPayload, payloadSize)
                               : std::span<const uint8_t>{};
        switch (embr::boot::ReleaseCatalog::verifyDownload(
            assetName, sumsText, bytes
        ))
        {
            case embr::boot::ChecksumStatus::Valid:
                return FirmwareChecksumStatus::Valid;
            case embr::boot::ChecksumStatus::NotListed:
                return FirmwareChecksumStatus::NotListed;
            case embr::boot::ChecksumStatus::Mismatch:
                return FirmwareChecksumStatus::Mismatch;
        }
        return FirmwareChecksumStatus::Mismatch;
    }
    catch (...)
    {
        return FirmwareChecksumStatus::Mismatch;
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
    const std::shared_ptr<embr::link::PairingStore> &pPairing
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
