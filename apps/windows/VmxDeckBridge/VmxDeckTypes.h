/**
 * @file VmxDeckTypes.h
 * @brief The .NET types `VmxDeck::Bridge::VmxDeckCore` hands out: managed copies of
 *        AppCore's mixer, client and settings types.
 *
 * Plain data with settable properties; the C# side (VmxDeckKit) turns them into
 * its own immutable records. The enums keep the native enums' order.
 */
#pragma once

namespace VmxDeck::Bridge
{

/* ==== Mixer =============================================================== */

/** @brief `vmxdeck::mixer_model::DeviceState`. */
public enum class DeviceState
{
    Active,
    Disabled,
    NotPresent,
    Unplugged,
    Unknown,
};

/** @brief `vmxdeck::mixer_model::SessionState`. */
public enum class SessionState
{
    Active,
    Inactive,
    Expired,
    Unknown,
};

/** @brief `vmxdeck::mixer_model::ControlCapability`. */
public enum class ControlCapability
{
    Full,
    PendingAuthorization,
    Unsupported,
};

/** @brief `vmxdeck::mixer_model::CommandStatus`. */
public enum class CommandStatus
{
    Ok,
    UnknownTarget,
    NotControllable,
    InvalidValue,
    BackendFailed,
};

/** @brief `vmxdeck::mixer_model::PeakTarget`. */
public enum class PeakTarget
{
    Device,
    Session,
};

/** @brief `vmxdeck::mixer_model::Device`. */
public ref class Device sealed
{
  public:
    property System::String ^Id;
    property System::String ^Name;
    property System::String ^IconPath;
    property DeviceState State;
    property bool        IsDefault;
    property float       Volume; /**< 0.0 to 1.0. */
    property bool        IsMuted;
};

/** @brief `vmxdeck::mixer_model::Session`. */
public ref class Session sealed
{
  public:
    property System::String ^DeviceId;
    property System::String ^Id;
    property unsigned int     ProcessId;
    property System::String ^Name;
    property System::String ^IconPath;
    property SessionState      State;
    property ControlCapability Capability;
    property bool              IsSystemSounds;
    property float             Volume; /**< 0.0 to 1.0. */
    property bool              IsMuted;
};

/** @brief `vmxdeck::mixer_model::Peak`. */
public ref class Peak sealed
{
  public:
    property PeakTarget      Target;
    property System::String ^DeviceId;
    property System::String ^SessionId; /**< Empty for a device peak. */
    property float           Level;     /**< 0.0 to 1.0. */
};

/** @brief `vmxdeck::mixer_model::Snapshot`. */
public ref class MixerSnapshot sealed
{
  public:
    property System::Collections::Generic::List<Device ^> ^Devices;
    property System::Collections::Generic::List<Session ^> ^Sessions;
};

/* ==== Clients ============================================================= */

/** @brief `vmxdeck::host_service::SerialSourceState`. */
public enum class SerialSourceState
{
    Off,
    WaitingForDevice,
    Serving,
};

/** @brief `vmxdeck::host_service::TcpSourceState`, for TCP and the web mixer. */
public enum class NetworkSourceState
{
    Off,
    Listening,
    Error,
};

/** @brief `vmxdeck::host_service::ClientKind`. */
public enum class ClientKind
{
    Serial,
    Tcp,
    Web,
};

/** @brief `vmxdeck::host_service::ClientState`. */
public enum class ClientState
{
    WaitingForLink,
    LinkUp,
    Connected,
};

/** @brief `vmxdeck::host_service::SerialSourceStatus`. */
public ref class SerialSourceStatus sealed
{
  public:
    property SerialSourceState State;
    property System::String ^Endpoint;
};

/** @brief `vmxdeck::host_service::TcpSourceStatus` (TCP or the web mixer). */
public ref class NetworkSourceStatus sealed
{
  public:
    property NetworkSourceState State;
    property System::String ^Endpoint; /**< `tcp://` or `http://`. */
    property System::String ^Error;
};

/** @brief `vmxdeck::host_service::ClientStatus`, with its session counters. */
public ref class ClientStatus sealed
{
  public:
    property unsigned long long Id;
    property ClientKind         Kind;
    property ClientState        State;
    property System::String ^Endpoint;
    property System::String ^DeviceDescription;
    property unsigned int     Epoch;
    property System::String ^LastReason;
    property System::String ^PairedName; /**< The paired device it signed in
                                              as; empty if none. */
    property System::String ^PairingRequestName; /**< The name it gave when
                                                     it asked to be approved
                                                     without a code; empty
                                                     unless it waits. */
    property unsigned int     FramesRx;
    property unsigned int     FramesTx;
    property unsigned int     CommandsHandled;
    property System::String ^FirmwareVersion; /**< The deck's firmware
                                                   ("0.5.0"); empty until it
                                                   says. */
    property bool CanUpdateFirmware; /**< A deck the bundled firmware would
                                          update (`AppCore::canUpdateFirmware`). */
    property unsigned int FirmwareVersionCode; /**< The same, packed; 0 until
                                                    it says. */
    property System::String ^Port;            /**< The serial port ("COM5"). */
    property System::String ^UsbProduct;      /**< The USB product string. */
    property System::String ^UsbSerialNumber; /**< The USB serial number. */
    property unsigned int     BoardId;        /**< 0 if it didn't say. */
    property System::String ^BoardName; /**< `AppCore::boardName()`. */
    property System::String ^BoardReleaseTag; /**< The tag its firmware
                                                   carries in release asset
                                                   names; empty if unknown. */
    property System::String ^BootloaderVersion; /**< Empty without one. */
    property bool HasBootloader; /**< It can take firmware over USB. */
    property bool IsConfirmed;   /**< Its image is confirmed (not on trial). */
    property bool CanInstallFirmware; /**< It can take any package now: a
                                           reinstall or a downgrade too
                                           (`AppCore::canInstallFirmware`). */
};

/** @brief `vmxdeck::app_core::FirmwarePackageInfo`, for a valid package. */
public ref class FirmwarePackageInfo sealed
{
  public:
    property System::String ^Version; /**< "0.5.0". */
    property unsigned int VersionCode; /**< Packed, for comparing. */
    property unsigned int BoardId;     /**< The board it is built for. */
};

/** @brief `vmxdeck::app_core::FirmwareReleaseInfo`. */
public ref class FirmwareReleaseInfo sealed
{
  public:
    property System::String ^Version;
    property unsigned int    VersionCode;
    property System::String ^BoardTag;
    property System::String ^Tag;
    property System::String ^AssetName;
    property System::String ^AssetUrl;
    property System::String ^SumsUrl;
    property System::String ^PublishedAt;
};

/** @brief `vmxdeck::app_core::FirmwareReleaseListResult`. */
public ref class FirmwareReleaseListResult sealed
{
  public:
    property bool Ok;
    property System::Collections::Generic::List<FirmwareReleaseInfo ^> ^Releases;
    property System::String ^Error;
};

/** @brief `vmxdeck::app_core::FirmwareChecksumStatus`. */
public enum class FirmwareChecksumStatus
{
    Valid,
    NotListed,
    Mismatch,
};

/** @brief `vmxdeck::host_service::FirmwareUpdateStep`. */
public enum class FirmwareUpdateStep
{
    Idle,
    Starting,
    Restarting,
    WaitingForBootloader,
    Checking,
    WaitingForConsent,
    Erasing,
    Writing,
    Verifying,
    WaitingForDeck,
    Succeeded,
    Failed,
};

/** @brief `vmxdeck::host_service::FirmwareUpdateStatus`. */
public ref class FirmwareUpdateStatus sealed
{
  public:
    property FirmwareUpdateStep Step;
    property unsigned long long ClientId;
    property System::String ^Version; /**< The firmware being installed. */
    property int              Percent; /**< Of the whole update, 0-100. */
    property System::String ^Message; /**< The outcome, for people. */
};

/** @brief `vmxdeck::host_service::ClientHostSnapshot`. */
public ref class ClientSnapshot sealed
{
  public:
    property SerialSourceStatus ^Serial;
    property NetworkSourceStatus ^Tcp;
    property NetworkSourceStatus ^Web;
    property System::Collections::Generic::List<ClientStatus ^> ^Clients;
    property FirmwareUpdateStatus ^FirmwareUpdate; /**< The last firmware
                                                        update. */
};

/* ==== Pairing ============================================================= */

/** @brief `vmxdeck::app_core::PairedClient`. */
public ref class PairedClient sealed
{
  public:
    property System::String ^Id;
    property System::String ^Name; /**< e.g. "iPhone · Safari". */
    property System::DateTimeOffset PairedAt;
    property System::DateTimeOffset LastSeen;
};

/** @brief `vmxdeck::app_core::PairingOffer`: a code to show, with the web
 *         mixer's pairing link and QR code while it serves. */
public ref class PairingOffer sealed
{
  public:
    property System::String ^Code; /**< Six digits. */
    property System::DateTimeOffset ExpiresAt;
    property System::String ^Url; /**< Empty while the web mixer is off. */
    property int QrSize; /**< Modules per side; 0 without a `Url`. */
    property array<bool> ^QrModules; /**< `QrSize * QrSize`, row by row;
                                          true is dark. */
};

/* ==== Settings ============================================================ */

/** @brief `vmxdeck::app_core::AppSettings`; a new one holds its defaults. */
public ref class Settings sealed
{
  public:
    Settings();

    property bool            SerialEnabled;
    property System::String ^SerialPort; /**< Empty auto-detects. */
    property unsigned int     SerialBaudRate;
    property bool             TcpEnabled;
    property System::String ^TcpBindHost;
    property unsigned short   TcpPort;
    property unsigned int     MaxTcpClients; /**< Also the web mixer's cap. */
    property bool             WebEnabled;
    property System::String ^WebBindHost;
    property unsigned short   WebPort;
    property bool             RequirePairing; /**< Network clients must
                                                   pair first. */
    property System::String ^PairingFile; /**< Where paired clients are
                                               kept; empty: memory only. */
};

} // namespace VmxDeck::Bridge
