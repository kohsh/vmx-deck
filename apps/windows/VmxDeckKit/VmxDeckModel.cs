// The model the app's views read: the core's mixer and client state, kept
// current on the UI thread.

using System.ComponentModel;
using System.Runtime.CompilerServices;
using VmxDeck.Bridge;

namespace VmxDeck.Kit;

/// <summary>The app's view of the mixer and the client sources.</summary>
/// <remarks>
/// Use it on one thread (the UI thread). The core's wakes arrive on a
/// background thread; the model hands each to <c>post</c>, which must run it
/// on that thread (the app passes its DispatcherQueue; tests can pass
/// <c>a =&gt; a()</c> and call <see cref="Refresh"/>). At most one hop is in
/// flight at a time. Peaks are taken with <see cref="PollPeaks"/>, which the
/// app calls from a timer while its flyout is open.
/// </remarks>
public sealed class VmxDeckModel : INotifyPropertyChanged, IDisposable
{
    /// <summary>The peak period the flyout asks for while open (about 30 Hz).</summary>
    public const uint PeakPeriodMs = 33;

    private readonly VmxDeckCore? _core;
    private readonly Action<Action> _post;
    private readonly string _pairingFile;
    private readonly string _appVolumesFile;
    private int _wakePending;
    private bool _peaksActive;

    private IReadOnlyList<MixerDevice> _devices = [];
    private IReadOnlyList<MixerSession> _sessions = [];
    private IReadOnlyDictionary<string, float> _peaks = new Dictionary<string, float>();
    private SerialSource _serial = SerialSource.Off;
    private NetworkSource _tcp = NetworkSource.Off;
    private NetworkSource _web = NetworkSource.Off;
    private IReadOnlyList<ClientInfo> _clients = [];
    private FirmwareUpdateInfo _firmwareUpdate = FirmwareUpdateInfo.Idle;
    private IReadOnlyList<PairedClient> _pairedClients = [];
    private HostSettings _settings = new();
    private bool _isRunning;
    private string _lastError = "";
    private readonly FirmwareReleaseSource _releaseSource;
    private IReadOnlyList<FirmwareRelease> _firmwareReleases = [];
    private FirmwareReleasesState _firmwareReleasesState = FirmwareReleasesState.NotLoaded;
    private string _firmwareReleasesError = "";

    private static readonly Lazy<HttpClient> s_http = new(() => new HttpClient { Timeout = TimeSpan.FromSeconds(60) });

    /// <summary>A model on the system mixer, or the synthetic mock mixer for
    /// demos, screenshots and tests. Paired clients are kept in
    /// <paramref name="pairingFile"/>, and each app's volume in
    /// <c>app-volumes.txt</c> beside it; without one they last until the app
    /// quits, and app volumes aren't remembered. Decks running older firmware
    /// are offered matching packages from <paramref name="firmwareDirectory"/>
    /// (by default <c>firmware\</c> beside the app), or
    /// <paramref name="firmwarePackage"/> (<c>client.embr</c>). Other versions
    /// are listed and downloaded from GitHub releases by
    /// <paramref name="releaseSource"/>.</summary>
    public VmxDeckModel(
        bool mockMixer, Action<Action> post, string? pairingFile = null, string? firmwarePackage = null,
        FirmwareReleaseSource? releaseSource = null, string? firmwareDirectory = null)
    {
        _post = post;
        _releaseSource = releaseSource ?? new FirmwareReleaseSource(s_http.Value);
        _pairingFile = pairingFile ?? "";
        _appVolumesFile = string.IsNullOrEmpty(pairingFile)
            ? ""
            : Path.Combine(Path.GetDirectoryName(pairingFile) ?? "", "app-volumes.txt");
        _core = VmxDeckCore.Create(mockMixer, _appVolumesFile);
        if (_core is null)
        {
            _lastError = VmxDeckCore.LastCreateError;
            return;
        }
        _core.Wake += OnWake;
        var loaded = false;
        var dir = firmwareDirectory
            ?? (firmwarePackage is null ? Path.Combine(AppContext.BaseDirectory, "firmware") : null);
        if (!string.IsNullOrEmpty(dir) && Directory.Exists(dir))
        {
            loaded = _core.SetFirmwareDirectory(dir);
        }
        if (!loaded)
        {
            var package = firmwarePackage ?? Path.Combine(AppContext.BaseDirectory, "client.embr");
            if (File.Exists(package))
            {
                loaded = _core.SetFirmwarePackage(package);
            }
        }
        if (loaded)
        {
            BundledFirmwareVersion = _core.BundledFirmwareVersion;
            BundledFirmware = FirmwarePackage.From(_core.BundledFirmware);
        }
    }

