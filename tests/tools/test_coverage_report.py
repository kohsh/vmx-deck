#!/usr/bin/env python3
"""Unit tests for the coverage report's helpers (tools/coverage/coverage_report.py),
run by ctest as Tools.CoverageReport: Windows (OpenCppCoverage) and gcovr paths
become repository-relative, files outside the included folders are dropped,
the placeholder page is written, and summary.json comparisons report totals'
changes, file drops, the missed-lines watch list, and non-failing warnings."""

from __future__ import annotations

import contextlib
import io
import json
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "coverage"))
import coverage_report  # noqa: E402


def cobertura(sources: list[str], filenames: list[str]) -> str:
    """A minimal Cobertura report with one covered line per file."""
    classes = "".join(
        f'<class name="c{i}" filename="{f}"><lines><line number="1" hits="1"/></lines></class>'
        for i, f in enumerate(filenames)
    )
    src = "".join(f"<source>{s}</source>" for s in sources)
    return (
        f'<?xml version="1.0"?><coverage><sources>{src}</sources>'
        f'<packages><package name="p"><classes>{classes}</classes></package></packages></coverage>'
    )


class RelativeToTest(unittest.TestCase):
    def test_windows_paths_ignore_case_and_slashes(self) -> None:
        self.assertEqual(
            coverage_report.relative_to(r"d:\A\Repo\src\x.cpp", "D:/a/repo"),
            "src/x.cpp",
        )

    def test_posix_paths_are_case_sensitive(self) -> None:
        self.assertEqual(coverage_report.relative_to("/w/repo/src/x.cpp", "/w/repo/"), "src/x.cpp")
        self.assertIsNone(coverage_report.relative_to("/w/Repo/src/x.cpp", "/w/repo"))

    def test_a_sibling_folder_is_outside(self) -> None:
        self.assertIsNone(coverage_report.relative_to("/w/repo2/src/x.cpp", "/w/repo"))


class MakeRelativeTest(unittest.TestCase):
    def rewrite(self, xml: str, root: str, **kwargs: object) -> tuple[int, list[str], list[str]]:
        with tempfile.TemporaryDirectory() as tmp:
            src, dst = Path(tmp) / "in.xml", Path(tmp) / "out.xml"
            src.write_text(xml, encoding="utf-8")
            kept = coverage_report.make_relative(
                src, dst, root, kwargs.get("include", ["src/"]), kwargs.get("exclude", []), kwargs.get("source", ".")
            )
            top = ET.parse(dst).getroot()
            return kept, [c.get("filename") for c in top.iter("class")], [s.text for s in top.iter("source")]

    def test_open_cpp_coverage_drive_and_path(self) -> None:
        xml = cobertura(
            ["D:"],
            [r"\a\repo\repo\src\server\Options.cpp", r"\a\repo\repo\build\_deps\gtest.cc", r"\Program Files\MSVC\vector"],
        )
        kept, files, sources = self.rewrite(xml, r"D:\a\repo\repo", source="/home/runner/work/repo/repo")
        self.assertEqual(kept, 1)
        self.assertEqual(files, ["src/server/Options.cpp"])
        self.assertEqual(sources, ["/home/runner/work/repo/repo"])

    def test_gcovr_relative_names(self) -> None:
        kept, files, _ = self.rewrite(cobertura(["/w/repo"], ["src/a.c", "tests/t.c"]), "/elsewhere")
        self.assertEqual((kept, files), (1, ["src/a.c"]))

    def test_excludes(self) -> None:
        xml = cobertura(["."], ["src/a.c", "src/web_client/b.c"])
        kept, files, _ = self.rewrite(xml, "/w", exclude=["src/web_client/"])
        self.assertEqual((kept, files), (1, ["src/a.c"]))


    def test_patterns_are_regular_expressions_from_the_start(self) -> None:
        xml = cobertura(["."], ["src/a.c", "src/drv/tests/t.c", "lib/src/b.c"])
        kept, files, _ = self.rewrite(xml, "/w", exclude=["src/.*/tests/"])
        self.assertEqual((kept, files), (1, ["src/a.c"]))

    def test_code_lines_drop_what_gcov_does_not_count(self) -> None:
        xml = (
            '<?xml version="1.0"?><coverage><sources><source>.</source></sources><packages><package name="p"><classes>'
            '<class name="a" filename="src/a.h"><lines><line number="3" hits="0"/><line number="4" hits="2"/>'
            '<line number="9" hits="0"/></lines></class>'
            '<class name="b" filename="src/b_windows.cpp"><lines><line number="1" hits="0"/></lines></class>'
            "</classes></package></packages></coverage>"
        )
        code = {"src/a.h": {4, 9}}
        with tempfile.TemporaryDirectory() as tmp:
            src, dst = Path(tmp) / "in.xml", Path(tmp) / "out.xml"
            src.write_text(xml, encoding="utf-8")
            coverage_report.make_relative(src, dst, "/w", ["src/"], [], ".", code)
            lines = {
                c.get("filename"): [int(ln.get("number")) for ln in c.iter("line")]
                for c in ET.parse(dst).getroot().iter("class")
            }
        self.assertEqual(lines, {"src/a.h": [4, 9], "src/b_windows.cpp": [1]})

    def test_code_lines_read_gcovr_json(self) -> None:
        trace = {"files": [{"file": "src/a.c", "lines": [
            {"line_number": 2, "count": 1}, {"line_number": 5, "count": 0, "gcovr/noncode": True}]}]}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "t.json"
            path.write_text(json.dumps(trace), encoding="utf-8")
            self.assertEqual(coverage_report.code_lines([path, path]), {"src/a.c": {2}})

