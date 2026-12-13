# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""github_release.py: who owns a draft (--owner)."""

import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import github_release as g  # noqa: E402


class OwnerTest(unittest.TestCase):
    def test_owner_is_read_from_the_draft(self):
        self.assertEqual(g.owner_of({"body": "notes\n" + g.OWNER.format("abc/12")}), "abc/12")
        self.assertIsNone(g.owner_of({"body": "notes"}))
        self.assertIsNone(g.owner_of({"body": None}))

    def test_run_numbers(self):
        self.assertEqual(g.run_number("abc/12"), 12)
        self.assertEqual(g.run_number(None), -1)
        self.assertEqual(g.run_number("abc"), -1)

    def test_another_run_is_refused(self):
        release = {"body": g.OWNER.format("abc/12")}
        g.check_owner(release, SimpleNamespace(tag="t", owner="abc/12"))
        g.check_owner(release, SimpleNamespace(tag="t", owner=None))
        with self.assertRaises(SystemExit):
            g.check_owner(release, SimpleNamespace(tag="t", owner="def/13"))

    def test_an_older_run_cannot_take_a_draft_over(self):
        calls = []
        found = {"id": 1, "draft": True, "body": g.OWNER.format("def/13")}
        old_find, old_call = g.find, g.call
        g.find, g.call = (lambda tag, auth: found), (lambda *a, **k: calls.append(a))
        try:
            with self.assertRaises(SystemExit):
                g.draft(SimpleNamespace(tag="t", owner="abc/12", title=None, notes_file=None), "x")
            self.assertEqual(calls, [])
            g.draft(SimpleNamespace(tag="t", owner="abc/14", title=None, notes_file=None), "x")
            self.assertEqual(len(calls), 1)
        finally:
            g.find, g.call = old_find, old_call


if __name__ == "__main__":
    unittest.main()
