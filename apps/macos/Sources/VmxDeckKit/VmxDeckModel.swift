// The observable model the app's views read: AppCore's mixer and client
// state, kept current on the main actor.

import CVmxDeckAppCore
import Foundation
import Observation
import Synchronization

/// AppCore, owned off the main actor so it can be torn down from `deinit`.
private final class CoreHandle: @unchecked Sendable {
    // AppCore is internally synchronized; the handle only owns it.
    var core: vmxdeck.app_core.AppCore
    let relay = WakeRelay()

    init(_ core: vmxdeck.app_core.AppCore) {
        self.core = core
        self.core.setWakeHandler(
            { pContext in
                guard let pContext else { return }
                Unmanaged<WakeRelay>.fromOpaque(pContext).takeUnretainedValue().fire()
            },
            Unmanaged.passUnretained(relay).toOpaque())
    }

    deinit {
        // After this returns no wake can run, so the relay may go.
        core.setWakeHandler(nil, nil)
        core.stop()
    }
}

/// Carries AppCore's background-thread wakes to the main actor, at most one
/// hop in flight at a time.
private final class WakeRelay: @unchecked Sendable {
    private let bPending = Atomic<Bool>(false)
    // Read and written only on the main actor.
    nonisolated(unsafe) weak var model: VmxDeckModel?

    func fire() {
        guard bPending.compareExchange(expected: false, desired: true, ordering: .acquiringAndReleasing).exchanged
        else { return }
        Task { @MainActor in
            self.bPending.store(false, ordering: .releasing)
            self.model?.refresh()
        }
    }
}

/// The app's view of the mixer and the client sources.
@MainActor
@Observable
public final class VmxDeckModel {
    /// Output devices, default first.
    public private(set) var devices: [MixerDevice] = []
    /// App sessions, sorted by device, then name.
    public private(set) var sessions: [MixerSession] = []
    /// Latest peak (0 to 1) per device and session; see `peakKey`.
    public private(set) var peaks: [String: Float] = [:]
    public private(set) var serial = SerialSourceStatus()
    public private(set) var tcp = TcpSourceStatus()
    /// The web mixer source.
    public private(set) var web = WebSourceStatus()
    public private(set) var clients: [ClientInfo] = []
    /// The last (or current) deck firmware update.
    public private(set) var firmwareUpdate = FirmwareUpdateInfo()
    /// The firmware the app bundles and offers its decks; empty without one.
    public private(set) var bundledFirmwareVersion = ""
    /// That package's details; nil without one.
    public private(set) var bundledFirmware: FirmwarePackage?
    /// Deck firmware from the project's GitHub releases (every board), newest
    /// first, once `loadFirmwareReleases()` has listed them.
    public private(set) var firmwareReleases: [FirmwareRelease] = []
    /// Where listing `firmwareReleases` is.
    public private(set) var firmwareReleasesState = FirmwareReleasesState.notLoaded
    /// Network clients paired with this Mac, most recently paired first.
    public private(set) var pairedClients: [PairedClient] = []
    public private(set) var settings = HostSettings()
    public private(set) var isRunning = false
    /// The last failure, for showing to the user; empty if none.
    public private(set) var lastError = ""

    @ObservationIgnored private let handle: CoreHandle?
    @ObservationIgnored private let pairingFile: String
    /// Each app's remembered volume, beside `pairingFile`; empty (not
    /// remembered) without one.
    @ObservationIgnored private let appVolumesFile: String
    @ObservationIgnored private var peakTimer: Timer?
    @ObservationIgnored private let releaseSource: FirmwareReleaseSource