    /// <summary>The firmware the app bundles and offers its decks; empty without one.</summary>
    public string BundledFirmwareVersion { get; } = "";

    /// <summary>That package's details; null without one.</summary>
    public FirmwarePackage? BundledFirmware { get; }

    /// <summary>The bundled firmware package matching <paramref name="client"/>'s
    /// board (or the sole bundled package when <c>BoardId == 0</c>); null if
    /// none matches.</summary>
    public FirmwarePackage? BundledFirmwareFor(ClientInfo client) =>
        FirmwarePackage.From(_core?.BundledFirmwareForBoard(client.BoardId));

    /// <summary>Deck firmware from the project's GitHub releases (every
    /// board), newest first, once <see cref="LoadFirmwareReleasesAsync"/> has
    /// listed them.</summary>
    public IReadOnlyList<FirmwareRelease> FirmwareReleases
    {
        get => _firmwareReleases; private set => Set(ref _firmwareReleases, value);
    }

    /// <summary>Where listing <see cref="FirmwareReleases"/> is.</summary>
    public FirmwareReleasesState FirmwareReleasesState
    {
        get => _firmwareReleasesState; private set => Set(ref _firmwareReleasesState, value);
    }

    /// <summary>Why listing failed; empty unless it did.</summary>
    public string FirmwareReleasesError
    {
        get => _firmwareReleasesError; private set => Set(ref _firmwareReleasesError, value);
    }

    /// <summary>Lists the deck firmware in the project's GitHub releases.</summary>
    public async Task LoadFirmwareReleasesAsync()
    {
        if (FirmwareReleasesState == FirmwareReleasesState.Loading)
        {
            return;
        }
        FirmwareReleasesState = FirmwareReleasesState.Loading;
        try
        {
            FirmwareReleases = await _releaseSource.ListAsync();
            FirmwareReleasesError = "";
            FirmwareReleasesState = FirmwareReleasesState.Loaded;
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException or InvalidDataException
                                      or InvalidOperationException or UriFormatException)
        {
            FirmwareReleasesError = e.Message;
            FirmwareReleasesState = FirmwareReleasesState.Failed;
        }
    }

    /// <summary>The releases with firmware for <paramref name="client"/>'s
    /// board, other than the bundled version for that board, newest first.</summary>
    public IReadOnlyList<FirmwareRelease> FirmwareReleasesFor(ClientInfo client)
    {
        if (client.BoardReleaseTag.Length == 0)
        {
            return [];
        }
        var bundledVersion = BundledFirmwareFor(client)?.VersionCode;
        return [.. FirmwareReleases.Where(r => r.BoardTag == client.BoardReleaseTag
                                               && r.VersionCode != bundledVersion)];
    }

    /// <summary>Installs the bundled firmware on <paramref name="client"/>
    /// whatever it runs: an update, a reinstall or a downgrade
    /// (<see cref="ClientInfo.CanInstallFirmware"/>). False if it couldn't start.</summary>
    public bool InstallBundledFirmware(ClientInfo client)
    {
        if (_core is null || !client.CanInstallFirmware)
        {
            return false;
        }
        var started = _core.UpdateFirmware(client.Id);
        RefreshCore(force: true);
        return started;
    }

