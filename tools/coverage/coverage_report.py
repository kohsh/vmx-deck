#!/usr/bin/env python3
"""Helpers for the weekly coverage report (.github/workflows/coverage.yml).

gcovr writes each platform's results with paths relative to the repository and
merges them into one HTML report. Four things it needs help with:

  relative   OpenCppCoverage and .NET's Microsoft.CodeCoverage (Windows) write
             Cobertura XML with absolute paths (D:\\a\\repo\\repo\\src\\x.cpp),
             and Microsoft.CodeCoverage omits <sources>. This rewrites each
             path relative to the checkout, with forward slashes, records
             <sources>, keeps only the files under --include (and not
             --exclude), and optionally appends extra Cobertura files (--add).
             With --code-lines (gcovr JSON from the other platforms), a file
             those measured keeps only the lines they count as code: MSVC also
             counts braces and declarations, which would show as missed lines.

  lcov       llvm-cov (the macOS app's Swift) writes LCOV, which gcovr writes
             but doesn't read. This turns its lines into Cobertura XML, with
             the paths made relative and filtered as above.

  placeholder
             Writes the page the docs site serves at coverage/ until the first
             report exists.

  compare    Compares this run's gcovr --json-summary with the previous main
             run's (when one is given): prints the totals' change, any files
             whose line coverage fell by more than 2 points, and the ten files
             with the most missed lines; appends the Markdown to --summary and
             emits a non-failing workflow warning when total lines drop by more
             than 1 point.

  python3 tools/coverage/coverage_report.py relative IN.xml OUT.xml --root DIR --include src/ [--add EXTRA.xml ...]
                                               [--exclude P] [--source DIR] [--code-lines JSON ...]
  python3 tools/coverage/coverage_report.py lcov IN.lcov OUT.xml --root DIR --include apps/macos/ [--exclude P]
  python3 tools/coverage/coverage_report.py placeholder DIR
  python3 tools/coverage/coverage_report.py compare CURRENT.json [PREVIOUS.json] [--summary FILE] [--github-warning]
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import html
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def relative_to(path: str, root: str) -> str | None:
    """@p path relative to @p root, with forward slashes, or None when it lies
    outside it. Paths with a drive letter compare without regard to case."""
    full = path.replace("\\", "/")
    base = root.replace("\\", "/").rstrip("/")
    windows = len(base) > 1 and base[1] == ":"
    if (full.lower() if windows else full).startswith((base.lower() if windows else base) + "/"):
        return full[len(base) + 1:]
    return None


def resolve(name: str, sources: list[str], root: str) -> str | None:
    """A Cobertura filename, relative to @p root. The name may be absolute, or
    relative to one of the report's sources (OpenCppCoverage: the drive, "D:").
    A relative name no source places is taken as relative to the root."""
    candidates = [name] + [s.rstrip("/\\") + "/" + name.lstrip("/\\") for s in sources if s.strip(".")]
    for candidate in candidates:
        rel = relative_to(candidate, root)
        if rel is not None:
            return rel
    absolute = name.startswith(("/", "\\")) or (len(name) > 1 and name[1] == ":")
    return None if absolute else name.replace("\\", "/")


def keep(rel: str, include: list[str], exclude: list[str]) -> bool:
    """Whether a repository-relative path is one the report covers: @p include
    and @p exclude are regular expressions matched from the path's start, as
    gcovr's --filter and --exclude are (``src/``, ``src/.*/tests/``)."""
    return any(re.match(p, rel) for p in include) and not any(re.match(p, rel) for p in exclude)


def code_lines(tracefiles: list[Path]) -> dict[str, set[int]]:
    """The lines gcov counts as code in each file of gcovr JSON tracefiles."""
    lines: dict[str, set[int]] = {}
    for tracefile in tracefiles:
        for entry in json.loads(tracefile.read_text(encoding="utf-8"))["files"]:
            known = lines.setdefault(entry["file"], set())
            known.update(ln["line_number"] for ln in entry["lines"] if not ln.get("gcovr/noncode"))
    return lines


