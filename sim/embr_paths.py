"""Where the deck's Embr is, for the Python tools: Renode includes Embr's
models from it (renode_path_add()) and vmxdeck.py loads embr.workbench from it.

EMBR_SOURCE_DIR names a local checkout; otherwise it is .embr/src, the
directory the CMake builds fetch the pinned tag into (cmake/VmxDeckEmbr.cmake).
embr_source_dir() clones the pinned tag on first use and auto-syncs an existing
.embr/src checkout (git fetch + git checkout) whenever VMXDECK_EMBR_TAG changes.
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
EMBR_URL = "https://github.com/kohsh/embr.git"


def pinned_tag() -> str:
    text = (REPO / "cmake" / "VmxDeckEmbr.cmake").read_text(encoding="utf-8")
    match = re.search(r'set\(VMXDECK_EMBR_TAG "([^"]+)"', text)
    if not match:
        raise RuntimeError("VMXDECK_EMBR_TAG not found in cmake/VmxDeckEmbr.cmake")
    return match.group(1)


def embr_source_dir() -> Path:
    env = os.environ.get("EMBR_SOURCE_DIR")
    if env:
        return Path(env).resolve()
    if shutil.which("git") is None:
        how = "with your package manager, e.g. `sudo apt install git`" if sys.platform == "linux" else "from https://git-scm.com"
        sys.exit(f"Git isn't installed, and everything here needs it. Install it {how}.")
    src = REPO / ".embr" / "src"
    tag = pinned_tag()
    if not (src / "renode").is_dir():
        src.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(
            ["git", "clone", "--quiet", "--depth", "1", "--branch", tag, EMBR_URL, str(src)],
            check=True,
        )
        return src
    cur = subprocess.run(
        ["git", "-C", str(src), "describe", "--tags", "--exact-match"],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
    )
    if cur.returncode != 0 or cur.stdout.strip() != tag:
        subprocess.run(
            ["git", "-C", str(src), "fetch", "--quiet", "--depth", "1", "origin", "tag", tag],
            check=True,
        )
        subprocess.run(["git", "-C", str(src), "checkout", "--quiet", tag], check=True)
    return src


def renode_path_add() -> str:
    """The monitor command that lets `include @renode/...` find Embr's files."""
    return f"path add @{embr_source_dir().as_posix()}"


def describe(src: Path) -> str:
    """Which Embr @p src holds: its tag or commit, and whether it has changes."""
    found = subprocess.run(
        ["git", "-C", str(src), "describe", "--tags", "--always", "--dirty"],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
    )
    return found.stdout.strip() if found.returncode == 0 else "not a git checkout"


def import_embr() -> Path:
    """Puts Embr's Python (python/embr) on sys.path; Embr's source directory.

    Says once, on stderr, which Embr that is: its runners and models come from
    there, not from the build (EMBR_SOURCE_DIR or the pinned tag).
    """
    src = embr_source_dir()
    python = str(src / "python")
    if python not in sys.path:
        sys.path.insert(0, python)
        how = "EMBR_SOURCE_DIR" if os.environ.get("EMBR_SOURCE_DIR") else "the pinned tag"
        print(f"[embr] Embr {describe(src)} from {src} ({how})", file=sys.stderr, flush=True)
    return src
