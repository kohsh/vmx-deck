// Value types for the client sources and clients, converted from the
// bridge's types.

using VmxDeck.Bridge;

namespace VmxDeck.Kit;

/// <summary>The serial source: VMX Deck devices on USB serial ports.</summary>
public sealed record SerialSource(SerialSourceState State, string Endpoint)
{
    /// <summary>The source before the host starts.</summary>
    public static SerialSource Off { get; } = new(SerialSourceState.Off, "");

    internal static SerialSource From(SerialSourceStatus s) => new(s.State, s.Endpoint);
}

/// <summary>A network source: TCP wire clients, or the web mixer.</summary>
/// <param name="State">Off, listening or failed.</param>
/// <param name="Endpoint"><c>tcp://host:port</c> (or <c>http://</c> for the
/// web mixer) once listening.</param>
/// <param name="Error">Why listening failed.</param>
public sealed record NetworkSource(NetworkSourceState State, string Endpoint, string Error)
{
    /// <summary>The source before the host starts.</summary>
    public static NetworkSource Off { get; } = new(NetworkSourceState.Off, "", "");

    internal static NetworkSource From(NetworkSourceStatus s) => new(s.State, s.Endpoint, s.Error);
}

/// <summary>One connected (or connecting) client.</summary>
public sealed record ClientInfo(
    ulong Id,
    ClientKind Kind,
    ClientState State,
    string Endpoint,
    string DeviceDescription,
    uint Epoch,
    string LastReason,
    string PairedName = "",
    string PairingRequestName = "",
    string FirmwareVersion = "",
    bool CanUpdateFirmware = false)
{
    /// <summary>Waiting for someone on this PC to approve it.</summary>
    public bool AwaitsApproval => PairingRequestName.Length > 0;

    // Device management: what a deck on USB says about itself.

    /// <summary>The firmware version packed (major &lt;&lt; 24 | minor &lt;&lt; 16 | patch); 0 until it says.</summary>
    public uint FirmwareVersionCode { get; init; }

    /// <summary>The serial port ("COM5"); empty for network clients.</summary>
    public string Port { get; init; } = "";

    /// <summary>The USB product string.</summary>
    public string UsbProduct { get; init; } = "";

    /// <summary>The USB serial number, from the chip's unique ID: it names the deck.</summary>
    public string UsbSerialNumber { get; init; } = "";

    /// <summary>The board ID it reports; 0 from firmware that doesn't say.</summary>
    public uint BoardId { get; init; }

    /// <summary>The board's name ("Black Pill STM32F411CE", or "Unknown").</summary>
    public string BoardName { get; init; } = "";

    /// <summary>The tag its firmware carries in release asset names
    /// ("blackpill-f411"); empty for a board the app doesn't know.</summary>
    public string BoardReleaseTag { get; init; } = "";

    /// <summary>Its bootloader's version; empty without one.</summary>
    public string BootloaderVersion { get; init; } = "";

    /// <summary>It runs under its bootloader, so it can take firmware over USB.</summary>
    public bool HasBootloader { get; init; }

    /// <summary>Its image is confirmed (false while on trial).</summary>
    public bool IsConfirmed { get; init; }

    /// <summary>A deck that can take any firmware package now: a reinstall
    /// or a downgrade too.</summary>
    public bool CanInstallFirmware { get; init; }

    internal static ClientInfo From(ClientStatus c) =>
        new(c.Id, c.Kind, c.State, c.Endpoint, c.DeviceDescription, c.Epoch, c.LastReason,
            c.PairedName ?? "", c.PairingRequestName ?? "", c.FirmwareVersion ?? "", c.CanUpdateFirmware)
        {
            FirmwareVersionCode = c.FirmwareVersionCode,
            Port = c.Port ?? "",
            UsbProduct = c.UsbProduct ?? "",
            UsbSerialNumber = c.UsbSerialNumber ?? "",
            BoardId = c.BoardId,
            BoardName = c.BoardName ?? "",
            BoardReleaseTag = c.BoardReleaseTag ?? "",
            BootloaderVersion = c.BootloaderVersion ?? "",
            HasBootloader = c.HasBootloader,
            IsConfirmed = c.IsConfirmed,
            CanInstallFirmware = c.CanInstallFirmware,
        };
}

/// <summary>Where listing the firmware releases is.</summary>
public enum FirmwareReleasesState
{
    /// <summary>Not asked yet.</summary>
    NotLoaded,
    /// <summary>Asking GitHub.</summary>
    Loading,
    /// <summary>Listed.</summary>
    Loaded,
    /// <summary>Listing failed (see <see cref="VmxDeckModel.FirmwareReleasesError"/>).</summary>
    Failed,
}

/// <summary>What installing a firmware version on a deck would do.</summary>
public enum FirmwareInstallKind
{
    /// <summary>Newer than the deck's (or the deck's is unknown).</summary>
    Update,
    /// <summary>The same version.</summary>
    Reinstall,
    /// <summary>Older: ask first.</summary>
    Downgrade,
}

