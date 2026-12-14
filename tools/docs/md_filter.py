#!/usr/bin/env python3
"""Doxygen input filter for the deck's Markdown pages: Embr's filter
(embr.docs.md_filter) with the deck's repository, its GitHub URL, the docs/
folders that aren't pages, and the folders whose READMEs are.

Usage (FILTER_PATTERNS in the Doxyfile): md_filter.py <file.md>
"""

import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "sim"))
from embr_paths import import_embr  # noqa: E402

import_embr()
from embr.docs import md_filter  # noqa: E402

md_filter.configure(
    repo_root=REPO_ROOT,
    github="https://github.com/kohsh/vmx-deck",
    docs_skipped=("docs/agent_archive/", "docs/future_work/"),
    readme_roots=("src", "apps", "tests"),
)

if __name__ == "__main__":
    raise SystemExit(md_filter.main())
