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
    string PairingRequestName = "")
{
    /// <summary>Waiting for someone on this PC to approve it.</summary>
    public bool AwaitsApproval => PairingRequestName.Length > 0;

    internal static ClientInfo From(ClientStatus c) =>
        new(c.Id, c.Kind, c.State, c.Endpoint, c.DeviceDescription, c.Epoch, c.LastReason,
            c.PairedName ?? "", c.PairingRequestName ?? "");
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
