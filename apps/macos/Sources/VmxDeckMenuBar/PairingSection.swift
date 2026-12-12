// Settings: which network clients may connect. Pairing a phone or computer
// shows a code (and, with the web mixer on, a QR code to scan); paired
// clients are listed with a Revoke button.

import SwiftUI
import VmxDeckKit

struct PairingSection: View {
    @Environment(SettingsStore.self) private var store
    @Environment(VmxDeckModel.self) private var model
    @State private var bShowingPairing = false

    var body: some View {
        @Bindable var store = store
        Section {
            Toggle("Require pairing", isOn: $store.settings.requirePairing)
            if model.pairedClients.isEmpty {
                Text("No paired devices").foregroundStyle(.secondary)
            }
            ForEach(model.pairedClients) { client in
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(client.name)
                        Text("Last connected \(client.lastSeen.formatted(.relative(presentation: .named)))")
                            .font(.caption).foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button("Revoke", role: .destructive) { model.revoke(client) }
                }
            }
            Button("Add Device…") { bShowingPairing = true }
                .disabled(!store.settings.requirePairing)
        } header: {
            Text("Paired Devices")
        } footer: {
            Text(
                store.settings.requirePairing
                    ? "Phones, tablets and computers on the network connect only after pairing. Apps on this Mac never need to."
                    : "Anyone who can reach this Mac can connect and change volumes. Turn this off only on networks you trust."
            )
            .font(.caption).foregroundStyle(store.settings.requirePairing ? Color.secondary : Color.orange)
        }
        .sheet(isPresented: $bShowingPairing) {
            PairingSheet()
                .environment(model)
        }
    }
}

/// The Add Device window the menu bar panel opens.
enum AddDeviceWindow {
    static let id = "add-device"
}

/// The pairing code, its QR code, and how long it has left.
struct PairingSheet: View {
    @Environment(VmxDeckModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @State private var offer: PairingOffer?
    @State private var pairedAtStart = 0

    var body: some View {
        VStack(spacing: 16) {
            Text("Add Device").font(.title2.weight(.semibold))
            if let offer {
                if offer.qrSize > 0 {
                    QRCodeView(offer: offer).frame(width: 200, height: 200)
                    Text("Scan with the phone's camera, or open the web mixer and enter:")
                        .multilineTextAlignment(.center).foregroundStyle(.secondary)
                } else {
                    Text("On the device, enter this code when VMX Deck asks for it:")
                        .multilineTextAlignment(.center).foregroundStyle(.secondary)
                }
                Text(spaced(offer.code))
                    .font(.system(size: 40, weight: .semibold, design: .monospaced))
                    .textSelection(.enabled)
                TimelineView(.periodic(from: .now, by: 1)) { context in
                    let left = max(0, Int(offer.expiresAt.timeIntervalSince(context.date)))
                    if left > 0 {
                        Text("Expires in \(left / 60):\(String(format: "%02d", left % 60))")
                            .font(.callout.monospacedDigit()).foregroundStyle(.secondary)
                    } else {
                        Button("Make a New Code") { self.offer = model.beginPairing() }
                    }
                }
            } else {
                Text("Could not make a pairing code.").foregroundStyle(.red)
            }
            Button("Done") { dismiss() }.keyboardShortcut(.defaultAction)
        }
        .padding(24)
        .frame(width: 340)
        .onAppear {
            pairedAtStart = model.pairedClients.count
            offer = model.beginPairing()
        }
        .onDisappear { model.cancelPairing() }
        .onChange(of: model.pairedClients.count) { _, count in
            if count > pairedAtStart { dismiss() }  // Paired: done.
        }
    }

    private func spaced(_ code: String) -> String {
        code.count == 6 ? "\(code.prefix(3)) \(code.suffix(3))" : code
    }
}

/// Draws a pairing offer's QR code, with its quiet zone.
struct QRCodeView: View {
    let offer: PairingOffer

    var body: some View {
        Canvas { context, size in
            let quiet = 4
            let cells = offer.qrSize + 2 * quiet
            let cell = min(size.width, size.height) / CGFloat(cells)
            context.fill(Path(CGRect(origin: .zero, size: size)), with: .color(.white))
            var dark = Path()
            for row in 0..<offer.qrSize {
                for column in 0..<offer.qrSize where offer.isDark(row: row, column: column) {
                    dark.addRect(
                        CGRect(
                            x: CGFloat(column + quiet) * cell, y: CGFloat(row + quiet) * cell,
                            width: cell, height: cell))
                }
            }
            context.fill(dark, with: .color(.black))
        }
        .accessibilityLabel("Pairing QR code")
    }
}