    /// A model on the system mixer, or the synthetic mock mixer for
    /// previews, demos and tests. Paired clients are kept in `pairingFile`,
    /// and each app's volume in `app-volumes.txt` beside it; without one they
    /// last until the app quits, and app volumes aren't remembered. Decks
    /// running older firmware are offered matching packages from
    /// `firmwareDirectory` (by default `Contents/Resources/firmware/`), or
    /// `firmwarePackage` (`client.embr`) for single-board local builds.
    public init(
        mockMixer: Bool = false, pairingFile: URL? = nil,
        firmwareDirectory: URL? = Bundle.main.resourceURL?.appendingPathComponent("firmware"),
        firmwarePackage: URL? = Bundle.main.url(forResource: "client", withExtension: "embr"),
        releaseSource: FirmwareReleaseSource = FirmwareReleaseSource()
    ) {
        self.releaseSource = releaseSource
        self.pairingFile = pairingFile?.path ?? ""
        self.appVolumesFile =
            pairingFile?.deletingLastPathComponent().appendingPathComponent("app-volumes.txt").path ?? ""
        let core = vmxdeck.app_core.AppCore.create(mockMixer, vmxDeckString(appVolumesFile))
        if core.isValid() {
            handle = CoreHandle(core)
            handle?.relay.model = self
            if let handle {
                var loaded = false
                if let firmwareDirectory {
                    loaded = handle.core.setFirmwareDirectory(vmxDeckString(firmwareDirectory.path))
                }
                if !loaded, let firmwarePackage {
                    loaded = handle.core.setFirmwarePackage(vmxDeckString(firmwarePackage.path))
                }
                if loaded {
                    let version = handle.core.firmwarePackageVersion()
                    if version != 0 {
                        bundledFirmwareVersion = swiftString(
                            vmxdeck.app_core.AppCore.formatFirmwareVersion(version))
                    }
                    bundledFirmware = FirmwarePackage(handle.core.bundledFirmware())
                }
            }
        } else {
            handle = nil
            lastError = swiftString(vmxdeck.app_core.AppCore.lastCreateError())
        }
    }

    /// False if the mixer could not be created (see `lastError`).
    public var isAvailable: Bool { handle != nil }

    // MARK: Lifecycle

    /// Starts the mixer and the client sources in `settings`.
    @discardableResult
    public func start(_ settings: HostSettings) -> Bool {
        guard let handle else { return false }
        self.settings = settings
        let bOk = handle.core.start(coreSettings(settings))
        isRunning = handle.core.isRunning()
        refresh()
        return bOk
    }

    /// Stops the client sources and the mixer.
    public func stop() {
        guard let handle else { return }
        setPeaksActive(false)
        handle.core.stop()
        isRunning = false
        refresh()
    }

    /// Applies new settings, restarting only the sources that changed.
    @discardableResult
    public func apply(_ settings: HostSettings) -> Bool {
        guard let handle else { return false }
        self.settings = settings
        let bOk = handle.core.applySettings(coreSettings(settings))
        refresh()
        return bOk
    }

    private func coreSettings(_ settings: HostSettings) -> vmxdeck.app_core.AppSettings {
        var s = settings.cxx
        s.pairingFile = vmxDeckString(pairingFile)
        return s
    }

    // MARK: Pairing

    /// Makes a new pairing code, replacing any shown before; nil if none
    /// could be made.
    public func beginPairing() -> PairingOffer? {
        guard let handle else { return nil }
        let offer = handle.core.beginPairing()
        return offer.bValid ? PairingOffer(offer) : nil
    }

    /// Withdraws the pairing code.
    public func cancelPairing() {
        handle?.core.cancelPairing()
    }

    /// Pairs `client`, which asked to be approved, under the name it gave.
    public func approve(_ client: ClientInfo) {
        guard let handle else { return }
        _ = handle.core.approveClient(client.id)
        refresh()
    }

    /// Installs the bundled firmware on `client`, a deck that can take it
    /// (`ClientInfo.canUpdateFirmware`); watch `firmwareUpdate`. False if it
    /// couldn't start.
    @discardableResult
    public func updateFirmware(_ client: ClientInfo) -> Bool {
        guard let handle else { return false }
        let bStarted = handle.core.updateFirmware(client.id)
        refresh()
        return bStarted
    }