    /// <summary>Downloads <paramref name="release"/>, checks it (its
    /// SHA256SUMS, then that it is a package for the deck's board) and
    /// installs it on <paramref name="client"/>; watch <see cref="FirmwareUpdate"/>.</summary>
    /// <exception cref="InvalidDataException">The download or the check failed.</exception>
    /// <exception cref="InvalidOperationException">The update couldn't start.</exception>
    public async Task InstallReleaseAsync(FirmwareRelease release, ClientInfo client)
    {
        var file = await _releaseSource.DownloadAsync(release);
        if (_core is null)
        {
            throw new InvalidOperationException("The app's core isn't running.");
        }
        var package = FirmwarePackage.From(VmxDeckCore.InspectFirmwarePackage(file))
            ?? throw new InvalidDataException($"{release.AssetName} isn't a firmware package.");
        if (!package.Fits(client))
        {
            throw new InvalidDataException($"{release.AssetName} is for another board.");
        }
        var started = _core.InstallFirmware(client.Id, file);
        RefreshCore(force: true);
        if (!started)
        {
            throw new InvalidOperationException("The deck couldn't start the update (another one may be running).");
        }
    }

    /// <summary>The last (or current) deck firmware update.</summary>
    public FirmwareUpdateInfo FirmwareUpdate { get => _firmwareUpdate; private set => Set(ref _firmwareUpdate, value); }

    /// <summary>Installs the bundled firmware on a deck that can take it
    /// (<see cref="ClientInfo.CanUpdateFirmware"/>); watch
    /// <see cref="FirmwareUpdate"/>. False if it couldn't start.</summary>
    public bool UpdateFirmware(ClientInfo client)
    {
        if (_core is null)
        {
            return false;
        }
        var started = _core.UpdateFirmware(client.Id);
        RefreshCore(force: true);
        return started;
    }

    /// <inheritdoc/>
    public event PropertyChangedEventHandler? PropertyChanged;

    /// <summary>False if the mixer could not be created (see <see cref="LastError"/>).</summary>
    public bool IsAvailable => _core is not null;

    /// <summary>Output devices, default first.</summary>
    public IReadOnlyList<MixerDevice> Devices { get => _devices; private set => Set(ref _devices, value); }

    /// <summary>App sessions, by device, then name (system sounds last).</summary>
    public IReadOnlyList<MixerSession> Sessions { get => _sessions; private set => Set(ref _sessions, value); }

    /// <summary>Latest peak (0 to 1) per device and session; see <see cref="PeakKeys"/>.</summary>
    public IReadOnlyDictionary<string, float> Peaks { get => _peaks; private set => Set(ref _peaks, value); }

    /// <summary>The serial source.</summary>
    public SerialSource Serial { get => _serial; private set => Set(ref _serial, value); }

    /// <summary>The TCP source (network clients).</summary>
    public NetworkSource Tcp { get => _tcp; private set => Set(ref _tcp, value); }

    /// <summary>The web mixer source.</summary>
    public NetworkSource Web { get => _web; private set => Set(ref _web, value); }

    /// <summary>Connected clients, oldest first.</summary>
    public IReadOnlyList<ClientInfo> Clients { get => _clients; private set => Set(ref _clients, value); }

    /// <summary>Network clients paired with this PC, most recently paired first.</summary>
    public IReadOnlyList<PairedClient> PairedClients { get => _pairedClients; private set => Set(ref _pairedClients, value); }

    /// <summary>The settings last started or applied.</summary>
    public HostSettings Settings { get => _settings; private set => Set(ref _settings, value); }

    /// <summary>True between <see cref="Start"/> and <see cref="Stop"/>.</summary>
    public bool IsRunning { get => _isRunning; private set => Set(ref _isRunning, value); }