def _rewrite_tree(
    top: ET.Element,
    root: str,
    include: list[str],
    exclude: list[str],
    code: dict[str, set[int]] | None = None,
) -> int:
    """Rewrites one Cobertura document's paths relative to @p root and drops
    excluded classes; returns how many classes it kept."""
    sources = [s.text or "" for s in top.iter("source")]
    kept = 0
    for packages in top.iter("packages"):
        for package in list(packages):
            classes = package.find("classes")
            for cls in list(classes if classes is not None else []):
                rel = resolve(cls.get("filename", ""), sources, root)
                if rel is None or not keep(rel, include, exclude):
                    classes.remove(cls)
                    continue
                cls.set("filename", rel)
                if code is not None and rel in code:
                    for holder in cls.iter("lines"):
                        for line in list(holder):
                            if int(line.get("number", "0")) not in code[rel]:
                                holder.remove(line)
                kept += 1
            if classes is None or len(classes) == 0:
                packages.remove(package)
    return kept


def make_relative(
    src: Path,
    dst: Path,
    root: str,
    include: list[str],
    exclude: list[str],
    source_dir: str = ".",
    code: dict[str, set[int]] | None = None,
    extra: list[Path] | None = None,
) -> int:
    """Rewrites a Cobertura file's paths relative to @p root, and its source
    directory to @p source_dir (creating <sources> when absent, as .NET's
    Microsoft.CodeCoverage omits it); returns how many files it kept. A file in
    @p code keeps only the lines listed there. Any files in @p extra are
    rewritten with their own sources and appended."""
    tree = ET.parse(src)
    top = tree.getroot()
    kept = _rewrite_tree(top, root, include, exclude, code)
    if extra:
        packages = top.find("packages")
        if packages is None:
            packages = ET.SubElement(top, "packages")
        for extra_src in extra:
            extra_top = ET.parse(extra_src).getroot()
            kept += _rewrite_tree(extra_top, root, include, exclude, code)
            for extra_packages in extra_top.iter("packages"):
                for package in list(extra_packages):
                    packages.append(package)
    holders = list(top.iter("sources"))
    if not holders:
        holders = [ET.Element("sources")]
        top.insert(0, holders[0])
    for holder in holders:
        for source in list(holder):
            holder.remove(source)
        ET.SubElement(holder, "source").text = source_dir
    tree.write(dst, encoding="utf-8", xml_declaration=True)
    return kept


def lcov_lines(text: str) -> dict[str, dict[int, int]]:
    """Each file's line counts in an LCOV tracefile. A file, or a line of it,
    listed more than once (one record per test binary) adds up."""
    files: dict[str, dict[int, int]] = {}
    lines: dict[int, int] | None = None
    for record in text.splitlines():
        tag, _, value = record.partition(":")
        if tag == "SF":
            lines = files.setdefault(value, {})
        elif tag == "DA" and lines is not None:
            number, hits = value.split(",")[:2]
            lines[int(number)] = lines.get(int(number), 0) + int(hits)
        elif tag == "end_of_record":
            lines = None
    return files


def lcov_to_cobertura(
    src: Path, dst: Path, root: str, include: list[str], exclude: list[str], source_dir: str = "."
) -> int:
    """Writes an LCOV tracefile's lines as Cobertura XML with paths relative to
    @p root; returns how many files it kept."""
    top = ET.Element("coverage")
    ET.SubElement(ET.SubElement(top, "sources"), "source").text = source_dir
    package = ET.SubElement(ET.SubElement(top, "packages"), "package", name="lcov")
    classes = ET.SubElement(package, "classes")
    kept = 0
    for name, lines in sorted(lcov_lines(src.read_text(encoding="utf-8")).items()):
        rel = resolve(name, [], root)
        if rel is None or not keep(rel, include, exclude):
            continue
        cls = ET.SubElement(classes, "class", name=Path(rel).stem, filename=rel)
        ET.SubElement(cls, "methods")
        holder = ET.SubElement(cls, "lines")
        for number, hits in sorted(lines.items()):
            ET.SubElement(holder, "line", number=str(number), hits=str(hits))
        kept += 1
    ET.ElementTree(top).write(dst, encoding="utf-8", xml_declaration=True)
    return kept


