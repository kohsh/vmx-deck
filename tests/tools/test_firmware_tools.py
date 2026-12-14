#!/usr/bin/env python3
"""Unit tests for tools/firmware/full_image.py and install_bootloader.py (run
by ctest as Tools.FirmwareTools). The install itself needs a probe and a deck
(HW-02); these check what it would send."""

from __future__ import annotations

import contextlib
import io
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


class FullImageTest(unittest.TestCase):
    def test_the_slot_holds_the_header_then_erased_state_words_then_the_body(self) -> None:
        bootloader = bytes(range(256)) * 10
        header = bytes([0xA5]) * 256
        body = bytes([0x5A, 0x01]) * 300
        memory = read_intel_hex(full_image.to_intel_hex(full_image.segments(bootloader, header + body)))
        slot = full_image.flash_map()["VMXDECK_FLASH_SLOT_ADDRESS"]
        self.assertEqual(bytes(memory[0x08000000 + i] for i in range(len(bootloader))), bootloader)
        self.assertEqual(bytes(memory[slot + i] for i in range(256)), header)
        # The state words aren't written: they stay erased.
        self.assertFalse(any(slot + i in memory for i in range(0x100, 0x200)))
        self.assertEqual(bytes(memory[slot + 0x200 + i] for i in range(len(body))), body)
        self.assertEqual(len(memory), len(bootloader) + 256 + len(body))

    def test_refuses_what_does_not_fit(self) -> None:
        with self.assertRaises(ValueError):
            full_image.segments(bytes(0xC001), bytes(300))
        with self.assertRaises(ValueError):
            full_image.segments(bytes(16), bytes(256))
        with self.assertRaises(ValueError):
            full_image.segments(bytes(16), bytes(256 + 0x70000))


class InstallBootloaderTest(unittest.TestCase):
    def test_the_script_unprotects_writes_then_protects_and_checks(self) -> None:
        image = Path("/tmp/full.hex")
        script = install_bootloader.openocd_script(image, 1000)
        order = [script.index(s) for s in (
            "0x0FFFAAEC", "stm32f2x mass_erase 0", f"program {{{image.resolve().as_posix()}}} verify",
            "0x0FF8AAE0", "vmxdeck_check_options 0x0FF8AAE0 installed", "reset run")]
        self.assertEqual(order, sorted(order))
        # It refuses a read-protected chip before writing anything.
        self.assertLess(script.index("read protection"), script.index("0x08192A3B"))

    def test_the_installed_option_bytes_are_the_ones_the_bootloader_reports(self) -> None:
        optcr = install_bootloader.OPTCR_INSTALLED
        self.assertEqual((optcr >> 16) & 0xFFF, 0xFF8)  # WRP on sectors 0-2
        self.assertEqual((optcr >> 8) & 0xFF, 0xAA)     # RDP level 0
        self.assertEqual((optcr >> 2) & 0x3, 0)         # BOR level 3
        self.assertTrue(optcr & (1 << 5))               # software watchdog
        self.assertEqual(install_bootloader.OPTCR_UNPROTECTED >> 16 & 0xFFF, 0xFFF)

    def test_dry_run_prints_the_command_and_refuses_other_files(self) -> None:
        with tempfile.TemporaryDirectory() as work:
            image = Path(work) / "full.hex"
            image.write_text(":00000001FF\n")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(install_bootloader.main(
                    ["--image", str(image), "--probe", "stlink", "--dry-run"]), 0)
            self.assertIn("interface/stlink.cfg", out.getvalue())
            self.assertIn("transport select hla_swd", out.getvalue())
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(install_bootloader.main(["--image", str(Path(work) / "x.bin")]), 2)


if __name__ == "__main__":
    unittest.main()
