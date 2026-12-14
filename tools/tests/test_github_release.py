# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""github_release.py: who owns a draft (--owner)."""

import base64
import json
import subprocess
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


class AppKeyTest(unittest.TestCase):
    def test_a_key_pasted_on_one_line_still_signs(self):
        key = subprocess.run(["openssl", "genrsa", "2048"], capture_output=True, text=True, check=True).stdout
        for text in (key, key.replace("\n", "\r\n"), key.replace("\n", "\\n"), key.replace("\n", " "),
                     base64.b64encode(key.encode()).decode()):
            self.assertEqual(g.app_jwt("1", text).count("."), 2)
        with self.assertRaisesRegex(g.GitHubError, "no BEGIN line"):
            g.app_jwt("1", "not a key")

    def test_the_app_id_goes_as_a_number(self):
        key = subprocess.run(["openssl", "genrsa", "2048"], capture_output=True, text=True, check=True).stdout
        for app_id, want in (("123456", 123456), ("123456\n", 123456), ('"123456"', 123456), ("Iv23abc", "Iv23abc")):
            body = g.app_jwt(app_id, key).split(".")[1]
            self.assertEqual(json.loads(base64.urlsafe_b64decode(body + "==="))["iss"], want)


if __name__ == "__main__":
    unittest.main()