PLACEHOLDER = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>{title}</title>
<style>body{{font-family:system-ui,sans-serif;max-width:40rem;margin:4rem auto;padding:0 1rem;line-height:1.5}}</style>
</head><body><h1>{title}</h1>
<p>No report yet. The Coverage workflow measures the host tests once a week, and
on demand; its first run puts the report here.</p>
<p><a href="../index.html">Back to the documentation</a></p></body></html>
"""

METRICS = (
    ("line", "Lines"),
    ("function", "Functions"),
    ("branch", "Branches"),
)

_EPSILON = 1e-9


@dataclass(frozen=True)
class MetricChange:
    """One total metric (lines, functions or branches) and its change."""

    label: str
    current_covered: int
    current_total: int
    current_percent: float | None
    previous_percent: float | None
    delta: float | None


@dataclass(frozen=True)
class FileDrop:
    """A file whose line coverage fell past the drop threshold."""

    filename: str
    previous_percent: float
    current_percent: float
    delta: float
    missed: int
    total: int


@dataclass(frozen=True)
class MissedFile:
    """A file ranked by how many lines it misses."""

    filename: str
    missed: int
    covered: int
    total: int
    percent: float


@dataclass(frozen=True)
class Comparison:
    """Result of comparing a coverage summary with the previous main run's."""

    totals: list[MetricChange]
    dropped_files: list[FileDrop]
    most_missed: list[MissedFile]
    warning: str | None
    has_previous: bool


def _metric_percent(entry: dict[str, object], metric: str) -> float | None:
    """Percentage covered for @p metric in a gcovr summary dict, or None when total is 0."""
    total = entry.get(f"{metric}_total")
    covered = entry.get(f"{metric}_covered")
    if isinstance(total, (int, float)) and isinstance(covered, (int, float)):
        return (100.0 * covered / total) if total > 0 else None
    pct = entry.get(f"{metric}_percent")
    return float(pct) if isinstance(pct, (int, float)) else None


def _int_field(entry: dict[str, object], key: str) -> int:
    value = entry.get(key, 0)
    return int(value) if isinstance(value, (int, float)) else 0


def compare_summaries(
    current: dict[str, object],
    previous: dict[str, object] | None = None,
    *,
    file_drop_threshold: float = 2.0,
    total_drop_warning: float = 1.0,
    top_missed: int = 10,
) -> Comparison:
    """Compares @p current (a parsed gcovr --json-summary) against @p previous.

    Returns the totals' change, every file present in both runs whose line
    coverage fell by more than @p file_drop_threshold points, the @p top_missed
    files in @p current with the most missed lines, and a warning string when
    total line coverage fell by more than @p total_drop_warning points.
    """
    totals: list[MetricChange] = []
    for key, label in METRICS:
        cur_cov = _int_field(current, f"{key}_covered")
        cur_tot = _int_field(current, f"{key}_total")
        cur_pct = _metric_percent(current, key)
        if previous is not None:
            prev_pct = _metric_percent(previous, key)
            delta = (cur_pct - prev_pct) if (cur_pct is not None and prev_pct is not None) else None
        else:
            prev_pct = None
            delta = None
        totals.append(MetricChange(label, cur_cov, cur_tot, cur_pct, prev_pct, delta))

    raw_current_files = current.get("files")
    current_files = raw_current_files if isinstance(raw_current_files, list) else []

    dropped_files: list[FileDrop] = []
    if previous is not None:
        raw_prev_files = previous.get("files")
        prev_list = raw_prev_files if isinstance(raw_prev_files, list) else []
        prev_by_name = {
            str(entry["filename"]).replace("\\", "/"): entry
            for entry in prev_list
            if isinstance(entry, dict) and "filename" in entry
        }
        for entry in current_files:
            if not isinstance(entry, dict) or "filename" not in entry:
                continue
            name = str(entry["filename"]).replace("\\", "/")
            prev_entry = prev_by_name.get(name)
            if prev_entry is None:
                continue
            cur_pct = _metric_percent(entry, "line")
            prev_pct = _metric_percent(prev_entry, "line")
            if cur_pct is None or prev_pct is None:
                continue
            if prev_pct - cur_pct > file_drop_threshold + _EPSILON:
                total = _int_field(entry, "line_total")
                covered = _int_field(entry, "line_covered")
                missed = max(0, total - covered)
                dropped_files.append(FileDrop(name, prev_pct, cur_pct, cur_pct - prev_pct, missed, total))
        dropped_files.sort(key=lambda item: (item.delta, -item.missed, item.filename))

    missed_list: list[MissedFile] = []
    for entry in current_files:
        if not isinstance(entry, dict) or "filename" not in entry:
            continue
        total = _int_field(entry, "line_total")
        covered = _int_field(entry, "line_covered")
        missed = total - covered
        if missed <= 0:
            continue
        name = str(entry["filename"]).replace("\\", "/")
        pct = _metric_percent(entry, "line")
        missed_list.append(MissedFile(name, missed, covered, total, pct if pct is not None else 0.0))
    missed_list.sort(key=lambda item: (-item.missed, item.percent, item.filename))
    most_missed = missed_list[: max(0, top_missed)]

    warning: str | None = None
    line_change = totals[0]
    if (
        previous is not None
        and line_change.previous_percent is not None
        and line_change.current_percent is not None
    ):
        drop = line_change.previous_percent - line_change.current_percent
        if drop > total_drop_warning + _EPSILON:
            warning = (
                f"Total line coverage fell by {drop:.1f} points "
                f"({line_change.previous_percent:.1f}% -> {line_change.current_percent:.1f}%)"
            )

    return Comparison(
        totals=totals,
        dropped_files=dropped_files,
        most_missed=most_missed,
        warning=warning,
        has_previous=previous is not None,
    )


