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
              {"tag_name": "v0.6.0", "draft": false, "prerelease": false, "published_at": "2027-02-01T00:00:00Z",
               "assets": [
                 {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/060/SHA256SUMS"},
                 {"name": "vmxdeck-firmware-0.6.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/060/f4.embr"},
                 {"name": "vmxdeck-firmware-0.6.0-weact-g474.embr", "browser_download_url": "https://example.invalid/060/g4.embr"},
                 {"name": "vmxdeck-firmware-0.6.0-pico2-rp2350-arm.embr", "browser_download_url": "https://example.invalid/060/p2arm.embr"},
                 {"name": "vmxdeck-firmware-0.6.0-pico2-rp2350-riscv.embr", "browser_download_url": "https://example.invalid/060/p2rv.embr"},
                 {"name": "vmxdeck-firmware-0.6.0-esp32p4-pico.embr", "browser_download_url": "https://example.invalid/060/p4.embr"},
                 {"name": "vmxdeck-firmware-0.6.0-esp32s3-feather.embr", "browser_download_url": "https://example.invalid/060/s3.embr"}]},
              {"tag_name": "v0.5.0", "draft": false, "prerelease": false, "published_at": "2027-01-01T00:00:00Z",
               "assets": [
                 {"name": "SHA256SUMS", "browser_download_url": "https://example.invalid/050/SHA256SUMS"},
                 {"name": "vmxdeck-firmware-0.5.0-blackpill-f411.embr", "browser_download_url": "https://example.invalid/050/fw.embr"}]}
            ]
            """#.utf8)
        let releases = try FirmwareRelease.parse(releasesJSON: json)
        #expect(releases.count == 7)
        let expectedTags: Set<String> = [
            "blackpill-f411", "weact-g474", "pico2-rp2350-arm",
            "pico2-rp2350-riscv", "esp32p4-pico", "esp32s3-feather",
        ]
        #expect(Set(releases.map(\.boardTag)) == expectedTags)
        let release = try #require(releases.last)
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

        // Cross-ISA mismatch on RP2350: ARM package must not fit RISC-V deck and vice versa.
        let armPkg = FirmwarePackage(version: "0.6.0", versionCode: 0x0006_0000, boardId: 0x2350_0A01)
        let riscvPkg = FirmwarePackage(version: "0.6.0", versionCode: 0x0006_0000, boardId: 0x2350_0501)
        var picoArm = deck
        picoArm.boardId = 0x2350_0A01
        var picoRiscv = deck
        picoRiscv.boardId = 0x2350_0501
        #expect(armPkg.fits(picoArm))
        #expect(!armPkg.fits(picoRiscv))
        #expect(riscvPkg.fits(picoRiscv))
        #expect(!riscvPkg.fits(picoArm))
    }
}
