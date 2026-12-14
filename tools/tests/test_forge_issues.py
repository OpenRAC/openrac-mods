# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""forge_issues.py and forge_gh.py: issues on GitHub, pull requests on Forgejo."""

import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import forge_gh  # noqa: E402
import forge_issues  # noqa: E402


def pull(number, body, merged=True, login="openrac-ci"):
    return {"number": number, "body": body, "merged": merged, "user": {"login": login},
            "html_url": f"https://git.openrac.dev/OpenRAC/openrac-mods/pulls/{number}"}


class MergedTest(unittest.TestCase):
    def run_merged(self, pulls, issues):
        calls = []

        def forgejo(method, path, **_):
            return {"login": "openrac-ci"} if path == "user" else pulls

        def github(method, path, body=None, ok_missing=False):
            calls.append((method, path, body))
            if method == "GET":
                return issues.get(int(path.rsplit("/", 1)[-1]))
            return {}

        with mock.patch.object(forge_issues.forge, "request", forgejo), \
                mock.patch.object(forge_gh, "github", github):
            forge_issues.merged()
        return [c for c in calls if c[0] != "GET"]

    def test_closes_the_issue_of_a_merged_pull_request(self):
        writes = self.run_merged([pull(5, "From GH-12, checked by the listing bot.")], {12: {"state": "open"}})
        self.assertEqual(writes, [("PATCH", f"repos/{forge_gh.REPO}/issues/12",
                                   {"state": "closed", "state_reason": "completed"})])

    def test_leaves_the_rest(self):
        writes = self.run_merged([
            pull(5, "From GH-12", merged=False),           # closed, not merged
            pull(6, "From GH-13", login="someone"),         # not the bot's
            pull(7, "Fixes GH-14"),                         # not the bot's body
            pull(8, "From GH-15"),                          # issue already closed
            pull(9, "From GH-16"),                          # a pull request on GitHub
        ], {13: {"state": "open"}, 14: {"state": "open"}, 15: {"state": "closed"},
            16: {"state": "open", "pull_request": {}}})
        self.assertEqual(writes, [])


class ShimTest(unittest.TestCase):
    def test_labels_and_comments_go_to_github(self):
        calls = []
        with mock.patch.object(forge_gh, "github", lambda *a, **k: calls.append((a, k)) or {}), \
                mock.patch.object(sys, "stdin", None):
            forge_gh.main(["issue", "edit", "7", "--label", "approved", "--remove-label", "held"])
            forge_gh.main(["issue", "comment", "7", "--body", "hi"])
        paths = [(a[0], a[1]) for a, _ in calls]
        self.assertEqual(paths, [("DELETE", f"repos/{forge_gh.REPO}/issues/7/labels/held"),
                                 ("POST", f"repos/{forge_gh.REPO}/issues/7/labels"),
                                 ("POST", f"repos/{forge_gh.REPO}/issues/7/comments")])

    def test_issue_list_skips_pull_requests(self):
        page = [{"number": 1, "title": "Review a 1.0.0"}, {"number": 2, "title": "x", "pull_request": {}}]
        with mock.patch.object(forge_gh, "github", lambda *a, **k: page):
            self.assertEqual([i["number"] for i in forge_gh.issues("open", None, "review a")], [1])


if __name__ == "__main__":
    unittest.main()