def _fmt_pct(value: float | None) -> str:
    return "n/a" if value is None else f"{value:.1f}%"


def _fmt_delta(value: float | None) -> str:
    if value is None:
        return "n/a"
    rounded = round(value, 1)
    if rounded == 0.0:
        return "0.0 pp"
    return f"{rounded:+.1f} pp"


def format_comparison(
    comp: Comparison,
    *,
    file_drop_threshold: float = 2.0,
    top_missed: int = 10,
) -> str:
    """Formats a @ref Comparison as Markdown for stdout and $GITHUB_STEP_SUMMARY."""
    lines: list[str] = ["### Change since last `main` run", ""]
    if comp.has_previous:
        if comp.warning is not None:
            lines.extend(["> [!WARNING]", f"> {comp.warning}.", ""])
        lines.extend(
            [
                "| Metric | Previous | Current | Change | Covered / Total |",
                "| :--- | ---: | ---: | ---: | ---: |",
            ]
        )
        for m in comp.totals:
            lines.append(
                f"| {m.label} | {_fmt_pct(m.previous_percent)} | {_fmt_pct(m.current_percent)} "
                f"| {_fmt_delta(m.delta)} | {m.current_covered} / {m.current_total} |"
            )
        threshold_str = f"{file_drop_threshold:g}"
        lines.extend(["", f"### Files whose line coverage fell by more than {threshold_str} points", ""])
        if comp.dropped_files:
            lines.extend(
                [
                    "| File | Previous | Current | Change | Missed lines |",
                    "| :--- | ---: | ---: | ---: | ---: |",
                ]
            )
            for d in comp.dropped_files:
                lines.append(
                    f"| `{d.filename}` | {_fmt_pct(d.previous_percent)} | {_fmt_pct(d.current_percent)} "
                    f"| {_fmt_delta(d.delta)} | {d.missed} |"
                )
        else:
            lines.append(f"No file fell by more than {threshold_str} points.")
    else:
        lines.append("No previous `main` run was available to compare with.")

    lines.extend(["", f"### Files with the most missed lines (top {top_missed})", ""])
    if comp.most_missed:
        lines.extend(
            [
                "| File | Missed lines | Covered / Total | Line coverage |",
                "| :--- | ---: | ---: | ---: |",
            ]
        )
        for item in comp.most_missed:
            lines.append(
                f"| `{item.filename}` | {item.missed} | {item.covered} / {item.total} | {_fmt_pct(item.percent)} |"
            )
    else:
        lines.append("No missed lines.")

    return "\n".join(lines) + "\n"


