// Tests for VmxDeckModel on AppCore's synthetic mock mixer.

import CryptoKit
import Foundation
import Testing

@testable import VmxDeckKit

/// Polls `done` on the main actor until it holds or 3 s pass.
@MainActor
func eventually(_ done: () -> Bool) async -> Bool {
    for _ in 0..<300 {
        if done() { return true }
        try? await Task.sleep(for: .milliseconds(10))
    }
    return done()
}

/// TCP on an ephemeral loopback port, no serial.
func tcpOnly() -> HostSettings {
    var settings = HostSettings()
    settings.serialEnabled = false
    settings.tcpEnabled = true
    settings.tcpPort = 0
    settings.webEnabled = false
    return settings
}

@MainActor
@Suite("VmxDeckModel on the mock mixer", .serialized)
struct VmxDeckModelTests {
    @Test func readsTheMixerAndControlsIt() async throws {
        let model = VmxDeckModel(mockMixer: true)
        #expect(model.isAvailable)
        #expect(model.start(tcpOnly()))
        #expect(model.isRunning)
        #expect(await eventually { !model.devices.isEmpty && !model.sessions.isEmpty })

        let device = try #require(model.devices.first)
        #expect(device.isDefault, "the default device sorts first")
        try model.setVolume(0.25, device: device)
        #expect(await eventually { model.devices.first { $0.id == device.id }.map { abs($0.volume - 0.25) < 0.01 } ?? false })

        try model.setMuted(true, device: device)
        #expect(await eventually { model.devices.first { $0.id == device.id }?.isMuted ?? false })

        let session = try #require(model.sessions.first { $0.isControllable })
        try model.setVolume(0.5, session: session)
        #expect(await eventually { model.sessions.first { $0.id == session.id }.map { abs($0.volume - 0.5) < 0.01 } ?? false })
        #expect(!model.sessions(on: device).isEmpty || session.deviceId != device.id)

        model.stop()
        #expect(!model.isRunning)
    }

    @Test func offersNoFirmwareWithoutAPackage() async throws {
        let model = VmxDeckModel(
            mockMixer: true,
            firmwareDirectory: URL(fileURLWithPath: "/nonexistent/firmware"),
            firmwarePackage: URL(fileURLWithPath: "/nonexistent/client.embr"))
        #expect(model.bundledFirmwareVersion.isEmpty)
        #expect(model.bundledFirmware == nil)
        #expect(model.firmwareUpdate.step == .idle)
        model.start(tcpOnly())
        #expect(model.clients.allSatisfy { !$0.canUpdateFirmware })
        model.stop()
    }

