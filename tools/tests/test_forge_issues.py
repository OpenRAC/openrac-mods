# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""forge_issues.py and forge_gh.py: issues and pull requests on Forgejo, Discussions on GitHub."""

import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import forge_gh  # noqa: E402
import forge_issues  # noqa: E402


def pull(number, body, merged=True, login="openrac-ci", user_id=6):
    return {"number": number, "body": body, "merged": merged, "user": {"login": login, "id": user_id},
            "closed_at": "2026-12-14T09:00:00+01:00",
            "html_url": f"https://git.openrac.dev/OpenRAC/openrac-mods/pulls/{number}"}


BOT = "openrac-bot[bot]"
CHECKLIST = {"id": 99, "user": {"login": BOT}, "updated_at": "2026-12-14T07:30:00Z",
             "body": forge_issues.bot.MARKER + "\n**Submit x**\n\n✅ Ready"}


class RelinkTest(unittest.TestCase):
    def test_links_go_to_forgejo(self):
        old = {"id": 7, "user": {"login": "github-actions[bot]"},
               "body": "✅ Ready: https://github.com/OpenRAC/openrac-mods/pull/456. A maintainer reviews it."}
        other = {"id": 8, "user": {"login": "someone"}, "body": "https://github.com/OpenRAC/openrac-mods/pull/456"}
        calls = []
        with mock.patch.object(forge_gh, "forgejo", lambda *a, **k: calls.append((a, k))), \
                mock.patch.object(forge_issues, "comments", lambda n: [old, other]):
            forge_issues.relink(455, BOT, "https://git.openrac.dev/OpenRAC/openrac-mods/pulls/456")
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0][0][1], f"repos/{forge_gh.REPO}/issues/comments/7")
        self.assertEqual(calls[0][1]["body"]["body"],
                         "✅ Ready: https://git.openrac.dev/OpenRAC/openrac-mods/pulls/456. A maintainer reviews it.")

    def test_a_comment_it_may_not_edit_is_left(self):
        old = {"id": 7, "user": {"login": "Ghost", "id": -1},
               "body": forge_issues.bot.MARKER + " https://github.com/OpenRAC/openrac-mods/pull/456"}

        def forbidden(*a, **k):
            raise forge_issues.forge.ForgeError("PATCH: HTTP 403", 403)

        with mock.patch.object(forge_gh, "forgejo", forbidden), \
                mock.patch.object(forge_issues, "comments", lambda n: [old]):
            forge_issues.relink(455, BOT, "https://git.openrac.dev/OpenRAC/openrac-mods/pulls/456")

        def broken(*a, **k):
            raise forge_issues.forge.ForgeError("PATCH: HTTP 500", 500)

        with mock.patch.object(forge_gh, "forgejo", broken), \
                mock.patch.object(forge_issues, "comments", lambda n: [old]):
            with self.assertRaises(forge_issues.forge.ForgeError):
                forge_issues.relink(455, BOT, "https://git.openrac.dev/OpenRAC/openrac-mods/pulls/456")

    def test_listing_pulls_by_issue(self):
        pages = [[pull(456, "From #455, checked by the listing bot.", login="Ghost", user_id=-1),
                  pull(463, "fix(ci): something", login="nickyy00", user_id=1),
                  pull(470, "From GH-455, checked by the listing bot."),
                  pull(471, "From GH-459, checked by the listing bot.", login="someone", user_id=9)]]

        def forgejo(method, path, **_):
            return {"login": "openrac-ci"} if path == "user" else pages.pop(0)

        with mock.patch.object(forge_issues.forge, "request", forgejo):
            self.assertEqual(forge_issues.listing_pulls(),
                             {455: "https://git.openrac.dev/OpenRAC/openrac-mods/pulls/470"})


