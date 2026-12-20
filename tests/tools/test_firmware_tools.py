#!/usr/bin/env python3
"""Unit tests for tools/firmware/full_image.py and install_bootloader.py (run
by ctest as Tools.FirmwareTools). Core image building and OpenOCD script
generation are tested in Embr (`BootTools.Python`); these verify VMX Deck's
board flash-map lookup, UF2 output, and CLI wrappers."""

from __future__ import annotations

import contextlib
import io
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "firmware"))
import full_image  # noqa: E402
import install_bootloader  # noqa: E402


def read_intel_hex(text: str) -> dict[int, int]:
    """Address -> byte, checking every record's checksum."""
    memory: dict[int, int] = {}
    upper = 0
    for line in text.splitlines():
        raw = bytes.fromhex(line[1:])
        assert line[0] == ":" and sum(raw) & 0xFF == 0, line
        count, address, kind, data = raw[0], int.from_bytes(raw[1:3], "big"), raw[3], raw[4:-1]
        assert len(data) == count, line
        if kind == 0x04:
            upper = int.from_bytes(data, "big") << 16
        elif kind == 0x00:
            for i, byte in enumerate(data):
                memory[upper + address + i] = byte
        elif kind == 0x01:
            break
    return memory


def read_uf2(raw: bytes) -> tuple[dict[int, int], set[int]]:
    """Parse 512-byte UF2 blocks into (address -> byte, seen family IDs)."""
    assert len(raw) % 512 == 0 and len(raw) > 0
    total = len(raw) // 512
    memory: dict[int, int] = {}
    families: set[int] = set()
    for idx in range(total):
        block = raw[idx * 512:(idx + 1) * 512]
        m0, m1, flags, addr, psize, bno, nblocks, fam = struct.unpack("<IIIIIIII", block[:32])
        mend = struct.unpack("<I", block[508:512])[0]
        assert m0 == 0x0A324655 and m1 == 0x9E5D5157 and mend == 0x0AB16F30
        assert flags == 0x00002000
        assert psize == 256
        assert bno == idx and nblocks == total
        families.add(fam)
        payload = block[32:32 + psize]
        for i, byte in enumerate(payload):
            memory[addr + i] = byte
    return memory, families


class FullImageWrapperTest(unittest.TestCase):
    def _assert_board_full_hex(
        self,
        board: str,
        expected_slot: int,
        expected_board_id: int,
        expected_flash_base: int = 0x08000000,
    ) -> None:
        bootloader = bytes(range(256)) * 4
        header = bytes([0xA5]) * 256
        body = bytes([0x5A, 0x01]) * 128
        fmap = full_image.flash_map(board)
        self.assertEqual(fmap["VMXDECK_FLASH_SLOT_ADDRESS"], expected_slot)
        self.assertEqual(fmap["VMXDECK_FLASH_BOARD_ID"], expected_board_id)
        memory = read_intel_hex(
            full_image.to_intel_hex(full_image.segments(bootloader, header + body, board=board))
        )
        self.assertEqual(bytes(memory[expected_flash_base + i] for i in range(len(bootloader))), bootloader)
        self.assertEqual(bytes(memory[expected_slot + i] for i in range(256)), header)
        self.assertFalse(any(expected_slot + i in memory for i in range(0x100, 0x200)))
        self.assertEqual(bytes(memory[expected_slot + 0x200 + i] for i in range(len(body))), body)

    def test_reads_blackpill_flash_map_and_builds_full_hex(self) -> None:
        self._assert_board_full_hex("stm32f411ce_blackpill", 0x08010000, 0x0F411B01)

    def test_reads_weact_g474_flash_map_and_builds_full_hex(self) -> None:
        self._assert_board_full_hex("stm32g474ce_weact", 0x0800C000, 0x04740B01)

    def test_g474_bootloader_size_limit_48kb(self) -> None:
        too_big = bytes(0xC001)
        with self.assertRaises(ValueError):
            full_image.segments(too_big, bytes(512), board="stm32g474ce_weact")

    def test_reads_pico2_arm_and_riscv_flash_maps_and_builds_full_hex(self) -> None:
        self._assert_board_full_hex(
            "rp2350_pico2_arm", 0x10011000, 0x23500A01, expected_flash_base=0x10000000
        )
        self._assert_board_full_hex(
            "rp2350_pico2_riscv", 0x10011000, 0x23500501, expected_flash_base=0x10000000
        )

    def test_pico2_bootloader_size_limit_64kb(self) -> None:
        too_big = bytes(0x10001)
        with self.assertRaises(ValueError):
            full_image.segments(too_big, bytes(512), board="rp2350_pico2_arm")
        with self.assertRaises(ValueError):
            full_image.segments(too_big, bytes(512), board="rp2350_pico2_riscv")

    def test_builds_pico2_arm_and_riscv_uf2_with_distinct_family_ids(self) -> None:
        bootloader = bytes(range(256)) * 2
        header = bytes([0xA5]) * 256
        body = bytes([0x5A, 0x01]) * 128
        for board, expected_family in (
            ("rp2350_pico2_arm", 0xE48BFF59),
            ("rp2350_pico2_riscv", 0xE48BFF5A),
        ):
            with tempfile.TemporaryDirectory() as work:
                bl_path = Path(work) / "bootloader.bin"
                pkg_path = Path(work) / "client.embr"
                out_uf2 = Path(work) / f"{board}.uf2"
                bl_path.write_bytes(bootloader)
                pkg_path.write_bytes(header + body)
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    rc = full_image.main([
                        "--bootloader", str(bl_path),
                        "--package", str(pkg_path),
                        "--board", board,
                        "--uf2",
                        "--out", str(out_uf2),
                    ])
                self.assertEqual(rc, 0)
                memory, families = read_uf2(out_uf2.read_bytes())
                self.assertEqual(families, {expected_family})
                self.assertEqual(bytes(memory[0x10000000 + i] for i in range(len(bootloader))), bootloader)
                # Dedicated state sector 0x10010000..0x10010FFF stays erased (absent from UF2).
                self.assertFalse(any(0x10010000 + i in memory for i in range(0x1000)))
                self.assertEqual(bytes(memory[0x10011000 + i] for i in range(256)), header)
                self.assertEqual(bytes(memory[0x10011200 + i] for i in range(len(body))), body)


