// Deck firmware from the project's GitHub releases: the versions a deck can
// be moved to besides the one the app bundles. Each release ships
// `vmxdeck-firmware-<version>-<board tag>.embr` and a `SHA256SUMS` listing it
// (tools/release/package.py); a download must match that sum before the app
// installs it, and the deck's bootloader checks the package's signature too.

import CryptoKit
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

    /// Packs "major.minor.patch"; nil if `text` isn't one.
    public static func versionCode(_ text: String) -> UInt32? {
        let parts = text.split(separator: ".").map { UInt32($0) }
        guard parts.count == 3, let major = parts[0], let minor = parts[1], let patch = parts[2],
            major <= 0xFF, minor <= 0xFF, patch <= 0xFFFF
        else { return nil }
        return major << 24 | minor << 16 | patch
    }

    /// The firmware packages in a GitHub "list releases" response: published
    /// releases (no drafts or pre-releases) with a `SHA256SUMS`, newest first.
    public static func parse(releasesJSON data: Data) throws -> [FirmwareRelease] {
        struct Asset: Decodable {
            let name: String
            let browser_download_url: URL
        }
        struct Release: Decodable {
            let tag_name: String
            let draft: Bool
            let prerelease: Bool
            let published_at: String?
            let assets: [Asset]
        }
        let releases = try JSONDecoder().decode([Release].self, from: data)
        let dates = ISO8601DateFormatter()
        let pattern = /^vmxdeck-firmware-(\d+\.\d+\.\d+)-([a-z0-9-]+)\.embr$/
        var out: [FirmwareRelease] = []
        for release in releases where !release.draft && !release.prerelease {
            guard let sums = release.assets.first(where: { $0.name == "SHA256SUMS" }) else { continue }
            for asset in release.assets {
                guard let match = asset.name.wholeMatch(of: pattern),
                    let code = versionCode(String(match.1))
                else { continue }
                out.append(
                    FirmwareRelease(
                        version: String(match.1), versionCode: code, boardTag: String(match.2),
                        tag: release.tag_name, assetName: asset.name, assetURL: asset.browser_download_url,
                        sumsURL: sums.browser_download_url,
                        publishedAt: release.published_at.flatMap { dates.date(from: $0) }))
            }
        }
        return out.sorted { $0.versionCode > $1.versionCode }
    }

    /// The SHA-256 `SHA256SUMS` lists for `name` (lowercase hex), if any.
    public static func sum(for name: String, in sums: String) -> String? {
        for line in sums.split(whereSeparator: \.isNewline) {
            let fields = line.split(separator: " ", omittingEmptySubsequences: true)
            guard fields.count == 2 else { continue }
            let file = fields[1].hasPrefix("*") ? fields[1].dropFirst() : fields[1]
            if file == name { return fields[0].lowercased() }
        }
        return nil
    }
}

/// Why a firmware release couldn't be listed or downloaded.
public enum FirmwareReleaseError: Error, Equatable, LocalizedError {
    case http(Int)
    case notListed(String)
    case checksumMismatch(String)

    public var errorDescription: String? {
        switch self {
        case .http(let status): "GitHub answered with HTTP \(status)."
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
    /// `SHA256SUMS`, and returns where it is kept.
    public func download(_ release: FirmwareRelease) async throws -> URL {
        let sums = String(decoding: try await fetch(URLRequest(url: release.sumsURL)), as: UTF8.self)
        guard let want = FirmwareRelease.sum(for: release.assetName, in: sums) else {
            throw FirmwareReleaseError.notListed(release.assetName)
        }
        let bytes = try await fetch(URLRequest(url: release.assetURL))
        let got = SHA256.hash(data: bytes).map { String(format: "%02x", $0) }.joined()
        guard got == want else { throw FirmwareReleaseError.checksumMismatch(release.assetName) }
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
