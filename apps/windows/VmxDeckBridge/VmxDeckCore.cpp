/**
 * @file VmxDeckCore.cpp
 * @brief `VmxDeck::Bridge::VmxDeckCore`: `vmxdeck::app_core::AppCore` for .NET.
 */

/* ==== Application Includes ================================================ */
#include "VmxDeckCore.h"

#include "Utf8.h"

/* ==== Standard Library Includes =========================================== */
#include <cstddef>
#include <cstdint>
#include <utility>

using System::Collections::Generic::List;
using System::Runtime::InteropServices::GCHandle;
using System::Runtime::InteropServices::GCHandleType;

namespace VmxDeck::Bridge
{

/* ==== Forward Declarations ================================================ */

namespace
{
void wakeThunk(void *pContext);
vmxdeck::app_core::AppSettings toNative(Settings ^settings);
Settings ^toManaged(const vmxdeck::app_core::AppSettings &settings);
Device ^toManaged(const vmxdeck::mixer_model::Device &device);
Session ^toManaged(const vmxdeck::mixer_model::Session &session);
SerialSourceStatus ^toManaged(
    const vmxdeck::host_service::SerialSourceStatus &status
);
NetworkSourceStatus ^toManaged(const vmxdeck::host_service::TcpSourceStatus &status);
ClientStatus ^toManaged(const vmxdeck::host_service::ClientStatus &client);
FirmwarePackageInfo ^toManaged(const vmxdeck::app_core::FirmwarePackageInfo &info);
System::DateTimeOffset fromUnixMs(long long unixMs);
} // namespace

/* ==== Public Function Implementations ===================================== */

Settings::Settings()
{
    const vmxdeck::app_core::AppSettings defaults;
    SerialEnabled  = defaults.bSerialEnabled;
    SerialPort     = VmxDeck::Bridge::toManaged(defaults.serialPort);
    SerialBaudRate = defaults.serialBaudRate;
    TcpEnabled     = defaults.bTcpEnabled;
    TcpBindHost    = VmxDeck::Bridge::toManaged(defaults.tcpBindHost);
    TcpPort        = defaults.tcpPort;
    MaxTcpClients  = defaults.maxTcpClients;
    WebEnabled     = defaults.bWebEnabled;
    WebBindHost    = VmxDeck::Bridge::toManaged(defaults.webBindHost);
    WebPort        = defaults.webPort;
    RequirePairing = defaults.bRequirePairing;
    PairingFile    = VmxDeck::Bridge::toManaged(defaults.pairingFile);
}

VmxDeckCore ^VmxDeckCore::Create(bool mockMixer, System::String ^appVolumesFile)
{
    auto core = vmxdeck::app_core::AppCore::create(
        mockMixer, VmxDeck::Bridge::toNative(appVolumesFile)
    );
    if (!core.isValid())
    {
        return nullptr;
    }
    return gcnew VmxDeckCore(new vmxdeck::app_core::AppCore(std::move(core)));
}

System::String ^VmxDeckCore::LastCreateError::get()
{
    return VmxDeck::Bridge::toManaged(vmxdeck::app_core::AppCore::lastCreateError());
}

VmxDeckCore::VmxDeckCore(vmxdeck::app_core::AppCore *pCore)
    : m_pCore(pCore)
{
    m_self = GCHandle::ToIntPtr(GCHandle::Alloc(this, GCHandleType::Weak));
    m_pCore->setWakeHandler(&wakeThunk, m_self.ToPointer());
}

VmxDeckCore::~VmxDeckCore()
{
    this->!VmxDeckCore();
}

VmxDeckCore::!VmxDeckCore()
{
    if (m_pCore != nullptr)
    {
        // After this returns no wake can run, so the handle may go.
        m_pCore->setWakeHandler(nullptr, nullptr);
        m_pCore->stop();
        delete m_pCore;
        m_pCore = nullptr;
    }
    if (m_self != System::IntPtr::Zero)
    {
        GCHandle::FromIntPtr(m_self).Free();
        m_self = System::IntPtr::Zero;
    }
}

bool
VmxDeckCore::Start(Settings ^settings)
{
    return (m_pCore != nullptr) && m_pCore->start(toNative(settings));
}

void
VmxDeckCore::Stop()
{
    if (m_pCore != nullptr)
    {
        m_pCore->stop();
    }
}

bool
VmxDeckCore::ApplySettings(Settings ^settings)
{
    return (m_pCore != nullptr) && m_pCore->applySettings(toNative(settings));
}

bool
VmxDeckCore::IsRunning::get()
{
    return (m_pCore != nullptr) && m_pCore->isRunning();
}

Settings ^VmxDeckCore::CurrentSettings::get()
{
    return (m_pCore != nullptr) ? toManaged(m_pCore->settings())
                                : gcnew Settings();
}

System::String ^VmxDeckCore::LastError::get()
{
    return (m_pCore != nullptr) ? VmxDeck::Bridge::toManaged(m_pCore->lastError())
                                : System::String::Empty;
}

MixerSnapshot ^VmxDeckCore::GetMixerSnapshot()
{
    auto snapshot      = gcnew MixerSnapshot();
    snapshot->Devices  = gcnew List<Device ^>();
    snapshot->Sessions = gcnew List<Session ^>();
    if (m_pCore == nullptr)
    {
        return snapshot;
    }
    const auto native = m_pCore->mixerSnapshot();
    for (const auto &device : native.devices)
    {
        snapshot->Devices->Add(toManaged(device));
    }
    for (const auto &session : native.sessions)
    {
        snapshot->Sessions->Add(toManaged(session));
    }
    return snapshot;
}

bool
VmxDeckCore::TakeMixerChanges()
{
    return (m_pCore != nullptr) && !m_pCore->takeMixerEvents().empty();
}

List<Peak ^> ^VmxDeckCore::TakePeaks()
{
    auto peaks = gcnew List<Peak ^>();
    if (m_pCore == nullptr)
    {
        return peaks;
    }
    for (const auto &native : m_pCore->takePeaks())
    {
        auto peak = gcnew Peak();
        peak->Target =
            (native.target == vmxdeck::mixer_model::PeakTarget::Device)
                ? PeakTarget::Device
                : PeakTarget::Session;
        peak->DeviceId  = VmxDeck::Bridge::toManaged(native.deviceId);
        peak->SessionId = VmxDeck::Bridge::toManaged(native.sessionId);
        peak->Level     = native.level;
        peaks->Add(peak);
    }
    return peaks;
}

void
VmxDeckCore::SetPeakPeriodMs(unsigned int periodMs)
{
    if (m_pCore != nullptr)
    {
        m_pCore->setPeakPeriodMs(periodMs);
    }
}

CommandStatus
VmxDeckCore::SetDeviceVolume(
    System::String ^deviceId,
    float           volume
)
{
    if (m_pCore == nullptr)
    {
        return CommandStatus::BackendFailed;
    }
    return static_cast<CommandStatus>(
        m_pCore->setDeviceVolume(VmxDeck::Bridge::toNative(deviceId), volume)
    );
}

CommandStatus
VmxDeckCore::SetDeviceMute(
    System::String ^deviceId,
    bool            muted
)
{
    if (m_pCore == nullptr)
    {
        return CommandStatus::BackendFailed;
    }
    return static_cast<CommandStatus>(
        m_pCore->setDeviceMute(VmxDeck::Bridge::toNative(deviceId), muted)
    );
}

CommandStatus
VmxDeckCore::SetSessionVolume(
    System::String ^deviceId,
    System::String ^sessionId,
    float           volume
)
{
    if (m_pCore == nullptr)
    {
        return CommandStatus::BackendFailed;
    }
    return static_cast<CommandStatus>(m_pCore->setSessionVolume(
        VmxDeck::Bridge::toNative(deviceId),
        VmxDeck::Bridge::toNative(sessionId),
        volume
    ));
}

CommandStatus
VmxDeckCore::SetSessionMute(
    System::String ^deviceId,
    System::String ^sessionId,
    bool            muted
)
{
    if (m_pCore == nullptr)
    {
        return CommandStatus::BackendFailed;
    }
    return static_cast<CommandStatus>(m_pCore->setSessionMute(
        VmxDeck::Bridge::toNative(deviceId),
        VmxDeck::Bridge::toNative(sessionId),
        muted
    ));
}

ClientSnapshot ^VmxDeckCore::GetClientSnapshot()
{
    auto snapshot     = gcnew ClientSnapshot();
    snapshot->Clients = gcnew List<ClientStatus ^>();
    const auto native =
        (m_pCore != nullptr) ? m_pCore->clientSnapshot()
                             : vmxdeck::host_service::ClientHostSnapshot{};
    snapshot->Serial = toManaged(native.serial);
    snapshot->Tcp    = toManaged(native.tcp);
    snapshot->Web    = toManaged(native.web);
    for (const auto &client : native.clients)
    {
        auto managed = toManaged(client);
        managed->CanUpdateFirmware =
            (m_pCore != nullptr) && m_pCore->canUpdateFirmware(client);
        managed->CanInstallFirmware =
            (m_pCore != nullptr) && m_pCore->canInstallFirmware(client);
        snapshot->Clients->Add(managed);
    }
    const auto &update                 = native.firmwareUpdate;
    snapshot->FirmwareUpdate           = gcnew FirmwareUpdateStatus();
    snapshot->FirmwareUpdate->Step     = static_cast<FirmwareUpdateStep>(update.step);
    snapshot->FirmwareUpdate->ClientId = update.clientId;
    snapshot->FirmwareUpdate->Version  = VmxDeck::Bridge::toManaged(update.version);
    snapshot->FirmwareUpdate->Percent  = update.percent;
    snapshot->FirmwareUpdate->Message  = VmxDeck::Bridge::toManaged(update.message);
    return snapshot;
}

bool
VmxDeckCore::TakeClientChanges()
{
    return (m_pCore != nullptr) && !m_pCore->takeClientEvents().empty();
}

PairingOffer ^VmxDeckCore::BeginPairing()
{
    if (m_pCore == nullptr)
    {
        return nullptr;
    }
    const auto native = m_pCore->beginPairing();
    if (!native.bValid)
    {
        return nullptr;
    }
    auto offer       = gcnew PairingOffer();
    offer->Code      = VmxDeck::Bridge::toManaged(native.code);
    offer->ExpiresAt = fromUnixMs(native.expiresAtUnixMs);
    offer->Url       = VmxDeck::Bridge::toManaged(native.url);
    offer->QrSize    = static_cast<int>(native.qrSize);
    offer->QrModules = gcnew array<bool>(static_cast<int>(native.qrModules.size()));
    for (int i = 0; i < offer->QrModules->Length; ++i)
    {
        offer->QrModules[i] = native.qrModules[static_cast<size_t>(i)] != 0U;
    }
    return offer;
}

void
VmxDeckCore::CancelPairing()
{
    if (m_pCore != nullptr)
    {
        m_pCore->cancelPairing();
    }
}

List<PairedClient ^> ^VmxDeckCore::GetPairedClients()
{
    auto out = gcnew List<PairedClient ^>();
    if (m_pCore == nullptr)
    {
        return out;
    }
    for (const auto &client : m_pCore->pairedClients())
    {
        auto managed      = gcnew PairedClient();
        managed->Id       = VmxDeck::Bridge::toManaged(client.id);
        managed->Name     = VmxDeck::Bridge::toManaged(client.name);
        managed->PairedAt = fromUnixMs(client.pairedAtUnixMs);
        managed->LastSeen = fromUnixMs(client.lastSeenUnixMs);
        out->Add(managed);
    }
    return out;
}

bool
VmxDeckCore::RevokePairedClient(System::String ^id)
{
    return (m_pCore != nullptr) &&
           m_pCore->revokePairedClient(VmxDeck::Bridge::toNative(id));
}

bool
VmxDeckCore::ApproveClient(unsigned long long clientId)
{
    return (m_pCore != nullptr) && m_pCore->approveClient(clientId);
}

bool
VmxDeckCore::SetFirmwareDirectory(System::String ^dirPath)
{
    return (m_pCore != nullptr) &&
           m_pCore->setFirmwareDirectory(VmxDeck::Bridge::toNative(dirPath));
}

bool
VmxDeckCore::SetFirmwarePackage(System::String ^path)
{
    return (m_pCore != nullptr) &&
           m_pCore->setFirmwarePackage(VmxDeck::Bridge::toNative(path));
}

System::String ^VmxDeckCore::BundledFirmwareVersion::get()
{
    const uint32_t version =
        (m_pCore != nullptr) ? m_pCore->firmwarePackageVersion() : 0U;
    return (version == 0U) ? System::String::Empty
                           : VmxDeck::Bridge::toManaged(
                                 vmxdeck::app_core::AppCore::formatFirmwareVersion(
                                     version
                                 )
                             );
}

bool
VmxDeckCore::UpdateFirmware(unsigned long long clientId)
{
    return (m_pCore != nullptr) && m_pCore->updateFirmware(clientId);
}

FirmwarePackageInfo ^VmxDeckCore::BundledFirmware::get()
{
    return (m_pCore != nullptr) ? toManaged(m_pCore->bundledFirmware())
                                : nullptr;
}

FirmwarePackageInfo ^VmxDeckCore::BundledFirmwareForBoard(unsigned int boardId)
{
    return (m_pCore != nullptr)
               ? toManaged(m_pCore->bundledFirmwareForBoard(boardId))
               : nullptr;
}

FirmwarePackageInfo ^VmxDeckCore::InspectFirmwarePackage(System::String ^path)
{
    return toManaged(vmxdeck::app_core::AppCore::inspectFirmwarePackage(
        VmxDeck::Bridge::toNative(path)
    ));
}

bool
VmxDeckCore::InstallFirmware(
    unsigned long long clientId,
    System::String ^path
)
{
    return (m_pCore != nullptr) &&
           m_pCore->installFirmware(clientId, VmxDeck::Bridge::toNative(path));
}

FirmwareReleaseListResult ^
VmxDeckCore::ParseGitHubFirmwareReleases(System::String ^releasesJson)
{
    const auto native = vmxdeck::app_core::AppCore::parseGitHubFirmwareReleases(
        VmxDeck::Bridge::toNative(releasesJson)
    );
    auto managed      = gcnew FirmwareReleaseListResult();
    managed->Ok       = native.bOk;
    managed->Error    = VmxDeck::Bridge::toManaged(native.error);
    managed->Releases = gcnew List<FirmwareReleaseInfo ^>(
        static_cast<int>(native.releases.size())
    );
    for (const auto &item : native.releases)
    {
        auto entry         = gcnew FirmwareReleaseInfo();
        entry->Version     = VmxDeck::Bridge::toManaged(item.version);
        entry->VersionCode = item.versionCode;
        entry->BoardTag    = VmxDeck::Bridge::toManaged(item.boardTag);
        entry->Tag         = VmxDeck::Bridge::toManaged(item.tag);
        entry->AssetName   = VmxDeck::Bridge::toManaged(item.assetName);
        entry->AssetUrl    = VmxDeck::Bridge::toManaged(item.assetUrl);
        entry->SumsUrl     = VmxDeck::Bridge::toManaged(item.sumsUrl);
        entry->PublishedAt = VmxDeck::Bridge::toManaged(item.publishedAt);
        managed->Releases->Add(entry);
    }
    return managed;
}

FirmwareChecksumStatus
VmxDeckCore::VerifyFirmwareDownload(
    System::String ^assetName,
    System::String ^sumsText,
    array<unsigned char> ^payload
)
{
    if ((payload == nullptr) || (payload->Length == 0))
    {
        return static_cast<FirmwareChecksumStatus>(
            vmxdeck::app_core::AppCore::verifyFirmwareDownload(
                VmxDeck::Bridge::toNative(assetName),
                VmxDeck::Bridge::toNative(sumsText), nullptr, 0U
            )
        );
    }
    pin_ptr<unsigned char> pBytes = &payload[0];
    return static_cast<FirmwareChecksumStatus>(
        vmxdeck::app_core::AppCore::verifyFirmwareDownload(
            VmxDeck::Bridge::toNative(assetName),
            VmxDeck::Bridge::toNative(sumsText),
            static_cast<const uint8_t *>(static_cast<unsigned char *>(pBytes)),
            static_cast<size_t>(payload->Length)
        )
    );
}

void
VmxDeckCore::RaiseWake()
{
    Wake(this, System::EventArgs::Empty);
}

/* ==== Static Function Implementations ===================================== */

namespace
{

/** @brief AppCore's wake handler: raises `Wake` on the core, if it is
 *         still alive (the handle is weak). */
void
wakeThunk(void *pContext)
{
    auto handle = GCHandle::FromIntPtr(System::IntPtr(pContext));
    auto core   = dynamic_cast<VmxDeckCore ^>(handle.Target);
    if (core != nullptr)
    {
        core->RaiseWake();
    }
}

vmxdeck::app_core::AppSettings
toNative(Settings ^settings)
{
    vmxdeck::app_core::AppSettings native;
    if (settings == nullptr)
    {
        return native;
    }
    native.bSerialEnabled = settings->SerialEnabled;
    native.serialPort     = VmxDeck::Bridge::toNative(settings->SerialPort);
    native.serialBaudRate = settings->SerialBaudRate;
    native.bTcpEnabled    = settings->TcpEnabled;
    native.tcpBindHost    = VmxDeck::Bridge::toNative(settings->TcpBindHost);
    native.tcpPort        = settings->TcpPort;
    native.maxTcpClients  = settings->MaxTcpClients;
    native.bWebEnabled    = settings->WebEnabled;
    native.webBindHost    = VmxDeck::Bridge::toNative(settings->WebBindHost);
    native.webPort        = settings->WebPort;
    native.bRequirePairing = settings->RequirePairing;
    native.pairingFile     = VmxDeck::Bridge::toNative(settings->PairingFile);
    return native;
}

Settings ^toManaged(const vmxdeck::app_core::AppSettings &settings)
{
    auto managed            = gcnew Settings();
    managed->SerialEnabled  = settings.bSerialEnabled;
    managed->SerialPort     = VmxDeck::Bridge::toManaged(settings.serialPort);
    managed->SerialBaudRate = settings.serialBaudRate;
    managed->TcpEnabled     = settings.bTcpEnabled;
    managed->TcpBindHost    = VmxDeck::Bridge::toManaged(settings.tcpBindHost);
    managed->TcpPort        = settings.tcpPort;
    managed->MaxTcpClients  = settings.maxTcpClients;
    managed->WebEnabled     = settings.bWebEnabled;
    managed->WebBindHost    = VmxDeck::Bridge::toManaged(settings.webBindHost);
    managed->WebPort        = settings.webPort;
    managed->RequirePairing = settings.bRequirePairing;
    managed->PairingFile    = VmxDeck::Bridge::toManaged(settings.pairingFile);
    return managed;
}

Device ^toManaged(const vmxdeck::mixer_model::Device &device)
{
    auto managed       = gcnew Device();
    managed->Id        = VmxDeck::Bridge::toManaged(device.id);
    managed->Name      = VmxDeck::Bridge::toManaged(device.name);
    managed->IconPath  = VmxDeck::Bridge::toManaged(device.iconPath);
    managed->State     = static_cast<DeviceState>(device.state);
    managed->IsDefault = device.bIsDefault;
    managed->Volume    = device.volume;
    managed->IsMuted   = device.bIsMuted;
    return managed;
}

Session ^toManaged(const vmxdeck::mixer_model::Session &session)
{
    auto managed       = gcnew Session();
    managed->DeviceId  = VmxDeck::Bridge::toManaged(session.deviceId);
    managed->Id        = VmxDeck::Bridge::toManaged(session.id);
    managed->ProcessId = session.processId;
    managed->Name      = VmxDeck::Bridge::toManaged(session.name);
    managed->IconPath  = VmxDeck::Bridge::toManaged(session.iconPath);
    managed->State     = static_cast<SessionState>(session.state);
    managed->Capability     =
        static_cast<ControlCapability>(session.controlCapability);
    managed->IsSystemSounds = session.bIsSystemSounds;
    managed->Volume         = session.volume;
    managed->IsMuted        = session.bIsMuted;
    return managed;
}

SerialSourceStatus ^toManaged(
    const vmxdeck::host_service::SerialSourceStatus &status
)
{
    auto managed      = gcnew SerialSourceStatus();
    managed->State    = static_cast<SerialSourceState>(status.state);
    managed->Endpoint = VmxDeck::Bridge::toManaged(status.endpoint);
    return managed;
}

NetworkSourceStatus ^toManaged(const vmxdeck::host_service::TcpSourceStatus &status)
{
    auto managed      = gcnew NetworkSourceStatus();
    managed->State    = static_cast<NetworkSourceState>(status.state);
    managed->Endpoint = VmxDeck::Bridge::toManaged(status.endpoint);
    managed->Error    = VmxDeck::Bridge::toManaged(status.error);
    return managed;
}

ClientStatus ^toManaged(const vmxdeck::host_service::ClientStatus &client)
{
    auto managed      = gcnew ClientStatus();
    managed->Id       = client.id;
    managed->Kind     = static_cast<ClientKind>(client.kind);
    managed->State    = static_cast<ClientState>(client.state);
    managed->Endpoint = VmxDeck::Bridge::toManaged(client.endpoint);
    managed->DeviceDescription =
        VmxDeck::Bridge::toManaged(client.deviceDescription);
    managed->Epoch           = client.epoch;
    managed->LastReason      = VmxDeck::Bridge::toManaged(client.lastReason);
    managed->PairedName = VmxDeck::Bridge::toManaged(client.pairedDeviceName);
    managed->PairingRequestName =
        VmxDeck::Bridge::toManaged(client.pairingRequestName);
    managed->FramesRx        = client.stats.framesRx;
    managed->FramesTx        = client.stats.framesTx;
    managed->CommandsHandled = client.stats.commandsHandled;
    managed->FirmwareVersion =
        (client.firmwareVersion == 0U)
            ? System::String::Empty
            : VmxDeck::Bridge::toManaged(
                  vmxdeck::app_core::AppCore::formatFirmwareVersion(
                      client.firmwareVersion
                  )
              );
    managed->FirmwareVersionCode = client.firmwareVersion;
    managed->Port                = VmxDeck::Bridge::toManaged(client.port);
    managed->UsbProduct = VmxDeck::Bridge::toManaged(client.usbProduct);
    managed->UsbSerialNumber =
        VmxDeck::Bridge::toManaged(client.usbSerialNumber);
    managed->BoardId   = client.boardId;
    managed->BoardName = VmxDeck::Bridge::toManaged(
        vmxdeck::app_core::AppCore::boardName(client.boardId)
    );
    managed->BoardReleaseTag = VmxDeck::Bridge::toManaged(
        vmxdeck::app_core::AppCore::boardReleaseTag(client.boardId)
    );
    managed->BootloaderVersion =
        (client.bootloaderVersion == 0U)
            ? System::String::Empty
            : VmxDeck::Bridge::toManaged(
                  vmxdeck::app_core::AppCore::formatFirmwareVersion(
                      client.bootloaderVersion
                  )
              );
    managed->HasBootloader = client.bHasBootloader;
    managed->IsConfirmed   = client.bConfirmed;
    return managed;
}

FirmwarePackageInfo ^toManaged(const vmxdeck::app_core::FirmwarePackageInfo &info)
{
    if (!info.bValid)
    {
        return nullptr;
    }
    auto managed         = gcnew FirmwarePackageInfo();
    managed->Version     = VmxDeck::Bridge::toManaged(
        vmxdeck::app_core::AppCore::formatFirmwareVersion(info.version)
    );
    managed->VersionCode = info.version;
    managed->BoardId     = info.boardId;
    return managed;
}

System::DateTimeOffset
fromUnixMs(long long unixMs)
{
    return System::DateTimeOffset::FromUnixTimeMilliseconds(unixMs);
}

} // namespace

} // namespace VmxDeck::Bridge
