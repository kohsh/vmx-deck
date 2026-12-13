#!/usr/bin/env python3
"""Keep CHANGELOG.md, written from conventional commit subjects.

  python3 tools/release/changelog.py add 0.5.0      # a 0.5.0 section from the commits since the last tag
  python3 tools/release/changelog.py extract 0.5.0  # print 0.5.0's section (the release notes use it)

`add` drafts the section for a release; edit it before committing it with the
version bump. Only user-facing commits make it in: feat (Added), fix (Fixed),
perf (Changed), and any commit marked breaking with `!`. The Release workflow
runs `extract` and refuses a version without a section.
"""

from __future__ import annotations

import argparse
import datetime
import re
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CHANGELOG = REPO_ROOT / "CHANGELOG.md"

HEADER = """# Changelog

What changed in each release of VMX Deck. Newest first; the downloads are on
[GitHub Releases](https://github.com/kohsh/vmx-deck/releases).
"""

SUBJECT = re.compile(r"^(?P<type>[a-z]+)(?:\((?P<scope>[^)]+)\))?(?P<bang>!)?: (?P<text>.+)$")
PR_SUFFIX = re.compile(r"\s*\(#\d+\)$")
# Conventional-commit type -> changelog heading, in the order they are listed.
SECTIONS = {"feat": "Added", "fix": "Fixed", "perf": "Changed"}
BREAKING = "Breaking"


def section_heading(version: str) -> re.Pattern[str]:
    return re.compile(rf"^## \[?{re.escape(version)}\]?(?:\s|$)", re.MULTILINE)


def entry(subject: str) -> tuple[str, str] | None:
    """The (heading, line) a commit subject goes under, or None to leave it out."""
    m = SUBJECT.match(subject.strip())
    if not m:
        return None
    text = PR_SUFFIX.sub("", m["text"]).strip()
    text = text[0].upper() + text[1:]
    if m["bang"]:
        heading = BREAKING
    elif m["type"] in SECTIONS:
        heading = SECTIONS[m["type"]]
    else:
        return None
    scope = f"**{m['scope']}:** " if m["scope"] else ""
    return heading, f"- {scope}{text}"


def render(version: str, date: str, subjects: list[str]) -> str:
    """One release's section from its commit subjects (oldest first or newest first: kept as given)."""
    groups: dict[str, list[str]] = {}
    for subject in subjects:
        found = entry(subject)
        if found:
            groups.setdefault(found[0], []).append(found[1])
    lines = [f"## {version} - {date}", ""]
    order = [BREAKING, *SECTIONS.values()]
    if not groups:
        lines += ["No user-facing changes.", ""]
    for heading in order:
        if heading in groups:
            lines += [f"### {heading}", "", *groups[heading], ""]
    return "\n".join(lines)


def extract(text: str, version: str) -> str | None:
    """The body of `version`'s section (without its heading), or None if there is none."""
    m = section_heading(version).search(text)
    if not m:
        return None
    start = text.index("\n", m.start()) + 1
    nxt = re.compile(r"^## ", re.MULTILINE).search(text, start)
    return text[start:nxt.start() if nxt else len(text)].strip() + "\n"


def insert(text: str, section: str) -> str:
    """`text` with `section` placed above the newest release's section."""
    if not text.strip():
        text = HEADER
    m = re.compile(r"^## ", re.MULTILINE).search(text)
    if not m:
        return text.rstrip() + "\n\n" + section.rstrip() + "\n"
    return text[: m.start()] + section.rstrip() + "\n\n" + text[m.start():]


def git(*args: str) -> str:
    return subprocess.run(["git", *args], cwd=REPO_ROOT, check=True, capture_output=True, text=True).stdout


def subjects_since_last_tag() -> list[str]:
    try:
        last = git("describe", "--tags", "--abbrev=0", "--match", "v[0-9]*").strip()
        span = f"{last}..HEAD"
    except subprocess.CalledProcessError:
        span = "HEAD"
    return [s for s in git("log", "--no-merges", "--format=%s", span).splitlines() if s]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    add = sub.add_parser("add", help="draft a release's section from the commits since the last tag")
    add.add_argument("version")
    add.add_argument("--date", default=datetime.date.today().isoformat())
    ext = sub.add_parser("extract", help="print a release's section")
    ext.add_argument("version")
    args = parser.parse_args(argv)

    text = CHANGELOG.read_text(encoding="utf-8") if CHANGELOG.is_file() else ""
    if args.command == "extract":
        body = extract(text, args.version)
        if body is None:
            print(f"CHANGELOG.md has no section for {args.version}: "
                  f"run `python3 tools/release/changelog.py add {args.version}`", file=sys.stderr)
            return 1
        sys.stdout.write(body)
        return 0

    if extract(text, args.version) is not None:
        print(f"CHANGELOG.md already has a section for {args.version}", file=sys.stderr)
        return 1
    CHANGELOG.write_text(insert(text, render(args.version, args.date, subjects_since_last_tag())), encoding="utf-8")
    print(f"Added {args.version} to CHANGELOG.md; review it before committing.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