class CommandLineTest(unittest.TestCase):
    def test_nothing_kept_is_an_error(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "in.xml"
            src.write_text(cobertura(["."], ["tests/t.c"]), encoding="utf-8")
            args = ["relative", str(src), str(Path(tmp) / "out.xml"), "--root", tmp, "--include", "src/"]
            self.assertEqual(coverage_report.main(args), 1)

    def test_placeholder(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(coverage_report.main(["placeholder", tmp, "--title", "A & B"]), 0)
            page = (Path(tmp) / "index.html").read_text(encoding="utf-8")
            self.assertIn("A &amp; B", page)
            self.assertIn("No report yet", page)


def make_summary(
    *,
    line: tuple[int, int] = (80, 100),
    function: tuple[int, int] = (9, 10),
    branch: tuple[int, int] = (30, 50),
    files: list[tuple[str, int, int]] | None = None,
) -> dict[str, object]:
    """Builds a gcovr --json-summary dict from (covered, total) pairs."""

    def pct(cov: int, tot: int) -> float | None:
        return round(100.0 * cov / tot, 1) if tot > 0 else None

    file_entries = []
    for name, cov, tot in files or []:
        file_entries.append(
            {
                "filename": name,
                "line_covered": cov,
                "line_total": tot,
                "line_percent": pct(cov, tot),
            }
        )
    return {
        "gcovr/summary_format_version": "0.6",
        "root": ".",
        "line_covered": line[0],
        "line_total": line[1],
        "line_percent": pct(*line),
        "function_covered": function[0],
        "function_total": function[1],
        "function_percent": pct(*function),
        "branch_covered": branch[0],
        "branch_total": branch[1],
        "branch_percent": pct(*branch),
        "files": file_entries,
    }


class CompareSummariesTest(unittest.TestCase):
    def test_totals_change_and_file_drop_threshold(self) -> None:
        prev = make_summary(
            line=(800, 1000),
            function=(88, 100),
            branch=(60, 100),
            files=[
                ("src/a.cpp", 90, 100),  # drops 10.0 pp -> listed first
                ("src/b.cpp", 80, 100),  # drops 2.1 pp (779/1000) -> listed
                ("src/c.cpp", 80, 100),  # drops exactly 2.0 pp -> NOT listed
                ("src/d.cpp", 50, 100),  # improves -> NOT listed
                ("src/removed.cpp", 100, 100),  # removed -> NOT listed
                ("src/empty.h", 0, 0),  # zero lines -> NOT listed
            ],
        )
        curr = make_summary(
            line=(805, 1000),
            function=(88, 100),
            branch=(59, 100),
            files=[
                ("src/a.cpp", 80, 100),
                ("src/b.cpp", 779, 1000),
                ("src/c.cpp", 78, 100),
                ("src/d.cpp", 70, 100),
                ("src/new.cpp", 10, 100),  # new file -> NOT listed as a drop
                ("src/empty.h", 0, 0),
            ],
        )
        comp = coverage_report.compare_summaries(curr, prev)
        self.assertTrue(comp.has_previous)
        self.assertIsNone(comp.warning)
        self.assertAlmostEqual(comp.totals[0].delta or 0.0, 0.5)
        self.assertAlmostEqual(comp.totals[1].delta or 0.0, 0.0)
        self.assertAlmostEqual(comp.totals[2].delta or 0.0, -1.0)
        self.assertEqual([f.filename for f in comp.dropped_files], ["src/a.cpp", "src/b.cpp"])
        self.assertAlmostEqual(comp.dropped_files[0].delta, -10.0)
        self.assertEqual(comp.dropped_files[0].missed, 20)

        md = coverage_report.format_comparison(comp)
        self.assertIn("| Lines | 80.0% | 80.5% | +0.5 pp | 805 / 1000 |", md)
        self.assertIn("| Functions | 88.0% | 88.0% | 0.0 pp | 88 / 100 |", md)
        self.assertIn("| Branches | 60.0% | 59.0% | -1.0 pp | 59 / 100 |", md)
        self.assertIn("`src/a.cpp`", md)
        self.assertIn("`src/b.cpp`", md)
        self.assertNotIn("`src/c.cpp` | 80.0%", md)
        self.assertNotIn("[!WARNING]", md)

    def test_top_ten_most_missed_files_watch_list(self) -> None:
        files = [(f"src/f{i:02d}.cpp", 100 - (i * 5), 100) for i in range(1, 13)]
        files.append(("src/perfect.cpp", 50, 50))
        files.append(("src/tie_lower_pct.cpp", 0, 60))  # 60 missed, 0.0%
        files.append(("src/tie_higher_pct.cpp", 40, 100))  # 60 missed, 40.0%
        curr = make_summary(files=files)
        comp = coverage_report.compare_summaries(curr)
        self.assertFalse(comp.has_previous)
        self.assertEqual(len(comp.most_missed), 10)
        self.assertEqual(comp.most_missed[0].filename, "src/tie_lower_pct.cpp")
        self.assertEqual(comp.most_missed[1].filename, "src/f12.cpp")
        self.assertEqual(comp.most_missed[2].filename, "src/tie_higher_pct.cpp")
        names = [f.filename for f in comp.most_missed]
        self.assertNotIn("src/perfect.cpp", names)
        self.assertNotIn("src/f01.cpp", names)

    def test_warning_threshold_boundary_and_drop(self) -> None:
        # Exact 1.0 point drop (including a repeating fraction 5/300 -> 2/300) does not warn.
        prev_exact = make_summary(line=(5, 300))
        curr_exact = make_summary(line=(2, 300))
        self.assertIsNone(coverage_report.compare_summaries(curr_exact, prev_exact).warning)

        # More than 1.0 point drop warns with a clear message.
        prev = make_summary(line=(800, 1000))
        curr = make_summary(line=(785, 1000))
        comp = coverage_report.compare_summaries(curr, prev)
        self.assertIsNotNone(comp.warning)
        self.assertIn("1.5 points", comp.warning or "")
        self.assertIn("80.0% -> 78.5%", comp.warning or "")

    def test_zero_totals_and_no_missed_lines(self) -> None:
        prev = make_summary(line=(10, 10), function=(0, 0), branch=(0, 0), files=[("src/a.cpp", 10, 10)])
        curr = make_summary(line=(10, 10), function=(0, 0), branch=(0, 0), files=[("src/a.cpp", 10, 10)])
        comp = coverage_report.compare_summaries(curr, prev)
        self.assertIsNone(comp.totals[1].delta)
        self.assertEqual(comp.most_missed, [])
        md = coverage_report.format_comparison(comp)
        self.assertIn("| Functions | n/a | n/a | n/a | 0 / 0 |", md)
        self.assertIn("No file fell by more than 2 points.", md)
        self.assertIn("No missed lines.", md)

    def test_cli_compare_writes_summary_and_emits_non_failing_warning(self) -> None:
        prev = make_summary(line=(800, 1000), files=[("src/a.cpp", 90, 100)])
        curr = make_summary(line=(780, 1000), files=[("src/a.cpp", 70, 100)])
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            prev_path = p / "prev.json"
            curr_path = p / "curr.json"
            summary_path = p / "step_summary.md"
            prev_path.write_text(json.dumps(prev), encoding="utf-8")
            curr_path.write_text(json.dumps(curr), encoding="utf-8")
            summary_path.write_text("# Existing gcovr summary\n", encoding="utf-8")

            stdout = io.StringIO()
            with contextlib.redirect_stdout(stdout):
                rc = coverage_report.main(
                    [
                        "compare",
                        str(curr_path),
                        str(prev_path),
                        "--summary",
                        str(summary_path),
                        "--github-warning",
                    ]
                )
            self.assertEqual(rc, 0)
            out = stdout.getvalue()
            self.assertIn("::warning::Total line coverage fell by 2.0 points (80.0% -> 78.0%)", out)

            md = summary_path.read_text(encoding="utf-8")
            self.assertTrue(md.startswith("# Existing gcovr summary\n\n### Change since last `main` run\n"))
            self.assertIn("> [!WARNING]", md)
            self.assertIn("`src/a.cpp`", md)
            self.assertNotIn("::warning::", md)

    def test_cli_compare_without_previous(self) -> None:
        curr = make_summary(line=(50, 100), files=[("src/a.cpp", 50, 100)])
        with tempfile.TemporaryDirectory() as tmp:
            curr_path = Path(tmp) / "curr.json"
            curr_path.write_text(json.dumps(curr), encoding="utf-8")
            stdout = io.StringIO()
            with contextlib.redirect_stdout(stdout):
                rc = coverage_report.main(["compare", str(curr_path), "--github-warning"])
            self.assertEqual(rc, 0)
            out = stdout.getvalue()
            self.assertIn("No previous `main` run was available to compare with.", out)
            self.assertIn("`src/a.cpp`", out)
            self.assertNotIn("::warning::", out)


if __name__ == "__main__":
    unittest.main()
