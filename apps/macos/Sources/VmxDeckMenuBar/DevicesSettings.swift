// Settings > Devices: the VMX Deck devices on USB, what each runs, and its
// firmware. A deck under its bootloader can always take the bundled
// firmware (an update, a reinstall or a downgrade) or another published
// release; a downgrade asks first.

import SwiftUI
import VmxDeckKit

struct DevicesSettings: View {
    @Environment(VmxDeckModel.self) private var model

    private var decks: [ClientInfo] { model.clients.filter { $0.kind == .serial } }

    var body: some View {
        Form {
            if model.firmwareUpdate.step != .idle {
                Section("Firmware Update") {
                    FirmwareUpdateRow(update: model.firmwareUpdate)
                }
            }
            if decks.isEmpty {
                Section {
                    Text("No VMX Deck is connected over USB.")
                        .foregroundStyle(.secondary)
                }
            }
            ForEach(decks) { deck in
                DeckSection(deck: deck)
            }
        }
        .formStyle(.grouped)
        .settingsTabSize()
        .task {
            if model.firmwareReleasesState == .notLoaded {
                await model.loadFirmwareReleases()
            }
        }
    }
}

/// One deck: its identity, what it runs, and its firmware actions.
private struct DeckSection: View {
    @Environment(VmxDeckModel.self) private var model
    let deck: ClientInfo

    /// An install waiting for a yes (a downgrade).
    @State private var pendingDowngrade: PendingInstall?
    @State private var installError = ""
    @State private var bDownloading = false

    var body: some View {
        Section(deck.usbProduct.isEmpty ? "VMX Deck" : deck.usbProduct) {
            LabeledContent("Board", value: deck.boardName)
            LabeledContent("Serial number", value: orDash(deck.usbSerialNumber))
            LabeledContent("Port", value: orDash(deck.port))
            LabeledContent("Connection", value: connectionText)
            LabeledContent("Firmware", value: firmwareText)
            LabeledContent("Bootloader", value: deck.hasBootloader ? orDash(deck.bootloaderVersion) : "None")
            if deck.hasBootloader {
                actions
            } else if deck.state == .connected {
                Text(
                    "This deck has no bootloader yet, so it can't take firmware over USB. "
                        + "Install it once with a debug probe (see Flashing in the VMX Deck docs)."
                )
                .font(.caption)
                .foregroundStyle(.secondary)
            }
            if !installError.isEmpty {
                Text(installError).font(.caption).foregroundStyle(.red)
            }
        }
        .confirmationDialog(
            pendingDowngrade.map { "Downgrade this deck to firmware \($0.version)?" } ?? "",
            isPresented: Binding(get: { pendingDowngrade != nil }, set: { if !$0 { pendingDowngrade = nil } }),
            presenting: pendingDowngrade
        ) { pending in
            Button("Downgrade to \(pending.version)", role: .destructive) { start(pending) }
        } message: { pending in
            Text(
                "It runs \(deck.firmwareVersion). The deck restarts into its bootloader, "
                    + "and you press its button to allow the update.")
        }
    }

    /// Install the bundled firmware, or pick a published release.
    private var actions: some View {
        HStack {
            if let bundled = model.bundledFirmware(for: deck) {
                Button(label(installing: bundled.versionCode, version: bundled.version, bundled: true)) {
                    request(PendingInstall(version: bundled.version, versionCode: bundled.versionCode, release: nil))
                }
                .disabled(!deck.canInstallFirmware || bDownloading || !bundled.fits(deck))
                .help(
                    bundled.fits(deck)
                        ? "The firmware this app came with." : "The bundled firmware is for another board.")
            }
            Spacer()
            releasesMenu
        }
    }

    private var releasesMenu: some View {
        Menu("Other Versions") {
            switch model.firmwareReleasesState {
            case .notLoaded, .loading:
                Text("Checking GitHub…")
            case .failed(let error):
                Text("Couldn't list the releases: \(error)")
                Button("Try Again") { Task { await model.loadFirmwareReleases() } }
            case .loaded:
                let releases = model.firmwareReleases(for: deck)
                if releases.isEmpty {
                    Text("No other versions are published for this board.")
                }
                ForEach(releases) { release in
                    Button(label(installing: release.versionCode, version: release.version, bundled: false)) {
                        request(
                            PendingInstall(version: release.version, versionCode: release.versionCode, release: release))
                    }
                }
            }
        }
        .fixedSize()
        .disabled(!deck.canInstallFirmware || bDownloading)
    }

    private func label(installing versionCode: UInt32, version: String, bundled: Bool) -> String {
        let suffix = bundled ? "" : "…"
        return switch FirmwareInstallKind(installing: versionCode, on: deck) {
        case .update: "Update to \(version)\(suffix)"
        case .reinstall: "Reinstall \(version)\(suffix)"
        case .downgrade: "Downgrade to \(version)\(suffix)"
        }
    }

    private func request(_ install: PendingInstall) {
        installError = ""
        if FirmwareInstallKind(installing: install.versionCode, on: deck) == .downgrade {
            pendingDowngrade = install
        } else {
            start(install)
        }
    }

    private func start(_ install: PendingInstall) {
        guard let release = install.release else {
            if !model.installBundledFirmware(on: deck) {
                installError = "The update couldn't start (another one may be running)."
            }
            return
        }
        bDownloading = true
        Task {
            defer { bDownloading = false }
            do {
                try await model.installRelease(release, on: deck)
            } catch {
                installError = error.localizedDescription
            }
        }
    }

    private var firmwareText: String {
        guard !deck.firmwareVersion.isEmpty else { return "—" }
        guard deck.hasBootloader else { return deck.firmwareVersion }
        return deck.isConfirmed ? deck.firmwareVersion : "\(deck.firmwareVersion) (on trial)"
    }

    private var connectionText: String {
        switch deck.state {
        case .waitingForLink: "Waiting"
        case .linkUp: "Linking"
        case .connected: "Connected"
        }
    }

    private func orDash(_ text: String) -> String { text.isEmpty ? "—" : text }
}

/// A firmware version to install: the bundled one, or a published release.
private struct PendingInstall: Identifiable {
    let version: String
    let versionCode: UInt32
    let release: FirmwareRelease?
    var id: String { version + (release == nil ? "-bundled" : "-release") }
}
