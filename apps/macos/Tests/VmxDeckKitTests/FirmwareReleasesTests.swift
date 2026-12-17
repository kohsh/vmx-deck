// Tests for app-side firmware install rules (`FirmwareInstallKind`,
// `FirmwarePackage.fits`). Release list parsing and SHA256SUMS rules are
// tested in Embr (`ReleaseCatalogTest`) and `AppCoreTest`.

import Foundation
import Testing

@testable import VmxDeckKit

@Suite("Firmware releases")
struct FirmwareReleasesTests {
    @Test func bridgesReleasesFromAppCore() throws {
        let json = Data(
            #"""
            [
              {"tag_name": "v0.5.0", "draft": false, "prerelease": false, "published_at": "2027-01-01T00:00:00Z",
               "assets": [
                 {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/050/SHA256SUMS"},
                 {"name": "vmxdeck-firmware-0.5.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/050/fw.embr"}]}
            ]
            """#.utf8)
        let releases = try FirmwareRelease.parse(releasesJSON: json)
        let release = try #require(releases.first)
        #expect(releases.count == 1)
        #expect(release.version == "0.5.0")
        #expect(release.boardTag == "blackpill-f411")
        #expect(release.assetURL.absoluteString == "https://example.invalid/050/fw.embr")
        #expect(release.sumsURL.absoluteString == "https://example.invalid/050/SHA256SUMS")
        #expect(release.publishedAt != nil)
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
