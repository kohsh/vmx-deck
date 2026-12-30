#!/usr/bin/env python3
"""Unit tests for tools/firmware/check_bootloader_version.py (run by ctest as
Tools.BootloaderVersion): reading the bootloader's share of each kind of full
image, and the verdict on a changed bootloader."""

from __future__ import annotations

import hashlib
import struct
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "firmware"))
import check_bootloader_version as check  # noqa: E402
import full_image  # noqa: E402

SIZE = 0x1000


def bootloader(version: int, body: bytes = b"code") -> bytes:
    """A bootloader of SIZE bytes: a vector table, then the info block at 0x200."""
    image = bytearray(b"\xff" * SIZE)
    image[0:8] = struct.pack("<II", 0x2001FFC0, 0x08000221)
    image[0x200:0x208] = struct.pack("<II", check.INFO_MAGIC, version)
    image[0x300:0x300 + len(body)] = body
    return bytes(image)


V010, V011, V020 = 0x00010000, 0x00010001, 0x00020000


class ReadsFullImages(unittest.TestCase):
    def test_intel_hex(self) -> None:
        bl = bootloader(V010)
        text = full_image.to_intel_hex([(0x08000000, bl.rstrip(b"\xff")), (0x08010000, b"app")])
        region = check.bootloader_region(text.encode("ascii"), ".hex", 0x08000000, SIZE)
        self.assertEqual(region, bl)
        self.assertEqual(check.version_text(check.info_version(region)), "0.1.0")

    def test_uf2(self) -> None:
        bl = bootloader(V011)
        uf2 = full_image.to_uf2([(0x10000000, bl), (0x10010000, b"app".ljust(256, b"\0"))], 0xE48BFF59)
        self.assertEqual(check.bootloader_region(uf2, ".uf2", 0x10000000, SIZE), bl)

    def test_raw_bin_is_cut_and_padded(self) -> None:
        bl = bootloader(V010)
        self.assertEqual(check.bootloader_region(bl + b"slot", ".bin", 0, SIZE), bl)
        self.assertEqual(check.bootloader_region(bl[:0x400], ".bin", 0, SIZE), bl[:0x400] + b"\xff" * (SIZE - 0x400))

    def test_no_info_block(self) -> None:
        with self.assertRaises(ValueError):
            check.info_version(b"\xff" * SIZE)

    def test_too_big(self) -> None:
        with self.assertRaises(ValueError):
            check.padded(b"\0" * (SIZE + 1), SIZE)


class Verdict(unittest.TestCase):
    BOARD = "stm32f411ce_blackpill"

    def verdict(self, built: bytes, released: bytes, allowed: set[tuple[str, str]] | None = None) -> bool:
        return check.verdict(self.BOARD, built, released, "v9.9.9", allowed or set())[0]

    def test_same_bytes_pass(self) -> None:
        self.assertTrue(self.verdict(bootloader(V010), bootloader(V010)))

    def test_changed_with_a_bump_passes(self) -> None:
        self.assertTrue(self.verdict(bootloader(V011, b"fixed"), bootloader(V010)))
        self.assertTrue(self.verdict(bootloader(V020, b"added"), bootloader(V011)))

    def test_changed_without_a_bump_fails_and_says_what_to_do(self) -> None:
        built = bootloader(V010, b"fixed")
        ok, why = check.verdict(self.BOARD, built, bootloader(V010), "v9.9.9", set())
        self.assertFalse(ok)
        self.assertIn("VMXDECK_BL_VERSION_", why)
        self.assertIn(f"{self.BOARD} {hashlib.sha256(built).hexdigest()}", why)

    def test_listed_as_the_same_behaviour_passes(self) -> None:
        built = bootloader(V010, b"moved")
        listed = {(self.BOARD, hashlib.sha256(built).hexdigest())}
        self.assertTrue(self.verdict(built, bootloader(V010), listed))
        self.assertFalse(self.verdict(built, bootloader(V010), {("another_board", hashlib.sha256(built).hexdigest())}))

    def test_a_lower_version_fails(self) -> None:
        self.assertFalse(self.verdict(bootloader(V010), bootloader(V011)))

    def test_same_behaviour_file(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "same_behaviour.txt"
            path.write_text("# a comment\n\nboard_a ABCDEF only the toolchain moved code\nboard_b # no digest\n",
                            encoding="utf-8")
            self.assertEqual(check.same_behaviour_entries(path), {("board_a", "abcdef")})
            self.assertEqual(check.same_behaviour_entries(Path(tmp) / "missing.txt"), set())

    def test_the_repository_file_parses(self) -> None:
        check.same_behaviour_entries()


if __name__ == "__main__":
    unittest.main()
