#!/usr/bin/env python3
"""Unit tests for tools/firmware/full_image.py and install_bootloader.py (run
by ctest as Tools.FirmwareTools). Core image building and OpenOCD script
generation are tested in Embr (`BootTools.Python`); these verify VMX Deck's
board flash-map lookup and CLI wrappers."""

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


class FullImageWrapperTest(unittest.TestCase):
    def test_reads_blackpill_flash_map_and_builds_full_hex(self) -> None:
        bootloader = bytes(range(256)) * 4
        header = bytes([0xA5]) * 256
        body = bytes([0x5A, 0x01]) * 128
        memory = read_intel_hex(full_image.to_intel_hex(full_image.segments(bootloader, header + body)))
        slot = full_image.flash_map()["VMXDECK_FLASH_SLOT_ADDRESS"]
        self.assertEqual(bytes(memory[0x08000000 + i] for i in range(len(bootloader))), bootloader)
        self.assertEqual(bytes(memory[slot + i] for i in range(256)), header)
        self.assertFalse(any(slot + i in memory for i in range(0x100, 0x200)))
        self.assertEqual(bytes(memory[slot + 0x200 + i] for i in range(len(body))), body)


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


if __name__ == "__main__":
    unittest.main()
