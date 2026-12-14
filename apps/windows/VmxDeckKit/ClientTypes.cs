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

    internal static ClientInfo From(ClientStatus c) =>
        new(c.Id, c.Kind, c.State, c.Endpoint, c.DeviceDescription, c.Epoch, c.LastReason,
            c.PairedName ?? "", c.PairingRequestName ?? "", c.FirmwareVersion ?? "", c.CanUpdateFirmware);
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