class MergedTest(unittest.TestCase):
    def run_merged(self, pulls, issues, comments=()):
        calls = []

        def forgejo(method, path, **_):
            return {"login": "openrac-ci"} if path == "user" else pulls

        def github(method, path, body=None, ok_missing=False):
            calls.append((method, path, body))
            if method == "GET":
                issue = issues.get(int(path.rsplit("/", 1)[-1]))
                # Forgejo gives every issue the key, null when it is no pull request.
                return issue and {"pull_request": None, **issue}
            return {}

        with mock.patch.object(forge_issues.forge, "request", forgejo), \
                mock.patch.object(forge_gh, "forgejo", github), \
                mock.patch.object(forge_issues, "comments", lambda n: list(comments)):
            forge_issues.merged(BOT)
        return [c for c in calls if c[0] != "GET"]

    def test_merged_adds_the_status_and_closes(self):
        writes = self.run_merged([pull(5, "From GH-12, checked by the listing bot.")], {12: {"state": "open"}},
                                 [CHECKLIST])
        self.assertEqual(writes[0][1], f"repos/{forge_gh.REPO}/issues/comments/99")
        self.assertIn("✅ Done", writes[0][2]["body"])
        self.assertIn("<!-- openrac-status:5 -->", writes[0][2]["body"])
        self.assertEqual(writes[1], ("PATCH", f"repos/{forge_gh.REPO}/issues/12", {"state": "closed"}))

    def test_a_pull_request_moved_from_github_counts(self):
        body = "From #455, checked by the listing bot. @OpenRAC/maintainers, please review.\n\nCloses #455"
        writes = self.run_merged([pull(456, body, login="Ghost", user_id=-1)], {455: {"state": "open"}}, [CHECKLIST])
        self.assertEqual(writes[1][1], f"repos/{forge_gh.REPO}/issues/455")
        # The same text from anyone else is not the bot's.
        self.assertEqual(self.run_merged([pull(456, body, login="someone", user_id=9)], {455: {"state": "open"}},
                                         [CHECKLIST]), [])

    def test_closed_says_why_and_stays_open(self):
        writes = self.run_merged([pull(5, "From GH-12", merged=False)], {12: {"state": "open"}}, [CHECKLIST])
        self.assertEqual(len(writes), 1)
        self.assertIn("❌ Not added", writes[0][2]["body"])

    def test_no_duplicate_status(self):
        done = {**CHECKLIST, "body": CHECKLIST["body"] + "\n<!-- openrac-status:5 -->"}
        self.assertEqual(self.run_merged([pull(5, "From GH-12", merged=False)], {12: {"state": "open"}}, [done]), [])

    def test_a_newer_checklist_stays(self):
        newer = {**CHECKLIST, "updated_at": "2026-12-14T08:30:00Z"}  # after 09:00+01:00
        self.assertEqual(self.run_merged([pull(5, "From GH-12", merged=False)], {12: {"state": "open"}}, [newer]), [])

    def test_leaves_the_rest(self):
        writes = self.run_merged([
            pull(6, "From GH-13", login="someone"),         # not the bot's
            pull(7, "Fixes GH-14"),                         # not the bot's body
            pull(8, "From GH-15"),                          # issue already closed
            pull(9, "From GH-16"),                          # a pull request on GitHub
        ], {13: {"state": "open"}, 14: {"state": "open"}, 15: {"state": "closed"},
            16: {"state": "open", "pull_request": {"merged": False}}})
        self.assertEqual(writes, [])


class RunBotTest(unittest.TestCase):
    def test_answers_a_form_with_a_null_pull_request(self):
        # Forgejo gives "pull_request": null on every issue: that is no pull request.
        issue = {"number": 492, "state": "open", "title": "Submit: x", "pull_request": None,
                 "labels": [{"name": "mod-submission"}], "user": {"login": "someone", "id": 24}}
        answered = []
        with mock.patch.object(forge_issues, "git_auth", lambda: None), \
                mock.patch.object(forge_issues, "me", lambda: "openrac-ci"), \
                mock.patch.object(forge_issues.forge_gh, "issues", lambda *a: [issue]), \
                mock.patch.object(forge_issues, "listing_pulls", lambda: {}), \
                mock.patch.object(forge_issues, "seen", lambda *a: False), \
                mock.patch.object(forge_issues, "fresh_master", lambda: None), \
                mock.patch.object(forge_issues, "answer_form", lambda i, r: answered.append(i["number"])), \
                mock.patch.object(forge_issues, "mark", lambda *a: None), \
                mock.patch.object(forge_issues, "merged", lambda login: 0):
            self.assertEqual(forge_issues.run_bot(None), 0)
        self.assertEqual(answered, [492])


