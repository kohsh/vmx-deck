// Swift value types for the client sources and clients, converted from
// AppCore's C++ types.

import CVmxDeckAppCore
import Foundation

/// The serial source: VMX Deck devices on USB serial ports.
public struct SerialSourceStatus: Equatable, Sendable {
    public enum State: Sendable { case off, waitingForDevice, serving }
    public var state: State = .off
    /// `serial://auto@<baud>` or `serial://<port>@<baud>`.
    public var endpoint: String = ""
}

/// A network source: TCP wire clients, or the web mixer.
public struct TcpSourceStatus: Equatable, Sendable {
    public enum State: Sendable { case off, listening, error }
    public var state: State = .off
    /// `tcp://<host>:<port>` (or `http://` for the web mixer) once listening.
    public var endpoint: String = ""
    /// Why listening failed.
    public var error: String = ""
}

/// The web mixer: the page over HTTP, browsers over WebSocket.
public typealias WebSourceStatus = TcpSourceStatus

/// One connected (or connecting) client.
public struct ClientInfo: Identifiable, Equatable, Sendable {
    public enum Kind: Sendable { case serial, tcp, web }
    public enum State: Sendable { case waitingForLink, linkUp, connected }

    public var id: UInt64
    public var kind: Kind
    public var state: State
    public var endpoint: String
    /// The USB device, for an auto-detected serial port.
    public var deviceDescription: String
    public var epoch: UInt32
    /// Why the last session or link ended.
    public var lastReason: String
    /// The paired device this client signed in as; empty if none.
    public var pairedName: String = ""
    /// The name a network client gave when it asked to be approved without
    /// a code; empty unless it is waiting for approval.
    public var pairingRequestName: String = ""

    /// Waiting for someone on this Mac to approve it.
    public var awaitsApproval: Bool { !pairingRequestName.isEmpty }
}

/// A network client paired with this Mac.
public struct PairedClient: Identifiable, Equatable, Sendable {
    public var id: String
    /// What the client called itself, e.g. "iPhone · Safari".
    public var name: String
    public var pairedAt: Date
    public var lastSeen: Date
}

/// A pairing code to show, with the link and QR code a phone can scan.
public struct PairingOffer: Equatable, Sendable {
    /// Six digits.
    public var code: String
    public var expiresAt: Date
    /// The web mixer's pairing link; empty while it is off.
    public var url: String
    /// The QR code's side in modules; 0 without a link.
    public var qrSize: Int
    /// `qrSize * qrSize` modules, row by row: true is dark.
    public var qrModules: [Bool]

    /// True if the module at `row`, `column` is dark.
    public func isDark(row: Int, column: Int) -> Bool {
        qrModules[row * qrSize + column]
    }
}

// MARK: - Conversions

extension SerialSourceStatus {
    init(_ s: vmxdeck.host_service.SerialSourceStatus) {
        state =
            switch s.state {
            case .WaitingForDevice: .waitingForDevice
            case .Serving: .serving
            default: .off
            }
        endpoint = swiftString(s.endpoint)
    }
}

extension TcpSourceStatus {
    init(_ s: vmxdeck.host_service.TcpSourceStatus) {
        state =
            switch s.state {
            case .Listening: .listening
            case .Error: .error
            default: .off
            }
        endpoint = swiftString(s.endpoint)
        error = swiftString(s.error)
    }
}

extension ClientInfo {
    init(_ c: vmxdeck.host_service.ClientStatus) {
        let kind: Kind =
            switch c.kind {
            case .Tcp: .tcp
            case .Web: .web
            default: .serial
            }
        self.init(
            id: c.id, kind: kind,
            state: c.state == .Connected ? .connected : (c.state == .LinkUp ? .linkUp : .waitingForLink),
            endpoint: swiftString(c.endpoint),
            deviceDescription: swiftString(c.deviceDescription), epoch: c.epoch,
            lastReason: swiftString(c.lastReason), pairedName: swiftString(c.pairedDeviceName),
            pairingRequestName: swiftString(c.pairingRequestName))
    }
}

extension PairedClient {
    init(_ c: vmxdeck.app_core.PairedClient) {
        self.init(
            id: swiftString(c.id), name: swiftString(c.name),
            pairedAt: Date(timeIntervalSince1970: Double(c.pairedAtUnixMs) / 1000),
            lastSeen: Date(timeIntervalSince1970: Double(c.lastSeenUnixMs) / 1000))
    }
}

extension PairingOffer {
    init(_ o: vmxdeck.app_core.PairingOffer) {
        var modules: [Bool] = []
        modules.reserveCapacity(o.qrModules.size())
        for i in 0..<o.qrModules.size() { modules.append(o.qrModules[i] != 0) }
        self.init(
            code: swiftString(o.code),
            expiresAt: Date(timeIntervalSince1970: Double(o.expiresAtUnixMs) / 1000),
            url: swiftString(o.url), qrSize: Int(o.qrSize), qrModules: modules)
    }
}
