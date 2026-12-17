// Deck firmware from the project's GitHub releases: the versions a deck can
// be moved to besides the one the app bundles. The release list rules and
// SHA256SUMS verification live in Embr's ReleaseCatalog (via AppCore); this
// file only fetches over HTTPS and caches verified downloads.

import CVmxDeckAppCore
import Foundation

/// A deck firmware package published with a GitHub release.
public struct FirmwareRelease: Identifiable, Equatable, Sendable {
    /// "0.5.0".
    public var version: String
    /// Packed (major << 24 | minor << 16 | patch), for comparing.
    public var versionCode: UInt32
    /// The board the package is for, as asset names tag it ("blackpill-f411").
    public var boardTag: String
    /// The release's tag ("v0.5.0").
    public var tag: String
    /// The package file's name.
    public var assetName: String
    /// Where to download the package.
    public var assetURL: URL
    /// Where to download the release's `SHA256SUMS`.
    public var sumsURL: URL
    /// When the release was published.
    public var publishedAt: Date?

    public var id: String { assetName }

    /// The firmware packages in a GitHub "list releases" response, parsed and
    /// ordered by `AppCore::parseGitHubFirmwareReleases()`.
    public static func parse(releasesJSON data: Data) throws -> [FirmwareRelease] {
        guard let text = String(data: data, encoding: .utf8) else {
            throw FirmwareReleaseError.invalidCatalog("Release list is not valid UTF-8.")
        }
        let result = vmxdeck.app_core.AppCore.parseGitHubFirmwareReleases(vmxDeckString(text))
        guard result.bOk else {
            throw FirmwareReleaseError.invalidCatalog(swiftString(result.error))
        }
        let dates = ISO8601DateFormatter()
        var out: [FirmwareRelease] = []
        for i in 0..<result.releases.size() {
            let item = result.releases[i]
            guard let assetURL = URL(string: swiftString(item.assetUrl)),
                let sumsURL = URL(string: swiftString(item.sumsUrl))
            else { continue }
            let publishedText = swiftString(item.publishedAt)
            out.append(
                FirmwareRelease(
                    version: swiftString(item.version), versionCode: item.versionCode,
                    boardTag: swiftString(item.boardTag), tag: swiftString(item.tag),
                    assetName: swiftString(item.assetName), assetURL: assetURL, sumsURL: sumsURL,
                    publishedAt: publishedText.isEmpty ? nil : dates.date(from: publishedText)))
        }
        return out
    }
}

/// Why a firmware release couldn't be listed or downloaded.
public enum FirmwareReleaseError: Error, Equatable, LocalizedError {
    case http(Int)
    case invalidCatalog(String)
    case notListed(String)
    case checksumMismatch(String)

    public var errorDescription: String? {
        switch self {
        case .http(let status): "GitHub answered with HTTP \(status)."
        case .invalidCatalog(let detail): "Couldn't read the release list: \(detail)"
        case .notListed(let name): "\(name) isn't listed in the release's SHA256SUMS."
        case .checksumMismatch(let name): "\(name) doesn't match the release's SHA256SUMS."
        }
    }
}

/// Lists and downloads deck firmware from the project's GitHub releases.
public struct FirmwareReleaseSource: Sendable {
    /// The releases API of the project's repository.
    public var releasesURL = URL(string: "https://api.github.com/repos/kohsh/vmx-deck/releases?per_page=50")!
    /// Where downloads are kept.
    public var cacheDirectory: URL
    public var session: URLSession

    public init(
        cacheDirectory: URL = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0]
            .appending(path: "VMX Deck/firmware", directoryHint: .isDirectory),
        session: URLSession = .shared
    ) {
        self.cacheDirectory = cacheDirectory
        self.session = session
    }

    /// Every firmware package the published releases carry, newest first.
    public func list() async throws -> [FirmwareRelease] {
        var request = URLRequest(url: releasesURL)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        request.setValue("VMX-Deck-App", forHTTPHeaderField: "User-Agent")
        return try FirmwareRelease.parse(releasesJSON: try await fetch(request))
    }

    /// Downloads `release`'s package, checks it against the release's
    /// `SHA256SUMS` via `AppCore`, and returns where it is kept.
    public func download(_ release: FirmwareRelease) async throws -> URL {
        let sums = String(decoding: try await fetch(URLRequest(url: release.sumsURL)), as: UTF8.self)
        let bytes = try await fetch(URLRequest(url: release.assetURL))
        let status = bytes.withUnsafeBytes { raw in
            let pData = raw.bindMemory(to: UInt8.self).baseAddress
            return vmxdeck.app_core.AppCore.verifyFirmwareDownload(
                vmxDeckString(release.assetName), vmxDeckString(sums), pData, raw.count)
        }
        switch status {
        case .Valid: break
        case .NotListed: throw FirmwareReleaseError.notListed(release.assetName)
        case .Mismatch: throw FirmwareReleaseError.checksumMismatch(release.assetName)
        @unknown default: throw FirmwareReleaseError.checksumMismatch(release.assetName)
        }
        try FileManager.default.createDirectory(at: cacheDirectory, withIntermediateDirectories: true)
        let file = cacheDirectory.appending(path: release.assetName)
        try bytes.write(to: file, options: .atomic)
        return file
    }

    private func fetch(_ request: URLRequest) async throws -> Data {
        let (data, response) = try await session.data(for: request)
        if let http = response as? HTTPURLResponse, !(200..<300).contains(http.statusCode) {
            throw FirmwareReleaseError.http(http.statusCode)
        }
        return data
    }
}
