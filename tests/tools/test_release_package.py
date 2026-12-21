#!/usr/bin/env python3
"""Unit tests for tools/release/package.py's multi-board firmware handling
(run by ctest as Tools.ReleasePackage): the board table against the board
catalog and the Release workflow, each board's asset names, and the check that
every board's package is present and made for its board before the apps or
the release are packaged."""

from __future__ import annotations

import contextlib
import io
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "release"))
import package  # noqa: E402

VERSION = "9.8.7"


def fake_package(path: Path, board_id: int) -> None:
    """An .embr whose header starts like a real one: magic, version 1, size 256, board ID."""
    header = b"EMFW" + (1).to_bytes(2, "little") + (256).to_bytes(2, "little") + board_id.to_bytes(4, "little")
    path.write_bytes(header + b"\xff" * (256 - len(header)) + b"\x00" * 64)


def board_id(board: str) -> int:
    return package.full_image.flash_map(board)["VMXDECK_FLASH_BOARD_ID"]


class ReleaseBoardsTest(unittest.TestCase):
    def test_release_tags_match_the_board_catalog(self) -> None:
        catalog = (REPO / "src/host_service/BoardCatalog.cpp").read_text(encoding="utf-8")
        tags = re.findall(r'\.releaseTag\s*=\s*"([^"]+)"', catalog)
        self.assertEqual(tags, list(package.RELEASE_TAGS.values()))

    def test_every_release_board_has_presets_and_a_flash_map(self) -> None:
        for board in package.RELEASE_TAGS:
            self.assertIn(board, package.full_image.boards.BY_NAME)
            self.assertTrue(package.release_preset(board).endswith("-release"))
            self.assertGreater(board_id(board), 0)
        self.assertEqual(package.release_preset("stm32f411ce_blackpill"), "firmware-release")
        self.assertEqual(package.release_preset("esp32s3_feather"), "firmware-esp32s3-release")

    def test_the_release_workflow_builds_every_board(self) -> None:
        workflow = (REPO / ".github/workflows/release.yml").read_text(encoding="utf-8")
        self.assertIn("include: ${{ fromJSON(needs.boards.outputs.release) }}", workflow)
        boards = package.full_image.boards
        rows = [(r["board"], r["tag"], r["preset"]) for r in self._matrix(boards, "release-matrix")]
        self.assertEqual([(b, t) for b, t, _ in rows], list(package.RELEASE_TAGS.items()))
        for board, _, preset in rows:
            self.assertEqual(preset, package.release_preset(board))
        self.assertEqual(self._matrix(boards, "names"), list(package.RELEASE_TAGS))
        self.assertEqual(self._matrix(boards, "default"), [package.DEFAULT_BOARD])

    @staticmethod
    def _matrix(boards, command: str) -> list:
        """What `boards.py <command>` prints for the workflows, parsed."""
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            boards.main([command])
        return json.loads(out.getvalue())

    def test_full_image_formats_per_board(self) -> None:
        expected = {
            "stm32f411ce_blackpill": ".hex",
            "stm32g474ce_weact": ".hex",
            "rp2350_pico2_arm": ".uf2",
            "rp2350_pico2_riscv": ".uf2",
            "esp32p4_pico": ".bin",
            "esp32s3_feather": ".bin",
        }
        self.assertEqual({b: package.full_image_suffix(b) for b in package.RELEASE_TAGS}, expected)

    def test_asset_names_carry_the_release_tag(self) -> None:
        self.assertEqual(
            package.firmware_names(VERSION, "rp2350_pico2_riscv"),
            [
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv.embr",
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv-full.uf2",
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv.elf",
                "vmxdeck-firmware-9.8.7-pico2-rp2350-riscv-licenses.zip",
            ],
        )
        # The Black Pill's names are unchanged from single-board releases.
        self.assertEqual(package.firmware_names(VERSION, "stm32f411ce_blackpill")[:2],
                         ["vmxdeck-firmware-9.8.7-blackpill-f411.embr",
                          "vmxdeck-firmware-9.8.7-blackpill-f411-full.hex"])


class FirmwareCheckTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write_release(self) -> None:
        for board in package.RELEASE_TAGS:
            names = package.firmware_names(VERSION, board)
            fake_package(self.dir / names[0], board_id(board))
            for name in names[1:]:
                (self.dir / name).write_bytes(b"x")

    def test_a_complete_release_passes(self) -> None:
        self.write_release()
        package.check_firmware(VERSION, self.dir, self.dir)
        packages = package.board_packages(self.dir, VERSION)
        self.assertEqual(len(packages), len(package.RELEASE_TAGS))

    def test_a_missing_asset_is_refused(self) -> None:
        self.write_release()
        (self.dir / package.firmware_names(VERSION, "esp32p4_pico")[1]).unlink()
        with self.assertRaises(SystemExit) as raised:
            package.check_firmware(VERSION, self.dir, self.dir)
        self.assertIn("esp32p4-pico-full.bin", str(raised.exception))

    def test_a_missing_board_package_is_refused(self) -> None:
        self.write_release()
        (self.dir / package.firmware_names(VERSION, "stm32g474ce_weact")[0]).unlink()
        with self.assertRaises(SystemExit) as raised:
            package.board_packages(self.dir, VERSION)
        self.assertIn("weact-g474.embr", str(raised.exception))

    def test_a_package_for_another_board_is_refused(self) -> None:
        self.write_release()
        arm = self.dir / package.firmware_names(VERSION, "rp2350_pico2_arm")[0]
        fake_package(arm, board_id("rp2350_pico2_riscv"))
        with self.assertRaises(SystemExit) as raised:
            package.board_packages(self.dir, VERSION)
        self.assertIn("rp2350_pico2_arm", str(raised.exception))

    def test_a_file_that_is_not_a_package_is_refused(self) -> None:
        bogus = self.dir / "x.embr"
        bogus.write_bytes(b"not a package")
        with self.assertRaises(SystemExit):
            package.package_board_id(bogus)


if __name__ == "__main__":
    unittest.main()
