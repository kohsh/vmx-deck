#!/usr/bin/env python3
"""Unit tests for the deck boards' one table (tools/board/boards.py) and the
pins read back from their board packages (tools/board/board_pins.py), run by
ctest as Tools.Boards: every board in the table has its presets, its board
package and its Renode scripts, like boards share their wiring, and the
wiring diagrams (tools/docs/generate_wiring.py) are current with the pins."""

from __future__ import annotations

import contextlib
import io
import json
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "board"))
sys.path.insert(0, str(REPO / "tools" / "docs"))
import board_pins  # noqa: E402
import boards  # noqa: E402
import generate_wiring  # noqa: E402


class BoardTableTest(unittest.TestCase):
    def test_every_board_has_its_presets(self) -> None:
        presets = {p["name"] for p in json.loads((REPO / "CMakePresets.json").read_text())["configurePresets"]}
        for b in boards.BOARDS:
            self.assertIn(b.debug_preset, presets, b.name)
            self.assertIn(b.release_preset, presets, b.name)

    def test_every_board_has_its_packages_and_scripts(self) -> None:
        for b in boards.BOARDS:
            self.assertTrue((REPO / "src/client/boards" / b.name / "board.cmake").is_file(), b.name)
            self.assertTrue((REPO / "src/bootloader/boards" / b.name / "flash_map.cmake").is_file(), b.name)
            scripts = [b.renode_board, b.renode_usb, b.renode_elf_loader, b.renode_slot_loader]
            for script in filter(None, scripts):
                self.assertTrue((REPO / script.lstrip("@")).is_file(), f"{b.name}: {script}")

    def test_names_and_tags_are_unique(self) -> None:
        self.assertEqual(len(boards.NAMES), len(set(boards.NAMES)))
        self.assertEqual(len(boards.BOARDS), len({b.release_tag for b in boards.BOARDS}))
        self.assertIn(boards.DEFAULT_BOARD, boards.NAMES)
        for b in boards.BOARDS:
            self.assertIn(b.cross_board, boards.NAMES, b.name)
            self.assertNotEqual(b.cross_board, b.name)

    def test_unknown_board_is_refused(self) -> None:
        with self.assertRaises(ValueError):
            boards.board("no_such_board")


class BoardPinsTest(unittest.TestCase):
    def test_every_board_wires_every_net(self) -> None:
        for name in boards.NAMES:
            pins = board_pins.read_pins(name)
            self.assertEqual(set(pins), set(board_pins.NET_FIELDS), name)
            # No two of the deck's signals share a pin.
            self.assertEqual(len(set(pins.values())), len(pins), name)

    def test_like_boards_share_their_wiring(self) -> None:
        f411 = board_pins.read_pins("stm32f411ce_blackpill")
        g474 = board_pins.read_pins("stm32g474ce_weact")
        # G474 moves LED to PC6 and Encoder 1 switch to PB9 (PB8 is BOOT0).
        self.assertEqual(
            {n: p for n, p in f411.items() if n not in ("led", "e1sw")},
            {n: p for n, p in g474.items() if n not in ("led", "e1sw")},
        )
        self.assertEqual(g474["e1sw"], board_pins.BoardPin("B", 9))
        self.assertEqual(board_pins.read_pins("rp2350_pico2_arm"), board_pins.read_pins("rp2350_pico2_riscv"))

    def test_known_pins(self) -> None:
        self.assertEqual(board_pins.read_pins("stm32f411ce_blackpill")["mosi"], board_pins.BoardPin("A", 7))
        self.assertEqual(board_pins.read_pins("stm32f411ce_blackpill")["led"], board_pins.BoardPin("C", 13))
        self.assertEqual(board_pins.read_pins("stm32g474ce_weact")["led"], board_pins.BoardPin("C", 6))
        self.assertEqual(board_pins.read_pins("rp2350_pico2_arm")["led"], board_pins.BoardPin(None, 25))
        self.assertEqual(board_pins.read_pins("rp2350_pico2_arm")["sck"], board_pins.BoardPin(None, 26))
        self.assertEqual(board_pins.read_pins("esp32p4_pico")["e2sw"], board_pins.BoardPin(None, 18))
        self.assertEqual(board_pins.read_pins("esp32s3_feather")["sck"], board_pins.BoardPin(None, 12))
        self.assertEqual(board_pins.read_pins("esp32s3_feather")["tx"], board_pins.BoardPin(None, 39))


class WiringDiagramTest(unittest.TestCase):
    def test_diagrams_are_current(self) -> None:
        argv = sys.argv
        sys.argv = ["generate_wiring.py", "--check"]
        try:
            with contextlib.redirect_stderr(io.StringIO()) as err:
                status = generate_wiring.main()
        finally:
            sys.argv = argv
        self.assertEqual(status, 0, err.getvalue())

    def test_a_moved_pin_is_drawn(self) -> None:
        pins = generate_wiring.source_pins("esp32p4_pico", "GPIO")
        self.assertEqual(generate_wiring.esp32p4_pico().pins["mosi"], pins["mosi"])


if __name__ == "__main__":
    unittest.main()