class SeenTest(unittest.TestCase):
    def seen(self, have, since=None):
        marks = []
        with mock.patch.object(forge_issues, "comments", lambda n: have), \
                mock.patch.object(forge_issues, "mark", lambda *a: marks.append(a)):
            return forge_issues.seen(3, "k", BOT, since), marks

    def test_old_workflow_checklist_counts_once(self):
        old = {**CHECKLIST, "user": {"login": "github-actions[bot]"}}
        self.assertEqual(self.seen([old]), (True, [(3, "k", BOT)]))

    def test_keys_decide_once_there(self):
        keyed = {**CHECKLIST, "body": CHECKLIST["body"] + "\n<!-- openrac-seen:other -->"}
        self.assertEqual(self.seen([keyed]), (False, []))

    def test_old_label_answered_after_it(self):
        reply = {"id": 1, "user": {"login": BOT}, "created_at": "2026-12-01T10:00:00Z", "body": "Approved by x"}
        self.assertTrue(self.seen([reply], "2026-12-01T09:00:00Z")[0])
        self.assertFalse(self.seen([reply], "2026-12-01T11:00:00Z")[0])

    def test_others_comments_do_not_count(self):
        fake = {**CHECKLIST, "user": {"login": "someone"}}
        self.assertEqual(self.seen([fake]), (False, []))


class ShimTest(unittest.TestCase):
    LABELS = [{"name": "approved", "id": 3}, {"name": "held", "id": 4}]

    def test_labels_and_comments_go_to_forgejo(self):
        calls = []

        def forgejo(method, path, body=None, ok_missing=False):
            calls.append((method, path, body))
            return self.LABELS if "/labels?" in path else {}

        with mock.patch.object(forge_gh, "forgejo", forgejo), mock.patch.object(sys, "stdin", None):
            forge_gh.main(["issue", "edit", "7", "--label", "approved", "--remove-label", "held"])
            forge_gh.main(["issue", "comment", "7", "--body", "hi"])
        writes = [c for c in calls if c[0] != "GET"]
        self.assertEqual(writes, [("DELETE", f"repos/{forge_gh.REPO}/issues/7/labels/4", None),
                                  ("POST", f"repos/{forge_gh.REPO}/issues/7/labels", {"labels": [3]}),
                                  ("POST", f"repos/{forge_gh.REPO}/issues/7/comments", {"body": "hi"})])

    def test_issue_list_skips_pull_requests(self):
        page = [{"number": 1, "title": "Review a 1.0.0"}, {"number": 2, "title": "x", "pull_request": {}}]
        seen = []
        with mock.patch.object(forge_gh, "forgejo", lambda m, path, **k: seen.append(path) or page):
            self.assertEqual([i["number"] for i in forge_gh.issues("open", None, "review a", "ann")], [1])
        self.assertIn("type=issues", seen[0])
        self.assertIn("created_by=ann", seen[0])

    def test_discussions_stay_on_github(self):
        calls = []
        with mock.patch.object(forge_gh, "github", lambda *a, **k: calls.append(a) or {}), \
                mock.patch.object(forge_gh, "forgejo", lambda *a, **k: self.fail("not Forgejo")), \
                mock.patch.object(sys, "stdin", None), mock.patch("builtins.print"):
            forge_gh.main(["api", "graphql", "-f", "query={ x }"])
        self.assertEqual(calls, [("POST", "graphql")])


class GhostTest(unittest.TestCase):
    def test_moved_bot_comments_count(self):
        moved = {"id": 5, "user": {"login": "Ghost", "id": -1}, "body": forge_issues.bot.MARKER + " ok"}
        other = {"id": 6, "user": {"login": "Ghost", "id": -1}, "body": "a user's comment"}
        with mock.patch.object(forge_issues, "comments", lambda n: [moved, other]):
            self.assertEqual([c["id"] for c in forge_issues.mine(3, "openrac-ci")], [5])

    def test_label_from_timeline(self):
        items = [{"type": "label", "body": "1", "id": 1, "label": {"name": "approved"}, "user": {"login": "a"}},
                 {"type": "label", "body": "", "id": 2, "label": {"name": "approved"}, "user": {"login": "b"}},
                 {"type": "comment", "id": 3}]
        with mock.patch.object(forge_gh, "pages", lambda path: items):
            self.assertEqual(forge_issues.last_label(3, "approved")["id"], 1)


if __name__ == "__main__":
    unittest.main()