/// <summary>A firmware package's details.</summary>
/// <param name="Version">"0.5.0".</param>
/// <param name="VersionCode">Packed, for comparing.</param>
/// <param name="BoardId">The board it is built for.</param>
public sealed record FirmwarePackage(string Version, uint VersionCode, uint BoardId)
{
    /// <summary>What installing <paramref name="versionCode"/> on <paramref name="client"/> would be.</summary>
    public static FirmwareInstallKind KindOfInstall(uint versionCode, ClientInfo client) =>
        client.FirmwareVersionCode == 0 || versionCode > client.FirmwareVersionCode
            ? FirmwareInstallKind.Update
            : versionCode == client.FirmwareVersionCode ? FirmwareInstallKind.Reinstall : FirmwareInstallKind.Downgrade;

    /// <summary>Whether it is for <paramref name="client"/>'s board (or the deck
    /// didn't say: its bootloader still refuses another board's image).</summary>
    public bool Fits(ClientInfo client) => client.BoardId == 0 || client.BoardId == BoardId;

    internal static FirmwarePackage? From(FirmwarePackageInfo? p) =>
        p is null ? null : new(p.Version ?? "", p.VersionCode, p.BoardId);
}

/// <summary>The last (or current) deck firmware update.</summary>
/// <param name="Step">Where it is.</param>
/// <param name="ClientId">The deck's client, when it started.</param>
/// <param name="Version">The firmware being installed.</param>
/// <param name="Percent">Of the whole update, 0-100.</param>
/// <param name="Message">The outcome, for people.</param>
public sealed record FirmwareUpdateInfo(FirmwareUpdateStep Step, ulong ClientId, string Version, int Percent, string Message)
{
    /// <summary>None yet.</summary>
    public static FirmwareUpdateInfo Idle { get; } = new(FirmwareUpdateStep.Idle, 0, "", 0, "");

    /// <summary>An update is in progress.</summary>
    public bool IsRunning =>
        Step is not (FirmwareUpdateStep.Idle or FirmwareUpdateStep.Succeeded or FirmwareUpdateStep.Failed);

    /// <summary>What it is doing, for people.</summary>
    public string StepText => Step switch
    {
        FirmwareUpdateStep.Idle => "",
        FirmwareUpdateStep.Starting or FirmwareUpdateStep.Restarting => "Restarting the deck into update mode",
        FirmwareUpdateStep.WaitingForBootloader => "Waiting for the deck",
        FirmwareUpdateStep.Checking => "Checking",
        FirmwareUpdateStep.WaitingForConsent => "Press the deck's button to allow the update",
        FirmwareUpdateStep.Erasing => "Erasing",
        FirmwareUpdateStep.Writing => "Writing",
        FirmwareUpdateStep.Verifying => "Verifying",
        FirmwareUpdateStep.WaitingForDeck => "Restarting the deck",
        FirmwareUpdateStep.Succeeded => $"Updated to {Version}",
        _ => Message.Length > 0 ? Message : "The update failed",
    };

    internal static FirmwareUpdateInfo From(FirmwareUpdateStatus? u) =>
        u is null ? Idle : new(u.Step, u.ClientId, u.Version ?? "", u.Percent, u.Message ?? "");
}

/// <summary>A network client paired with this PC.</summary>
/// <param name="Id">What <see cref="VmxDeckModel.Revoke"/> takes.</param>
/// <param name="Name">What the client called itself, e.g. "iPhone · Safari".</param>
/// <param name="PairedAt">When it paired.</param>
/// <param name="LastSeen">When it last connected.</param>
public sealed record PairedClient(string Id, string Name, DateTimeOffset PairedAt, DateTimeOffset LastSeen)
{
    internal static PairedClient From(Bridge.PairedClient c) => new(c.Id, c.Name, c.PairedAt, c.LastSeen);
}

/// <summary>A pairing code to show, with the web mixer's link and QR code.</summary>
/// <param name="Code">Six digits.</param>
/// <param name="ExpiresAt">When the code lapses.</param>
/// <param name="Url">The web mixer's pairing link; empty while it is off.</param>
/// <param name="QrSize">The QR code's side in modules; 0 without a link.</param>
/// <param name="QrModules"><c>QrSize * QrSize</c> modules, row by row: true is dark.</param>
public sealed record PairingOffer(string Code, DateTimeOffset ExpiresAt, string Url, int QrSize, IReadOnlyList<bool> QrModules)
{
    internal static PairingOffer From(Bridge.PairingOffer o) =>
        new(o.Code, o.ExpiresAt, o.Url, o.QrSize, o.QrModules ?? []);

    /// <summary>True if the module at <paramref name="row"/>, <paramref name="column"/> is dark.</summary>
    public bool IsDark(int row, int column) => QrModules[row * QrSize + column];
}
