#!/usr/bin/env python3
"""Writes build/docs/embr.tag: Embr's Doxygen tag file, made from the deck's
Embr (sim/embr_paths.py) with Embr's own Doxyfile, no HTML.

The deck's Doxyfile reads it (TAGFILES), so references to Embr's groups,
types and functions link to Embr's site instead of failing.
"""

import shutil
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "sim"))
from embr_paths import embr_source_dir  # noqa: E402

TAG = REPO_ROOT / "build/docs/embr.tag"


def main() -> int:
    doxygen = shutil.which("doxygen")
    if doxygen is None:
        print("embr_tag: doxygen not found", file=sys.stderr)
        return 1
    embr = embr_source_dir()
    work = REPO_ROOT / "build/docs/embr"
    work.mkdir(parents=True, exist_ok=True)
    config = (embr / "Doxyfile").read_text(encoding="utf-8") + "\n".join([
        "",
        f"OUTPUT_DIRECTORY = {work.as_posix()}",
        "GENERATE_HTML = NO",
        "GENERATE_LATEX = NO",
        "HAVE_DOT = NO",
        "QUIET = YES",
        "WARN_IF_UNDOCUMENTED = NO",
        "WARN_AS_ERROR = NO",
        f"WARN_LOGFILE = {(work / 'warnings.log').as_posix()}",
        f"GENERATE_TAGFILE = {TAG.as_posix()}",
        "",
    ])
    result = subprocess.run([doxygen, "-"], input=config, text=True, cwd=embr)
    if result.returncode != 0 or not TAG.is_file():
        print("embr_tag: doxygen failed on Embr's Doxyfile", file=sys.stderr)
        return 1
    print(f"embr_tag: {TAG}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
