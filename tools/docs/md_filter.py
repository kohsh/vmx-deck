#!/usr/bin/env python3
"""Doxygen input filter for the project's Markdown pages.

The pages are written for GitHub: links and image paths are relative to the
page. Doxygen resolves links between its input pages itself, but leaves other
paths untouched, which would break them on the site. This filter, run by
Doxygen on each Markdown file (FILTER_PATTERNS in the Doxyfile), rewrites:

- image paths to bare file names, which Doxygen looks up in IMAGE_PATH and
  copies into the site;
- links to files that aren't Doxygen pages into links to them on GitHub;
- fenced ```mermaid blocks, which GitHub draws, into Doxygen's \\mermaid;
- the page's title, to give the page a stable name (see page_label()), which
  docs/navigation.dox refers to.

Fenced code blocks are left alone. Usage: md_filter.py <file.md>
"""

import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GITHUB = "https://github.com/kohsh/vmx-deck"
IMAGE_EXTENSIONS = (".png", ".gif", ".svg", ".jpg", ".jpeg")

MD_IMAGE = re.compile(r"(!\[[^\]]*\]\()([^)\s]+)(\))")
HTML_IMAGE = re.compile(r'(<img\s[^>]*?src=")([^"]+)(")')
MD_LINK = re.compile(r"((?<!!)\[[^\]]*\]\()([^)\s]+)(\))")


def is_doxygen_page(path: Path) -> bool:
    """True for the Markdown files the Doxyfile takes as pages."""
    rel = path.relative_to(REPO_ROOT).as_posix()
    if rel.startswith("docs/") and not rel.startswith(("docs/agent_archive/", "docs/future_work/")):
        return rel.endswith(".md")
    return rel.endswith("/README.md") and rel.split("/")[0] in ("src", "apps", "tests")


def is_relative(target: str) -> bool:
    return not re.match(r"^([a-z][a-z0-9+.-]*:|#|/|@)", target)


def rewrite_image(match: re.Match) -> str:
    target = match.group(2)
    if is_relative(target) and target.lower().endswith(IMAGE_EXTENSIONS):
        target = target.rsplit("/", 1)[-1]
    return match.group(1) + target + match.group(3)


def rewrite_link(page_dir: Path, match: re.Match) -> str:
    target = match.group(2)
    if not is_relative(target):
        return match.group(0)
    path_part, _, anchor = target.partition("#")
    resolved = (page_dir / path_part).resolve()
    try:
        rel = resolved.relative_to(REPO_ROOT).as_posix()
    except ValueError:
        return match.group(0)
    if resolved.suffix == ".md" and is_doxygen_page(resolved):
        # Doxygen links the page itself; GitHub's heading anchors aren't its.
        return match.group(1) + path_part + match.group(3)
    kind = "tree" if resolved.is_dir() else "blob"
    url = f"{GITHUB}/{kind}/main/{rel}" + (f"#{anchor}" if anchor else "")
    return match.group(1) + url + match.group(3)


def page_label(page: Path) -> str | None:
    """The page's name: topic_<file> for docs/topics/, target_<dir> for a
    target's README.md (target_src_server, target_apps_macos, ...)."""
    rel = page.relative_to(REPO_ROOT)
    if rel.parent.as_posix() == "docs/topics":
        return "topic_" + rel.stem
    if rel.name == "README.md":
        return "target_" + "_".join(rel.parent.parts)
    return None


def filter_text(text: str, page: Path) -> str:
    out = []
    label = page_label(page)
    in_fence = False
    in_mermaid = False
    for line in text.splitlines(keepends=True):
        stripped = line.strip()
        if not in_fence and stripped == "```mermaid":
            in_fence = in_mermaid = True
            out.append("\\mermaid\n")
            continue
        if in_mermaid and stripped == "```":
            in_fence = in_mermaid = False
            out.append("\\endmermaid\n")
            continue
        if stripped.startswith("```"):
            in_fence = not in_fence
        if label and not in_fence and line.startswith("# "):
            line = line.rstrip("\n") + " {#" + label + "}\n"
            label = None
        if not in_fence:
            line = MD_IMAGE.sub(rewrite_image, line)
            line = HTML_IMAGE.sub(rewrite_image, line)
            line = MD_LINK.sub(lambda m: rewrite_link(page.parent, m), line)
        out.append(line)
    return "".join(out)


def main() -> int:
    page = Path(sys.argv[1]).resolve()
    sys.stdout.write(filter_text(page.read_text(encoding="utf-8"), page))
    return 0


if __name__ == "__main__":
    sys.exit(main())