class InstallBootloaderWrapperTest(unittest.TestCase):
    def test_dry_run_delegates_to_embr_with_deck_wording(self) -> None:
        with tempfile.TemporaryDirectory() as work:
            image = Path(work) / "full.hex"
            image.write_text(":00000001FF\n", encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(
                    install_bootloader.main(["--image", str(image), "--probe", "stlink", "--dry-run"]),
                    0,
                )
            text = out.getvalue()
            self.assertIn("interface/stlink.cfg", text)
            self.assertIn("transport select hla_swd", text)
            self.assertIn("embr_check_options 0x0FF8AAE0 installed", text)
            self.assertIn("Starting the deck.", text)
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(install_bootloader.main(["--image", str(Path(work) / "x.bin")]), 2)

    def test_dry_run_g474_delegates_to_embr_with_stm32g4_script(self) -> None:
        with tempfile.TemporaryDirectory() as work:
            image = Path(work) / "full.hex"
            image.write_text(":00000001FF\n", encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(
                    install_bootloader.main([
                        "--image", str(image), "--mcu", "stm32g4", "--probe", "cmsis-dap", "--dry-run"
                    ]),
                    0,
                )
            text = out.getvalue()
            self.assertIn("target/stm32g4x.cfg", text)
            self.assertIn("stm32l4x mass_erase 0", text)
            self.assertIn("Starting the deck.", text)

    def test_dry_run_rp2350_delegates_to_embr_picotool_and_openocd(self) -> None:
        with tempfile.TemporaryDirectory() as work:
            uf2 = Path(work) / "full.uf2"
            uf2.write_bytes(b"UF2\n" + b"\x00" * 508)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(
                    install_bootloader.main([
                        "--image", str(uf2), "--mcu", "rp2350", "--picotool", "picotool", "--dry-run"
                    ]),
                    0,
                )
            self.assertIn("picotool load -u -v -x", out.getvalue())

            hex_img = Path(work) / "full.hex"
            hex_img.write_text(":00000001FF\n", encoding="utf-8")
            out_swd = io.StringIO()
            with contextlib.redirect_stdout(out_swd):
                self.assertEqual(
                    install_bootloader.main([
                        "--image", str(hex_img), "--mcu", "rp2350", "--probe", "cmsis-dap", "--dry-run"
                    ]),
                    0,
                )
            text = out_swd.getvalue()
            self.assertIn("target/rp2350.cfg", text)
            self.assertIn("Programming RP2350 QSPI flash", text)
            self.assertIn("Starting the deck.", text)


if __name__ == "__main__":
    unittest.main()