    /// Installs the bundled firmware on `client` whatever it runs: an
    /// update, a reinstall or a downgrade (`ClientInfo.canInstallFirmware`).
    /// False if it couldn't start.
    @discardableResult
    public func installBundledFirmware(on client: ClientInfo) -> Bool {
        guard let handle, client.canInstallFirmware else { return false }
        let bStarted = handle.core.updateFirmware(client.id)
        refresh()
        return bStarted
    }

    /// The bundled firmware package matching `client`'s board (or the sole
    /// bundled package when `client.boardId == 0`); nil if none matches.
    public func bundledFirmware(for client: ClientInfo) -> FirmwarePackage? {
        guard let handle else { return nil }
        return FirmwarePackage(handle.core.bundledFirmwareForBoard(client.boardId))
    }

    /// The releases with firmware for `client`'s board, other than the
    /// bundled version for that board, newest first.
    public func firmwareReleases(for client: ClientInfo) -> [FirmwareRelease] {
        guard !client.boardReleaseTag.isEmpty else { return [] }
        let bundledVersion = bundledFirmware(for: client)?.versionCode
        return firmwareReleases.filter {
            $0.boardTag == client.boardReleaseTag && $0.versionCode != bundledVersion
        }
    }

    /// Lists the deck firmware in the project's GitHub releases.
    public func loadFirmwareReleases() async {
        if case .loading = firmwareReleasesState { return }
        firmwareReleasesState = .loading
        do {
            firmwareReleases = try await releaseSource.list()
            firmwareReleasesState = .loaded
        } catch {
            firmwareReleasesState = .failed(error.localizedDescription)
        }
    }

    /// Downloads `release`, checks it (its `SHA256SUMS`, then that it is a
    /// package for the deck's board) and installs it on `client`; watch
    /// `firmwareUpdate`. Throws if the download or the check fails, or the
    /// update couldn't start.
    public func installRelease(_ release: FirmwareRelease, on client: ClientInfo) async throws {
        let file = try await releaseSource.download(release)
        guard let handle,
            let package = FirmwarePackage(vmxdeck.app_core.AppCore.inspectFirmwarePackage(vmxDeckString(file.path)))
        else { throw FirmwareInstallError.notAPackage(release.assetName) }
        guard package.fits(client) else { throw FirmwareInstallError.wrongBoard(release.assetName) }
        guard handle.core.installFirmware(client.id, vmxDeckString(file.path)) else {
            refresh()
            throw FirmwareInstallError.refused
        }
        refresh()
    }

    /// Forgets a paired client and disconnects it.
    public func revoke(_ client: PairedClient) {
        guard let handle else { return }
        _ = handle.core.revokePairedClient(vmxDeckString(client.id))
        refresh()
    }

    // MARK: Mixer commands

    public func setVolume(_ volume: Float, device: MixerDevice) throws(MixerCommandError) {
        try check(handle?.core.setDeviceVolume(vmxDeckString(device.id), volume))
    }

    public func setMuted(_ bMuted: Bool, device: MixerDevice) throws(MixerCommandError) {
        try check(handle?.core.setDeviceMute(vmxDeckString(device.id), bMuted))
    }

    public func setVolume(_ volume: Float, session: MixerSession) throws(MixerCommandError) {
        try check(
            handle?.core.setSessionVolume(vmxDeckString(session.deviceId), vmxDeckString(session.sessionId), volume))
    }

    public func setMuted(_ bMuted: Bool, session: MixerSession) throws(MixerCommandError) {
        try check(
            handle?.core.setSessionMute(vmxDeckString(session.deviceId), vmxDeckString(session.sessionId), bMuted))
    }

    /// The sessions playing on a device.
    public func sessions(on device: MixerDevice) -> [MixerSession] {
        sessions.filter { $0.deviceId == device.id }
    }

    // MARK: Peaks

    /// Samples peaks at display rate while the mixer is on screen. Off
    /// otherwise, so the app costs nothing when its panel is closed.
    public func setPeaksActive(_ bActive: Bool) {
        guard let handle else { return }
        if bActive == (peakTimer != nil) { return }
        if bActive {
            handle.core.setPeakPeriodMs(33)
            let timer = Timer(timeInterval: 1.0 / 30.0, repeats: true) { [weak self] _ in
                MainActor.assumeIsolated { self?.pollPeaks() }
            }
            RunLoop.main.add(timer, forMode: .common)
            peakTimer = timer
        } else {
            peakTimer?.invalidate()
            peakTimer = nil
            handle.core.setPeakPeriodMs(0)
            peaks = [:]
        }
    }

