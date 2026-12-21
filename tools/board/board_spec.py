"""Read the deck's display geometry from ``<vmxdeck/board/spec.h>``.

The firmware and ``client_front_panel_sim`` take the panel size from
``src/board_spec/include/vmxdeck/board/spec.h`` (the panel every board
drives); Python tooling (the
Renode E2E suite, the README GIF recorder) reads the same header here, through
Embr's ``embr.board_spec``, so it never carries its own copy of the numbers.
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr import board_spec as _embr  # noqa: E402

DisplaySpec = _embr.DisplaySpec
DEFAULT_BOARD = "stm32f411ce_blackpill"


def read_display_spec(repo: Path, board: str = DEFAULT_BOARD) -> DisplaySpec:
    """Parse ``VMXDECK_BOARD_DISPLAY_{WIDTH,HEIGHT,STRIP_H}`` for ``board``
    (every board has the same panel)."""
    if not (repo / "src/client/boards" / board / "board.cmake").is_file():
        raise ValueError(f"unknown board {board!r}")
    header = repo / "src/board_spec/include/vmxdeck/board/spec.h"
    return _embr.read_display_spec(header, "VMXDECK_BOARD_DISPLAY_")
