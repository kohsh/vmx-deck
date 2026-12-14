"""Read a board package's display geometry from its ``<vmxdeck/board/spec.h>``.

The firmware and ``client_front_panel_sim`` take the panel size from
``src/client/boards/<board>/include/vmxdeck/board/spec.h``; Python tooling (the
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
    """Parse ``VMXDECK_BOARD_DISPLAY_{WIDTH,HEIGHT,STRIP_H}`` for ``board``."""
    header = repo / "src/client/boards" / board / "include/vmxdeck/board/spec.h"
    return _embr.read_display_spec(header, "VMXDECK_BOARD_DISPLAY_")