    /// <summary>The last failure, for showing to the user; empty if none.</summary>
    public string LastError { get => _lastError; private set => Set(ref _lastError, value); }

    // ---- Lifecycle ----

    /// <summary>Starts the mixer and the client sources in <paramref name="settings"/>;
    /// false if a source failed (see <see cref="LastError"/>).</summary>
    public bool Start(HostSettings settings)
    {
        if (_core is null)
        {
            return false;
        }
        Settings = settings;
        var ok = _core.Start(ToBridge(settings));
        RefreshCore(force: true);
        return ok;
    }

    /// <summary>Stops the client sources and the mixer.</summary>
    public void Stop()
    {
        if (_core is null)
        {
            return;
        }
        SetPeaksActive(false);
        _core.Stop();
        RefreshCore(force: true);
    }

    /// <summary>Applies new settings, restarting only the sources that changed.</summary>
    public bool Apply(HostSettings settings)
    {
        if (_core is null)
        {
            return false;
        }
        Settings = settings;
        var ok = _core.ApplySettings(ToBridge(settings));
        RefreshCore(force: true);
        return ok;
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        if (_core is null)
        {
            return;
        }
        _core.Wake -= OnWake;
        _core.Dispose();
    }

    private Settings ToBridge(HostSettings settings)
    {
        var bridge = settings.ToBridge();
        bridge.PairingFile = _pairingFile;
        return bridge;
    }

    // ---- Pairing ----

    /// <summary>Makes a new pairing code, replacing any shown before; null if
    /// none could be made.</summary>
    public PairingOffer? BeginPairing()
    {
        var offer = _core?.BeginPairing();
        return offer is null ? null : PairingOffer.From(offer);
    }

    /// <summary>Withdraws the pairing code.</summary>
    public void CancelPairing() => _core?.CancelPairing();

    /// <summary>Pairs a client that asked to be approved, under the name
    /// it gave.</summary>
    public void Approve(ClientInfo client)
    {
        if (_core is null)
        {
            return;
        }
        _core.ApproveClient(client.Id);
        RefreshCore(force: true);
    }

    /// <summary>Forgets a paired client and disconnects it.</summary>
    public void Revoke(PairedClient client)
    {
        if (_core is null)
        {
            return;
        }
        _core.RevokePairedClient(client.Id);
        RefreshCore(force: true);
    }

    // ---- Mixer commands ----

    /// <summary>Sets a device's volume (0 to 1).</summary>
    /// <exception cref="MixerCommandException">The mixer refused.</exception>
    public void SetVolume(MixerDevice device, float volume) =>
        Check(_core?.SetDeviceVolume(device.Id, volume));

    /// <summary>Mutes or unmutes a device.</summary>
    /// <exception cref="MixerCommandException">The mixer refused.</exception>
    public void SetMuted(MixerDevice device, bool muted) =>
        Check(_core?.SetDeviceMute(device.Id, muted));

    /// <summary>Sets a session's volume (0 to 1).</summary>
    /// <exception cref="MixerCommandException">The mixer refused.</exception>
    public void SetVolume(MixerSession session, float volume) =>
        Check(_core?.SetSessionVolume(session.DeviceId, session.SessionId, volume));

    /// <summary>Mutes or unmutes a session.</summary>
    /// <exception cref="MixerCommandException">The mixer refused.</exception>
    public void SetMuted(MixerSession session, bool muted) =>
        Check(_core?.SetSessionMute(session.DeviceId, session.SessionId, muted));

    /// <summary>The sessions playing on <paramref name="device"/>.</summary>
    public IReadOnlyList<MixerSession> SessionsOn(MixerDevice device) =>
        Sessions.Where(s => s.DeviceId == device.Id).ToList();

    // ---- Peaks ----

