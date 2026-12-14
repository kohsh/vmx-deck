// The settings window, in tabs so none grows taller than a laptop screen:
// General (launch at login, VMX Deck devices), Devices (the decks on USB and
// their firmware), Network (TCP clients, the web mixer) and Paired Devices.

import ServiceManagement
import SwiftUI
import VmxDeckKit

/// The settings tabs.
enum SettingsTab: String, Hashable {
    case general, devices, network, pairing
}

struct SettingsView: View {
    @State private var tab: SettingsTab

    init(tab: SettingsTab = .general) {
        _tab = State(initialValue: tab)
    }

    var body: some View {
        TabView(selection: $tab) {
            GeneralSettings()
                .tabItem { Label("General", systemImage: "gearshape") }
                .tag(SettingsTab.general)
            DevicesSettings()
                .tabItem { Label("Devices", systemImage: "cpu") }
                .tag(SettingsTab.devices)
            NetworkSettings()
                .tabItem { Label("Network", systemImage: "network") }
                .tag(SettingsTab.network)
            Form { PairingSection() }
                .formStyle(.grouped)
                .settingsTabSize()
                .tabItem { Label("Paired Devices", systemImage: "lock.iphone") }
                .tag(SettingsTab.pairing)
        }
    }
}

extension View {
    /// Every tab is as wide as the window, and only as tall as it needs.
    func settingsTabSize() -> some View {
        frame(width: 460).fixedSize(horizontal: false, vertical: true)
    }
}

/// Launch at login, and VMX Deck devices on USB.
private struct GeneralSettings: View {
    @Environment(SettingsStore.self) private var store
    @State private var launchAtLogin = SMAppService.mainApp.status == .enabled
    @State private var launchError = ""

    var body: some View {
        @Bindable var store = store
        Form {
            Section {
                Toggle("Launch at login", isOn: $launchAtLogin)
                    .onChange(of: launchAtLogin) { _, bOn in setLaunchAtLogin(bOn) }
                if !launchError.isEmpty {
                    Text(launchError).font(.caption).foregroundStyle(.red)
                }
            }

            Section {
                Toggle("Serve VMX Deck devices over USB", isOn: $store.settings.serialEnabled)
                TextField("Serial port", text: $store.settings.serialPort, prompt: Text("Auto-detect"))
                    .disabled(!store.settings.serialEnabled)
            } header: {
                Text("VMX Deck Devices")
            } footer: {
                Text("Leave the port empty to find VMX Deck devices as they are plugged in.")
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
        .settingsTabSize()
    }

    private func setLaunchAtLogin(_ bOn: Bool) {
        do {
            if bOn {
                try SMAppService.mainApp.register()
            } else {
                try SMAppService.mainApp.unregister()
            }
            launchError = ""
        } catch {
            launchError = error.localizedDescription
            launchAtLogin = SMAppService.mainApp.status == .enabled
        }
    }
}

/// Network clients over TCP, and the web mixer.
private struct NetworkSettings: View {
    @Environment(SettingsStore.self) private var store
    @Environment(VmxDeckModel.self) private var model

    var body: some View {
        @Bindable var store = store
        Form {
            Section {
                Toggle("Allow network clients", isOn: $store.settings.tcpEnabled)
                Group {
                    Picker("Reachable from", selection: $store.settings.tcpBindHost) {
                        Text("This Mac only").tag(HostSettings.loopback)
                        Text("Local network").tag(HostSettings.allInterfaces)
                    }
                    TextField("Port", value: $store.settings.tcpPort, format: .number.grouping(.never))
                    Stepper(
                        "Up to \(store.settings.maxTcpClients) clients",
                        value: $store.settings.maxTcpClients, in: 1...32)
                }
                .disabled(!store.settings.tcpEnabled)
                if model.tcp.state == .error, !model.tcp.error.isEmpty {
                    Text(model.tcp.error).font(.caption).foregroundStyle(.red)
                }
            } header: {
                Text("Network Clients")
            } footer: {
                Text("Wire clients over TCP, such as another computer running a VMX Deck client.")
                    .font(.caption).foregroundStyle(.secondary)
            }

            Section {
                Toggle("Serve the web mixer", isOn: $store.settings.webEnabled)
                Group {
                    Picker("Reachable from", selection: $store.settings.webBindHost) {
                        Text("This Mac only").tag(HostSettings.loopback)
                        Text("Local network").tag(HostSettings.allInterfaces)
                    }
                    TextField("Port", value: $store.settings.webPort, format: .number.grouping(.never))
                }
                .disabled(!store.settings.webEnabled)
                if model.web.state == .error, !model.web.error.isEmpty {
                    Text(model.web.error).font(.caption).foregroundStyle(.red)
                }
                ForEach(webURLs, id: \.self) { url in
                    if let link = URL(string: url) {
                        Link(url, destination: link).font(.callout)
                    }
                }
            } header: {
                Text("Web Mixer")
            } footer: {
                Text("A touch mixer page for a phone or tablet on the same Wi-Fi. Pair it under Paired Devices.")
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
        .settingsTabSize()
    }

    private var webURLs: [String] {
        guard model.web.state == .listening else { return [] }
        return LocalNetwork.webMixerURLs(endpoint: model.web.endpoint, addresses: LocalNetwork.ipv4Addresses())
    }
}