    /// Takes the peaks sampled since the last call. Public for tests; the
    /// peak timer calls it while peaks are active.
    public func pollPeaks() {
        guard let handle else { return }
        let batch = handle.core.takePeaks()
        if batch.size() == 0 { return }
        var next = peaks
        for i in 0..<batch.size() {
            let p = batch[i]
            let key =
                p.target == .Device
                ? peakKey(deviceId: swiftString(p.deviceId))
                : peakKey(deviceId: swiftString(p.deviceId), sessionId: swiftString(p.sessionId))
            next[key] = p.level
        }
        peaks = next
    }

    // MARK: Refresh

    /// Re-reads whatever changed. Runs after each wake; public for tests.
    public func refresh() {
        guard let handle else { return }
        // The events only say that something changed; the snapshots are
        // small, so re-read them rather than replaying each event.
        if handle.core.takeMixerEvents().size() > 0 || devices.isEmpty {
            readMixer(handle.core.mixerSnapshot())
        }
        if handle.core.takeClientEvents().size() > 0 || !isRunning {
            readClients(handle.core.clientSnapshot())
        }
        isRunning = handle.core.isRunning()
        lastError = swiftString(handle.core.lastError())
    }

    private func readMixer(_ snapshot: vmxdeck.mixer_model.Snapshot) {
        var nextDevices: [MixerDevice] = []
        for i in 0..<snapshot.devices.size() { nextDevices.append(MixerDevice(snapshot.devices[i])) }
        nextDevices.sort { ($0.isDefault ? 0 : 1, $0.name) < ($1.isDefault ? 0 : 1, $1.name) }
        var nextSessions: [MixerSession] = []
        for i in 0..<snapshot.sessions.size() { nextSessions.append(MixerSession(snapshot.sessions[i])) }
        nextSessions.sort {
            ($0.deviceId, $0.isSystemSounds ? 1 : 0, $0.name.lowercased())
                < ($1.deviceId, $1.isSystemSounds ? 1 : 0, $1.name.lowercased())
        }
        if nextDevices != devices { devices = nextDevices }
        if nextSessions != sessions { sessions = nextSessions }
    }

    private func readClients(_ snapshot: vmxdeck.host_service.ClientHostSnapshot) {
        let nextSerial = SerialSourceStatus(snapshot.serial)
        let nextTcp = TcpSourceStatus(snapshot.tcp)
        let nextWeb = WebSourceStatus(snapshot.web)
        var nextClients: [ClientInfo] = []
        for i in 0..<snapshot.clients.size() {
            var client = ClientInfo(snapshot.clients[i])
            client.canUpdateFirmware = handle?.core.canUpdateFirmware(snapshot.clients[i]) ?? false
            client.canInstallFirmware = handle?.core.canInstallFirmware(snapshot.clients[i]) ?? false
            nextClients.append(client)
        }
        let nextUpdate = FirmwareUpdateInfo(snapshot.firmwareUpdate)
        if nextUpdate != firmwareUpdate { firmwareUpdate = nextUpdate }
        if let handle {
            let paired = handle.core.pairedClients()
            var nextPaired: [PairedClient] = []
            for i in 0..<paired.size() { nextPaired.append(PairedClient(paired[i])) }
            if nextPaired != pairedClients { pairedClients = nextPaired }
        }
        if nextSerial != serial { serial = nextSerial }
        if nextTcp != tcp { tcp = nextTcp }
        if nextWeb != web { web = nextWeb }
        if nextClients != clients { clients = nextClients }
    }

    private func check(_ status: vmxdeck.mixer_model.CommandStatus?) throws(MixerCommandError) {
        guard let status else { throw .backendFailed }
        if let error = MixerCommandError(status) { throw error }
    }
}
