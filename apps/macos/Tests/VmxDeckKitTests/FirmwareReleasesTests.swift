// Tests for listing deck firmware from GitHub releases, checking downloads,
// and what an install would be.

import Foundation
import Testing

@testable import VmxDeckKit

@Suite("Firmware releases")
struct FirmwareReleasesTests {
    /// A trimmed GitHub "list releases" response.
    static let releasesJSON = Data(
        #"""
        [
          {"tag_name": "v0.6.0-rc1", "draft": false, "prerelease": true, "published_at": "2027-01-02T00:00:00Z",
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/rc/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.6.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/rc/fw.embr"}]},
          {"tag_name": "v0.4.0", "draft": false, "prerelease": false, "published_at": "2026-12-12T00:00:00Z",
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/040/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.4.0-blackpill-f411.hex", "browser_download_url": "https://example.invalid/040/fw.hex"}]},
          {"tag_name": "v0.5.0", "draft": false, "prerelease": false, "published_at": "2027-01-01T00:00:00Z",
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/050/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.5.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/050/fw.embr"},
             {"name": "vmxdeck-firmware-0.5.0-blackpill-f411-full.hex", "browser_download_url": "https://example.invalid/050/full.hex"}]},
          {"tag_name": "v0.5.1", "draft": true, "prerelease": false, "published_at": null,
           "assets": [
             {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/051/SHA256SUMS"},
             {"name": "vmxdeck-firmware-0.5.1-blackpill-f411.embr", "browser_download_url": "https://example.invalid/051/fw.embr"}]},
          {"tag_name": "v0.4.5", "draft": false, "prerelease": false, "published_at": "2026-12-20T00:00:00Z",
           "assets": [
             {"name": "vmxdeck-firmware-0.4.5-blackpill-f411.embr", "browser_download_url": "https://example.invalid/045/fw.embr"}]}
        ]
        """#.utf8)

    @Test func listsPublishedPackagesWithSums() throws {
        let releases = try FirmwareRelease.parse(releasesJSON: Self.releasesJSON)
        // No pre-release, draft, release without SHA256SUMS, or release
        // without a package (v0.4.0 came before the bootloader).
        #expect(releases.map(\.version) == ["0.5.0"])
        let release = try #require(releases.first)
        #expect(release.boardTag == "blackpill-f411")
        #expect(release.tag == "v0.5.0")
        #expect(release.versionCode == 0x0005_0000)
        #expect(release.sumsURL.absoluteString == "https://example.invalid/050/SHA256SUMS")
        #expect(release.publishedAt != nil)
    }

    @Test func readsVersionsAndSums() {
        #expect(FirmwareRelease.versionCode("1.2.3") == 0x0102_0003)
        #expect(FirmwareRelease.versionCode("1.2") == nil)
        #expect(FirmwareRelease.versionCode("1.300.0") == nil)
        let sums = """
            ab12  vmxdeck-firmware-0.5.0-blackpill-f411.elf
            CD34 *vmxdeck-firmware-0.5.0-blackpill-f411.embr
            """
        #expect(FirmwareRelease.sum(for: "vmxdeck-firmware-0.5.0-blackpill-f411.embr", in: sums) == "cd34")
        #expect(FirmwareRelease.sum(for: "missing.embr", in: sums) == nil)
    }

    @Test func saysWhatAnInstallWouldBe() {
        var deck = ClientInfo(
            id: 1, kind: .serial, state: .connected, endpoint: "", deviceDescription: "", epoch: 0, lastReason: "")
        deck.firmwareVersionCode = 0x0005_0000
        deck.boardId = 0x0F41_1B01
        #expect(FirmwareInstallKind(installing: 0x0005_0001, on: deck) == .update)
        #expect(FirmwareInstallKind(installing: 0x0005_0000, on: deck) == .reinstall)
        #expect(FirmwareInstallKind(installing: 0x0004_0000, on: deck) == .downgrade)
        deck.firmwareVersionCode = 0
        #expect(FirmwareInstallKind(installing: 0x0004_0000, on: deck) == .update, "unknown: an update")

        let package = FirmwarePackage(version: "0.5.0", versionCode: 0x0005_0000, boardId: 0x0F41_1B01)
        #expect(package.fits(deck))
        deck.boardId = 0x0F40_1B01
        #expect(!package.fits(deck))
        deck.boardId = 0
        #expect(package.fits(deck), "a deck that didn't say: its bootloader still checks")
    }
}