def append_summary(path: Path, text: str) -> None:
    """Appends @p text to a Markdown summary file with a separating blank line."""
    path.parent.mkdir(parents=True, exist_ok=True)
    existing = path.read_text(encoding="utf-8") if path.exists() else ""
    if not existing or existing.endswith("\n\n"):
        sep = ""
    elif existing.endswith("\n"):
        sep = "\n"
    else:
        sep = "\n\n"
    with path.open("a", encoding="utf-8") as fh:
        fh.write(sep + text)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    rel = sub.add_parser("relative", help="make a Cobertura file's paths repository-relative")
    rel.add_argument("input", type=Path)
    rel.add_argument("output", type=Path)
    rel.add_argument("--root", required=True, help="the checkout the paths are under")
    rel.add_argument("--include", action="append", required=True, help="keep paths this regular expression matches from their start")
    rel.add_argument("--exclude", action="append", default=[], help="drop paths this regular expression matches from their start")
    rel.add_argument(
        "--source", default=".", help="the source directory to record (gcovr joins it to each path: give the checkout's)"
    )
    rel.add_argument(
        "--add",
        action="append",
        default=[],
        type=Path,
        help="additional Cobertura file to rewrite and append into the output",
    )
    rel.add_argument(
        "--code-lines",
        action="append",
        default=[],
        type=Path,
        help="gcovr JSON: a file it measured keeps only the lines it counts as code",
    )
    lcov = sub.add_parser("lcov", help="turn an LCOV tracefile into Cobertura with repository-relative paths")
    lcov.add_argument("input", type=Path)
    lcov.add_argument("output", type=Path)
    lcov.add_argument("--root", required=True, help="the checkout the paths are under")
    lcov.add_argument("--include", action="append", required=True, help="as for relative")
    lcov.add_argument("--exclude", action="append", default=[], help="as for relative")
    lcov.add_argument("--source", default=".", help="as for relative")
    ph = sub.add_parser("placeholder", help="write the page shown before the first report")
    ph.add_argument("directory", type=Path)
    ph.add_argument("--title", default="Code coverage")
    cmp_p = sub.add_parser("compare", help="compare a summary.json with the previous main run's")
    cmp_p.add_argument("current", type=Path, help="this run's gcovr --json-summary file")
    cmp_p.add_argument("previous", nargs="?", type=Path, help="the previous main run's summary.json, if any")
    cmp_p.add_argument(
        "--file-drop",
        type=float,
        default=2.0,
        help="list files whose line coverage fell by more than this many points (default: 2)",
    )
    cmp_p.add_argument(
        "--warn-drop",
        type=float,
        default=1.0,
        help="warn when total line coverage fell by more than this many points (default: 1)",
    )
    cmp_p.add_argument(
        "--top",
        type=int,
        default=10,
        help="how many files with the most missed lines to list (default: 10)",
    )
    cmp_p.add_argument(
        "--summary",
        type=Path,
        help="append the Markdown report to this file (e.g. $GITHUB_STEP_SUMMARY)",
    )
    cmp_p.add_argument(
        "--github-warning",
        action="store_true",
        help="emit a GitHub Actions ::warning:: annotation when total line coverage drops past --warn-drop",
    )
    args = parser.parse_args(argv)

    if args.command in ("relative", "lcov"):
        if args.command == "lcov":
            kept = lcov_to_cobertura(args.input, args.output, args.root, args.include, args.exclude, args.source)
        else:
            code = code_lines(args.code_lines) if args.code_lines else None
            kept = make_relative(
                args.input, args.output, args.root, args.include, args.exclude, args.source, code, args.add
            )
        print(f"{args.output}: {kept} files")
        if kept == 0:
            print("error: no file is under the included paths", file=sys.stderr)
            return 1
        return 0
    if args.command == "placeholder":
        args.directory.mkdir(parents=True, exist_ok=True)
        (args.directory / "index.html").write_text(PLACEHOLDER.format(title=html.escape(args.title)), encoding="utf-8")
        return 0

    current_data = json.loads(args.current.read_text(encoding="utf-8"))
    previous_data = json.loads(args.previous.read_text(encoding="utf-8")) if args.previous is not None else None
    comp = compare_summaries(
        current_data,
        previous_data,
        file_drop_threshold=args.file_drop,
        total_drop_warning=args.warn_drop,
        top_missed=args.top,
    )
    report = format_comparison(comp, file_drop_threshold=args.file_drop, top_missed=args.top)
    sys.stdout.write(report)
    if args.summary is not None:
        append_summary(args.summary, report)
    if args.github_warning and comp.warning is not None:
        print(f"::warning::{comp.warning}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
