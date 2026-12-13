#!/usr/bin/env python3
"""Unit tests for tools/release/changelog.py (run by ctest as Tools.Changelog)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "release"))
import changelog  # noqa: E402


class EntryTest(unittest.TestCase):
    def test_features_and_fixes_are_listed_with_their_scope(self) -> None:
        self.assertEqual(changelog.entry("feat(apps): serve the web mixer by default"),
                         ("Added", "- **apps:** Serve the web mixer by default"))
        self.assertEqual(changelog.entry("fix: send bytes outside their locks"),
                         ("Fixed", "- Send bytes outside their locks"))
        self.assertEqual(changelog.entry("perf(server): fewer copies"), ("Changed", "- **server:** Fewer copies"))

    def test_internal_commits_are_left_out(self) -> None:
        for subject in ("chore: release 0.3.0", "ci: faster", "docs: typo", "test(x): more", "build: version 0.2.0",
                        "refactor: rename", "Merge pull request #8 from kohsh/x", "not conventional at all"):
            self.assertIsNone(changelog.entry(subject), subject)

    def test_breaking_changes_have_their_own_heading_whatever_the_type(self) -> None:
        self.assertEqual(changelog.entry("refactor(wire)!: new frame header"),
                         ("Breaking", "- **wire:** New frame header"))

    def test_a_trailing_pull_request_number_is_dropped(self) -> None:
        self.assertEqual(changelog.entry("feat: pair network clients (#4)"), ("Added", "- Pair network clients"))


class RenderTest(unittest.TestCase):
    def test_sections_come_in_a_fixed_order(self) -> None:
        text = changelog.render("1.2.0", "2026-12-12", ["fix: b", "feat: a", "feat!: c", "ci: d"])
        self.assertEqual(text, "## 1.2.0 - 2026-12-12\n\n### Breaking\n\n- C\n\n### Added\n\n- A\n\n"
                               "### Fixed\n\n- B\n")

    def test_a_release_without_user_facing_commits_says_so(self) -> None:
        self.assertIn("No user-facing changes.", changelog.render("1.0.1", "2026-12-12", ["ci: x"]))


class FileTest(unittest.TestCase):
    def test_insert_puts_the_new_release_first_under_the_header(self) -> None:
        text = changelog.insert("", "## 1.0.0 - d\n\nold\n")
        text = changelog.insert(text, "## 1.1.0 - d\n\nnew\n")
        self.assertTrue(text.startswith(changelog.HEADER))
        self.assertLess(text.index("## 1.1.0"), text.index("## 1.0.0"))

    def test_extract_returns_one_sections_body(self) -> None:
        text = changelog.HEADER + "\n## 1.1.0 - d\n\nnew\n\n## 1.0.0 - d\n\nold\n"
        self.assertEqual(changelog.extract(text, "1.1.0"), "new\n")
        self.assertEqual(changelog.extract(text, "1.0.0"), "old\n")
        self.assertIsNone(changelog.extract(text, "1.0"))
        self.assertIsNone(changelog.extract(text, "2.0.0"))

    def test_the_repository_changelog_covers_every_release_tag(self) -> None:
        text = changelog.CHANGELOG.read_text(encoding="utf-8")
        for version in ("0.1.0", "0.1.1", "0.1.2", "0.2.0", "0.3.0", "0.4.0"):
            self.assertIsNotNone(changelog.extract(text, version), version)


if __name__ == "__main__":
    unittest.main()
