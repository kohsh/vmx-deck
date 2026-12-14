#!/usr/bin/env python3
"""The deck's C11 & C++20 formatter: Embr's (embr.format_code) over src/ and
tests/, with the deck's .clang-format and .clang-format-ignore.

  python3 tools/format/format_code.py [--check] [files...]
"""

import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr import format_code  # noqa: E402

format_code.configure(repo_root=REPO_ROOT, roots=("src", "tests"), project="VMX Deck")

if __name__ == "__main__":
    raise SystemExit(format_code.main())