    /// <summary>Samples peaks while the flyout is open; off otherwise, so the
    /// app costs nothing in the tray.</summary>
    public void SetPeaksActive(bool active)
    {
        if (_core is null || active == _peaksActive)
        {
            return;
        }
        _peaksActive = active;
        _core.SetPeakPeriodMs(active ? PeakPeriodMs : 0U);
        if (!active)
        {
            Peaks = new Dictionary<string, float>();
        }
    }

    /// <summary>Takes the peaks sampled since the last call.</summary>
    public void PollPeaks()
    {
        if (_core is null)
        {
            return;
        }
        var batch = _core.TakePeaks();
        if (batch.Count == 0)
        {
            return;
        }
        var next = new Dictionary<string, float>(Peaks);
        foreach (var p in batch)
        {
            var key = p.Target == PeakTarget.Device
                ? PeakKeys.Device(p.DeviceId)
                : PeakKeys.Session(p.DeviceId, p.SessionId);
            next[key] = p.Level;
        }
        Peaks = next;
    }

    // ---- Refresh ----

    /// <summary>Re-reads whatever changed. Runs after each wake; public for tests.</summary>
    public void Refresh() => RefreshCore(force: false);

    private void RefreshCore(bool force)
    {
        if (_core is null)
        {
            return;
        }
        // The events only say that something changed; the snapshots are
        // small, so re-read them rather than replaying each event.
        if (_core.TakeMixerChanges() || force || Devices.Count == 0)
        {
            ReadMixer(_core.GetMixerSnapshot());
        }
        if (_core.TakeClientChanges() || force)
        {
            ReadClients(_core.GetClientSnapshot());
        }
        IsRunning = _core.IsRunning;
        LastError = _core.LastError;
    }

    private void ReadMixer(MixerSnapshot snapshot)
    {
        var devices = snapshot.Devices.Select(MixerDevice.From)
            .OrderBy(d => d.IsDefault ? 0 : 1)
            .ThenBy(d => d.Name, StringComparer.CurrentCultureIgnoreCase)
            .ToList();
        var sessions = snapshot.Sessions.Select(MixerSession.From)
            .OrderBy(s => s.DeviceId, StringComparer.Ordinal)
            .ThenBy(s => s.IsSystemSounds ? 1 : 0)
            .ThenBy(s => s.Name, StringComparer.CurrentCultureIgnoreCase)
            .ToList();
        if (!devices.SequenceEqual(Devices))
        {
            Devices = devices;
        }
        if (!sessions.SequenceEqual(Sessions))
        {
            Sessions = sessions;
        }
    }

    private void ReadClients(ClientSnapshot snapshot)
    {
        Serial = SerialSource.From(snapshot.Serial);
        Tcp = NetworkSource.From(snapshot.Tcp);
        Web = NetworkSource.From(snapshot.Web);
        FirmwareUpdate = FirmwareUpdateInfo.From(snapshot.FirmwareUpdate);
        var clients = snapshot.Clients.Select(ClientInfo.From).ToList();
        if (!clients.SequenceEqual(Clients))
        {
            Clients = clients;
        }
        var paired = (_core?.GetPairedClients() ?? []).Select(PairedClient.From).ToList();
        if (!paired.SequenceEqual(PairedClients))
        {
            PairedClients = paired;
        }
    }

    private void OnWake(object? sender, EventArgs e)
    {
        if (Interlocked.Exchange(ref _wakePending, 1) == 1)
        {
            return;
        }
        _post(() =>
        {
            Volatile.Write(ref _wakePending, 0);
            Refresh();
        });
    }

    private static void Check(CommandStatus? status)
    {
        var result = status ?? CommandStatus.BackendFailed;
        if (result != CommandStatus.Ok)
        {
            throw new MixerCommandException(result);
        }
    }

    private void Set<T>(ref T field, T value, [CallerMemberName] string name = "")
    {
        if (EqualityComparer<T>.Default.Equals(field, value))
        {
            return;
        }
        field = value;
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));
    }
}