    @Test func loadsMultiBoardFirmwareDirectoryAndMatchesPerBoard() async throws {
        let dir = FileManager.default.temporaryDirectory
            .appendingPathComponent("vmxdeck-swift-fw-\(UUID().uuidString)", isDirectory: true)
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: dir) }

        let boards: [(id: UInt32, tag: String, version: UInt32)] = [
            (0x0F41_1B01, "blackpill-f411", 0x0006_0001),
            (0x0474_0B01, "weact-g474", 0x0006_0002),
            (0x2350_0A01, "pico2-rp2350-arm", 0x0006_0003),
            (0x2350_0501, "pico2-rp2350-riscv", 0x0006_0004),
            (0xE532_9401, "esp32p4-pico", 0x0006_0005),
            (0xE532_5301, "esp32s3-feather", 0x0006_0006),
        ]
        for b in boards {
            let pkg = makeTestEmbrPackage(boardId: b.id, version: b.version)
            try pkg.write(to: dir.appendingPathComponent("\(b.tag).embr"))
        }

        let json = Data(
            #"""
            [
              {"tag_name": "v0.6.3", "draft": false, "prerelease": false, "published_at": "2027-02-01T00:00:00Z",
               "assets": [
                 {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/063/SHA256SUMS"},
                 {"name": "vmxdeck-firmware-0.6.3-pico2-rp2350-arm.embr", "browser_download_url": "https://example.invalid/063/arm.embr"},
                 {"name": "vmxdeck-firmware-0.6.3-pico2-rp2350-riscv.embr", "browser_download_url": "https://example.invalid/063/rv.embr"}]},
              {"tag_name": "v0.6.4", "draft": false, "prerelease": false, "published_at": "2027-02-02T00:00:00Z",
               "assets": [
                 {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/064/SHA256SUMS"},
                 {"name": "vmxdeck-firmware-0.6.4-pico2-rp2350-arm.embr", "browser_download_url": "https://example.invalid/064/arm.embr"},
                 {"name": "vmxdeck-firmware-0.6.4-pico2-rp2350-riscv.embr", "browser_download_url": "https://example.invalid/064/rv.embr"}]}
            ]
            """#.utf8)
        let source = FirmwareReleaseSource(session: MockReleaseURLProtocol.session(json: json))
        let model = VmxDeckModel(
            mockMixer: true, firmwareDirectory: dir, firmwarePackage: nil, releaseSource: source)
        await model.loadFirmwareReleases()
        #expect(model.firmwareReleasesState == .loaded)

        for b in boards {
            var deck = ClientInfo(
                id: UInt64(b.id), kind: .serial, state: .connected, endpoint: "", deviceDescription: "", epoch: 0,
                lastReason: "")
            deck.boardId = b.id
            deck.boardReleaseTag = b.tag
            let bundled = try #require(model.bundledFirmware(for: deck))
            #expect(bundled.boardId == b.id)
            #expect(bundled.versionCode == b.version)
        }

        // Cross-ISA release filtering: ARM excludes 0.6.3 (keeps 0.6.4); RISC-V excludes 0.6.4 (keeps 0.6.3).
        var armDeck = ClientInfo(
            id: 1, kind: .serial, state: .connected, endpoint: "", deviceDescription: "", epoch: 0, lastReason: "")
        armDeck.boardId = 0x2350_0A01
        armDeck.boardReleaseTag = "pico2-rp2350-arm"
        var riscvDeck = armDeck
        riscvDeck.id = 2
        riscvDeck.boardId = 0x2350_0501
        riscvDeck.boardReleaseTag = "pico2-rp2350-riscv"
        #expect(model.firmwareReleases(for: armDeck).map(\.version) == ["0.6.4"])
        #expect(model.firmwareReleases(for: riscvDeck).map(\.version) == ["0.6.3"])

        // Unknown board and multi-board legacy boardId == 0 return nil.
        var unknown = armDeck
        unknown.boardId = 0x1234_5678
        #expect(model.bundledFirmware(for: unknown) == nil)
        unknown.boardId = 0
        #expect(model.bundledFirmware(for: unknown) == nil)
    }

    @Test func reportsUnknownTargets() async throws {
        let model = VmxDeckModel(mockMixer: true)
        model.start(tcpOnly())
        #expect(await eventually { !model.devices.isEmpty })
        var gone = try #require(model.devices.first)
        gone.id = "no-such-device"
        #expect(throws: MixerCommandError.unknownTarget) { try model.setVolume(0.5, device: gone) }
    }

    @Test func samplesPeaksOnlyWhileActive() async throws {
        let model = VmxDeckModel(mockMixer: true)
        model.start(tcpOnly())
        #expect(await eventually { !model.devices.isEmpty })
        #expect(model.peaks.isEmpty)
        model.setPeaksActive(true)
        #expect(await eventually { !model.peaks.isEmpty }, "the mock mixer's peaks animate")
        let device = try #require(model.devices.first)
        #expect(await eventually { model.peaks[peakKey(deviceId: device.id)] != nil })
        model.setPeaksActive(false)
        #expect(model.peaks.isEmpty)
    }

    @Test func reportsTheClientSources() async throws {
        let model = VmxDeckModel(mockMixer: true)
        model.start(tcpOnly())
        #expect(await eventually { model.tcp.state == .listening })
        #expect(model.tcp.endpoint.hasPrefix("tcp://127.0.0.1:"))
        #expect(model.serial.state == .off)

        // A raw TCP connection shows up as a client.
        let port = try #require(UInt16(model.tcp.endpoint.split(separator: ":").last ?? ""))
        let socket = try connectLoopback(port: port)
        defer { close(socket) }
        #expect(await eventually { model.clients.contains { $0.kind == .tcp } })

        // Turning network clients off stops the source and drops the client.
        var settings = model.settings
        settings.tcpEnabled = false
        #expect(model.apply(settings))
        #expect(await eventually { model.tcp.state == .off && model.clients.isEmpty })

        // A bad bind address is reported.
        settings.tcpEnabled = true
        settings.tcpBindHost = "not-an-address"
        #expect(!model.apply(settings))
        #expect(model.tcp.state == .error)
        #expect(model.lastError.contains("not-an-address"))
    }
}

@MainActor @Suite struct WebMixerTests {
    @Test func servesTheWebMixerWhenAsked() async throws {
        #expect(HostSettings().webEnabled, "on by default")
        #expect(HostSettings().webBindHost == HostSettings.allInterfaces)
        let model = VmxDeckModel(mockMixer: true)
        var settings = tcpOnly()
        settings.webEnabled = true
        settings.webBindHost = HostSettings.loopback
        settings.webPort = 0
        model.start(settings)
        #expect(await eventually { model.web.state == .listening })
        #expect(model.web.endpoint.hasPrefix("http://127.0.0.1:"))

        // A browser's WebSocket upgrade shows up as a web client.
        let port = try #require(UInt16(model.web.endpoint.split(separator: ":").last ?? ""))
        let socket = try connectLoopback(port: port)
        defer { close(socket) }
        let upgrade =
            "GET /ws HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            + "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n"
        _ = upgrade.withCString { send(socket, $0, strlen($0), 0) }
        #expect(await eventually { model.clients.contains { $0.kind == .web } })

        settings.webEnabled = false
        #expect(model.apply(settings))
        #expect(await eventually { model.web.state == .off && model.clients.isEmpty })
        model.stop()
    }

    @Test func listsTheURLsToOpen() {
        #expect(
            LocalNetwork.webMixerURLs(endpoint: "http://0.0.0.0:8080", addresses: ["192.168.1.20", "10.0.0.5"])
                == ["http://192.168.1.20:8080", "http://10.0.0.5:8080"])
        #expect(
            LocalNetwork.webMixerURLs(endpoint: "http://127.0.0.1:8181", addresses: ["192.168.1.20"])
                == ["http://127.0.0.1:8181"])
        #expect(LocalNetwork.webMixerURLs(endpoint: "", addresses: ["192.168.1.20"]).isEmpty)
        #expect(!LocalNetwork.ipv4Addresses().contains("127.0.0.1"))
    }
}

@MainActor @Suite struct PairingTests {
    @Test func offersCodesAndQRCodes() async throws {
        #expect(HostSettings().requirePairing, "on by default")
        let model = VmxDeckModel(mockMixer: true)
        var settings = tcpOnly()
        model.start(settings)
        let plain = try #require(model.beginPairing())
        #expect(plain.code.count == 6)
        #expect(plain.expiresAt > Date())
        #expect(plain.url.isEmpty && plain.qrSize == 0, "no web mixer, no link")

        settings.webEnabled = true
        settings.webBindHost = HostSettings.loopback
        settings.webPort = 0
        model.apply(settings)
        #expect(await eventually { model.web.state == .listening })
        let linked = try #require(model.beginPairing())
        #expect(linked.url.contains("/#pair=\(linked.code)&key="))
        #expect(linked.qrSize > 20 && linked.qrModules.count == linked.qrSize * linked.qrSize)
        model.cancelPairing()
        #expect(model.pairedClients.isEmpty)
        model.stop()
    }

    @Test func keepsTheRequirePairingSetting() throws {
        var settings = HostSettings()
        settings.requirePairing = false
        let decoded = try JSONDecoder().decode(HostSettings.self, from: JSONEncoder().encode(settings))
        #expect(!decoded.requirePairing)
        let old = try JSONDecoder().decode(HostSettings.self, from: Data("{}".utf8))
        #expect(old.requirePairing, "settings saved before pairing existed require it")
    }
}

/// Minimal `.embr` package generator for multi-board tests.
private func makeTestEmbrPackage(boardId: UInt32, version: UInt32) -> Data {
    let body = Data(repeating: 0x5A, count: 64)
    var header = [UInt8](repeating: 0xFF, count: 256)
    func putU16(_ off: Int, _ v: UInt16) {
        header[off] = UInt8(v & 0xFF)
        header[off + 1] = UInt8((v >> 8) & 0xFF)
    }
    func putU32(_ off: Int, _ v: UInt32) {
        header[off] = UInt8(v & 0xFF)
        header[off + 1] = UInt8((v >> 8) & 0xFF)
        header[off + 2] = UInt8((v >> 16) & 0xFF)
        header[off + 3] = UInt8((v >> 24) & 0xFF)
    }
    func crc32Mpeg2(_ bytes: [UInt8]) -> UInt32 {
        var crc: UInt32 = 0xFFFF_FFFF
        for i in stride(from: 0, to: bytes.count, by: 4) {
            let w =
                UInt32(bytes[i])
                | (UInt32(bytes[i + 1]) << 8)
                | (UInt32(bytes[i + 2]) << 16)
                | (UInt32(bytes[i + 3]) << 24)
            crc ^= w
            for _ in 0..<32 {
                crc = (crc & 0x8000_0000) != 0 ? ((crc << 1) ^ 0x04C1_1DB7) : (crc << 1)
            }
        }
        return crc
    }

    putU32(0, 0x5746_4D45)  // "EMFW"
    putU16(4, 1)            // headerVersion
    putU16(6, 256)          // headerSize
    putU32(8, boardId)
    putU32(12, 0x0801_0200)
    putU32(16, UInt32(body.count))
    putU32(20, crc32Mpeg2(Array(body)))
    let hash = Array(SHA512.hash(data: body).prefix(32))
    header.replaceSubrange(24..<56, with: hash)
    putU32(56, version)
    putU32(60, 0)           // securityCounter
    putU16(64, 0)           // minProtocolMinor
    putU16(66, 0)           // flags
    header.replaceSubrange(68..<88, with: [UInt8](repeating: 0, count: 20))
    putU16(128, 0)          // sig scheme = none
    header[130] = 0         // keyId
    header.replaceSubrange(132..<196, with: [UInt8](repeating: 0, count: 64))
    putU32(252, crc32Mpeg2(Array(header[4..<252])))
    return Data(header) + body
}

private final class MockReleaseURLProtocol: URLProtocol, @unchecked Sendable {
    nonisolated(unsafe) static var jsonData = Data()

    static func session(json: Data) -> URLSession {
        jsonData = json
        let config = URLSessionConfiguration.ephemeral
        config.protocolClasses = [MockReleaseURLProtocol.self]
        return URLSession(configuration: config)
    }

    override class func canInit(with request: URLRequest) -> Bool { true }
    override class func canonicalRequest(for request: URLRequest) -> URLRequest { request }

    override func startLoading() {
        let response = HTTPURLResponse(
            url: request.url!, statusCode: 200, httpVersion: nil, headerFields: nil)!
        client?.urlProtocol(self, didReceive: response, cacheStoragePolicy: .notAllowed)
        client?.urlProtocol(self, didLoad: Self.jsonData)
        client?.urlProtocolDidFinishLoading(self)
    }

    override func stopLoading() {}
}

/// A blocking loopback TCP connection, for the client test.
func connectLoopback(port: UInt16) throws -> Int32 {
    let fd = socket(AF_INET, SOCK_STREAM, 0)
    var addr = sockaddr_in()
    addr.sin_family = sa_family_t(AF_INET)
    addr.sin_port = port.bigEndian
    addr.sin_addr.s_addr = inet_addr("127.0.0.1")
    let rc = withUnsafePointer(to: &addr) {
        $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
            connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
        }
    }
    if rc != 0 {
        close(fd)
        throw POSIXError(.ECONNREFUSED)
    }
    return fd
}
