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

    /// The deck's firmware version ("0.5.0"); empty until it says.
    public var firmwareVersion: String = ""
    /// The same, packed (major << 24 | minor << 16 | patch); 0 until it says.
    public var firmwareVersionCode: UInt32 = 0
    /// A deck the app's bundled firmware would update (set by the model).
    public var canUpdateFirmware: Bool = false

    // Device management: what a deck on USB says about itself.

    /// The serial port's path (`/dev/cu.usbmodem…`); empty for network clients.
    public var port: String = ""
    /// The USB product string ("VMX Deck Audio Controller").
    public var usbProduct: String = ""
    /// The USB serial number, from the chip's unique ID: it names the deck.
    public var usbSerialNumber: String = ""
    /// The board ID it reports; 0 from firmware that doesn't say.
    public var boardId: UInt32 = 0
    /// The board's name ("Black Pill STM32F411CE", or "Unknown").
    public var boardName: String = ""
    /// The tag its firmware carries in release asset names ("blackpill-f411");
    /// empty for a board the app doesn't know.
    public var boardReleaseTag: String = ""
    /// Its bootloader's version ("0.1.0"); empty without one.
    public var bootloaderVersion: String = ""
    /// It runs under its bootloader, so it can take firmware over USB.
    public var hasBootloader: Bool = false
    /// Its image is confirmed (false while on trial).
    public var isConfirmed: Bool = false
    /// A deck that can take any firmware package now: a reinstall or a
    /// downgrade too (set by the model).
    public var canInstallFirmware: Bool = false

    /// Waiting for someone on this Mac to approve it.
    public var awaitsApproval: Bool { !pairingRequestName.isEmpty }
}

/// What installing a firmware version on a deck would do.
public enum FirmwareInstallKind: Sendable, Equatable {
    /// Newer than the deck's (or the deck's is unknown).
    case update
    /// The same version.
    case reinstall
    /// Older: ask first.
    case downgrade

    /// What installing `packageVersion` on `client` would be.
    public init(installing packageVersion: UInt32, on client: ClientInfo) {
        if client.firmwareVersionCode == 0 || packageVersion > client.firmwareVersionCode {
            self = .update
        } else {
            self = packageVersion == client.firmwareVersionCode ? .reinstall : .downgrade
        }
    }
}

/// A firmware package's details (`AppCore::inspectFirmwarePackage()`).
public struct FirmwarePackage: Equatable, Sendable {
    /// "0.5.0".
    public var version: String
    /// Packed, for comparing.
    public var versionCode: UInt32
    /// The board it is built for.
    public var boardId: UInt32

    /// Whether it is for `client`'s board (or the deck didn't say: its
    /// bootloader still refuses another board's image).
    public func fits(_ client: ClientInfo) -> Bool {
        client.boardId == 0 || client.boardId == boardId
    }
}

/// Where listing the firmware releases is.
public enum FirmwareReleasesState: Equatable, Sendable {
    case notLoaded, loading, loaded
    /// Why listing failed.
    case failed(String)
}

/// Why a release couldn't be installed after downloading it.
public enum FirmwareInstallError: Error, Equatable, LocalizedError {
    case notAPackage(String)
    case wrongBoard(String)
    case refused

    public var errorDescription: String? {
        switch self {
        case .notAPackage(let name): "\(name) isn't a firmware package."
        case .wrongBoard(let name): "\(name) is for another board."
        case .refused: "The deck couldn't start the update (another one may be running)."
        }
    }
}

/// The last (or current) deck firmware update.
public struct FirmwareUpdateInfo: Equatable, Sendable {
    public enum Step: Sendable {
        case idle, starting, restarting, waitingForBootloader, checking, waitingForConsent
        case erasing, writing, verifying, waitingForDeck, succeeded, failed
    }
    public var step: Step = .idle
    /// The deck's client, when it started.
    public var clientId: UInt64 = 0
    /// The firmware being installed.
    public var version: String = ""
    /// Of the whole update, 0-100.
    public var percent: Int = 0
    /// The outcome, for people.
    public var message: String = ""

    /// An update is in progress.
    public var isRunning: Bool { step != .idle && step != .succeeded && step != .failed }

    /// What it is doing, for people.
    public var stepText: String {
        switch step {
        case .idle: ""
        case .starting, .restarting: "Restarting the deck into update mode"
        case .waitingForBootloader: "Waiting for the deck"
        case .checking: "Checking"
        case .waitingForConsent: "Press the deck's button to allow the update"
        case .erasing: "Erasing"
        case .writing: "Writing"
        case .verifying: "Verifying"
        case .waitingForDeck: "Restarting the deck"
        case .succeeded: "Updated to \(version)"
        case .failed: message.isEmpty ? "The update failed" : message
        }
    }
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
            pairingRequestName: swiftString(c.pairingRequestName),
            firmwareVersion: c.firmwareVersion == 0
                ? "" : swiftString(vmxdeck.app_core.AppCore.formatFirmwareVersion(c.firmwareVersion)))
        firmwareVersionCode = c.firmwareVersion
        port = swiftString(c.port)
        usbProduct = swiftString(c.usbProduct)
        usbSerialNumber = swiftString(c.usbSerialNumber)
        boardId = c.boardId
        boardName = swiftString(vmxdeck.app_core.AppCore.boardName(c.boardId))
        boardReleaseTag = swiftString(vmxdeck.app_core.AppCore.boardReleaseTag(c.boardId))
        bootloaderVersion =
            c.bootloaderVersion == 0
            ? "" : swiftString(vmxdeck.app_core.AppCore.formatFirmwareVersion(c.bootloaderVersion))
        hasBootloader = c.bHasBootloader
        isConfirmed = c.bConfirmed
    }
}

extension FirmwareUpdateInfo {
    init(_ u: vmxdeck.host_service.FirmwareUpdateStatus) {
        let step: Step =
            switch u.step {
            case .Starting: .starting
            case .Restarting: .restarting
            case .WaitingForBootloader: .waitingForBootloader
            case .Checking: .checking
            case .WaitingForConsent: .waitingForConsent
            case .Erasing: .erasing
            case .Writing: .writing
            case .Verifying: .verifying
            case .WaitingForDeck: .waitingForDeck
            case .Succeeded: .succeeded
            case .Failed: .failed
            default: .idle
            }
        self.init(
            step: step, clientId: u.clientId, version: swiftString(u.version), percent: Int(u.percent),
            message: swiftString(u.message))
    }
}

extension FirmwarePackage {
    /// From `AppCore`'s package details; nil if it wasn't a package.
    init?(_ p: vmxdeck.app_core.FirmwarePackageInfo) {
        guard p.bValid else { return nil }
        self.init(
            version: swiftString(vmxdeck.app_core.AppCore.formatFirmwareVersion(p.version)),
            versionCode: p.version, boardId: p.boardId)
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
