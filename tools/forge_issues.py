#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""The listing bot for Crow CI, which has no issue event (.crow/bot.yaml).

    forge_issues.py bot [--issue N]   the forms and maintainers' labels: one issue, or every open one
    forge_issues.py broken RUN_URL    open or add to the index-broken issue (a failed index build)
    forge_issues.py fixed RUN_URL     close the index-broken issue (a good index build)
    forge_issues.py merged            the status of the issues whose pull request was closed
    forge_issues.py discussions FILE...  the GitHub Discussion of each listed mod (submit_bot.py)

The issues, the code and its pull requests are on Forgejo (OpenRAC/openrac-mods); only the
Discussions stay on GitHub. bot reads each open issue as GitHub's issue event would have given it
and hands it to
submit_bot.py: a form (by label or title) to check and apply, an `approved` label on a review
issue, `cleared` or `revoke` on a held issue. An issue is done once: the bot's comment keeps a
hidden key of what it answered (the form's text and labels, or the label's event), and the next
run skips it until the author edits the form or a maintainer labels it again. --issue N answers
issue N whatever its key says. Each run also looks at the bot's closed pull requests (the body
starts "From #N", or "From GH-N" from before the issues moved): the checklist comment says whether
it was merged, and a merged one closes its issue. Links to pull requests on GitHub in the GitHub
workflow's comments are changed to their copies on Forgejo.

Issues moved from GitHub are Forgejo's Ghost's (id -1), and so are their comments. The bot's old
comments there still count as its own (they hold its marker or keys), and their forms are not
answered again: nobody can say who wrote them now.

Forgejo calls and git go through FORGEJO_REPO_TOKEN (the openrac-ci bot); git gets it in an HTTP
header for this process only. Discussions go through the GitHub App (GITHUB_APP_ID,
GITHUB_APP_KEY). Stdlib only.
"""

from __future__ import annotations

import argparse
import base64
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import traceback
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ci_retry  # noqa: E402
import forge  # noqa: E402
import forge_gh  # noqa: E402
import github_app as gh  # noqa: E402
import submit_bot as bot  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SEEN = "<!-- openrac-seen:"
STATUS = "<!-- openrac-status:"
# The GitHub workflow's bot, before Crow: its comments count as the bot's own.
OLD_BOTS = {"github-actions[bot]"}
LABELS = {"approved": "mod-review", "cleared": "held", "revoke": "held"}
FROM = re.compile(r"From (?:GH-|#)(\d+)\b")
# Forgejo's Ghost: the poster of everything moved from GitHub, which nobody can post as.
GHOST = -1
# A pull request the GitHub workflow opened, moved to Forgejo with the repository: its poster is
# Forgejo's Ghost (id -1), which nobody can post as.
MIGRATED = re.compile(r"From #(\d+), checked by the listing bot\b")
# A pull request link in the GitHub workflow's comments, from before the move.
GITHUB_PULL = re.compile(r"https://github\.com/OpenRAC/openrac-mods/pull/\d+")


def git_auth() -> None:
    """git pushes signed in, through the environment of this process and its children only."""
    token = os.environ.get("FORGEJO_REPO_TOKEN")
    if not token:
        raise SystemExit("forge_issues: FORGEJO_REPO_TOKEN is missing (the secret forgejo_repo_token)")
    header = "Authorization: Basic " + base64.b64encode(f"ci:{token}".encode()).decode()
    n = int(os.environ.get("GIT_CONFIG_COUNT", "0"))
    os.environ[f"GIT_CONFIG_KEY_{n}"] = f"http.{forge.SERVER.rstrip('/')}/.extraHeader"
    os.environ[f"GIT_CONFIG_VALUE_{n}"] = header
    os.environ["GIT_CONFIG_COUNT"] = str(n + 1)


def git(*args: str) -> str:
    return subprocess.run(["git", "-C", str(ROOT), *args], check=True, capture_output=True, text=True).stdout


def fresh_master() -> None:
    """The newest master, clean: each issue starts from it, as a new checkout would."""
    git("remote", "set-url", "origin", forge.repo_url())
    if ci_retry.git(["git", "-C", str(ROOT), "fetch", "-q", "origin", "+refs/heads/master:refs/remotes/origin/master"]):
        raise forge.ForgeError("could not fetch master")
    git("checkout", "-q", "-f", "-B", "master", "refs/remotes/origin/master")
    git("clean", "-q", "-fd", "--", "index", "trust")


def me() -> str:
    """The bot's login on Forgejo: only its own comments hold keys that count."""
    return forge.request("GET", "user")["login"]


def comments(number: int) -> list[dict]:
    # Forgejo gives every comment at once here: this list has no pages.
    return forge_gh.forgejo("GET", f"repos/{forge_gh.REPO}/issues/{number}/comments") or []


def ours(c: dict, login: str) -> bool:
    """The bot's comment: its own, or one moved from GitHub that holds its marker or a key."""
    user = c.get("user") or {}
    if user.get("login") in OLD_BOTS | {login}:
        return True
    body = c.get("body") or ""
    return user.get("id") == GHOST and (bot.MARKER in body or SEEN in body)


def mine(number: int, login: str) -> list[dict]:
    return [c for c in comments(number) if ours(c, login)]


def seen(number: int, key: str, login: str, since: str | None = None) -> bool:
    """The bot answered KEY already. An issue the GitHub workflow answered has no keys: its form
    counts as answered when the checklist comment is there, a label when the bot wrote after it
    (SINCE, the label's time). The key is then written, so nothing is answered twice."""
    have = mine(number, login)
    if any(f"{SEEN}{key} -->" in (c.get("body") or "") for c in have):
        return True
    if not have or any(SEEN in (c.get("body") or "") for c in have):
        return False
    if since is None:
        old = any(bot.MARKER in (c.get("body") or "") for c in have)
    else:
        old = any((c.get("created_at") or "") >= since for c in have)
    if old:
        mark(number, key, login)
    return old


def mark(number: int, key: str, login: str) -> None:
    """The key, hidden, in the bot's newest comment on the issue. The bot adds no comment of its own
    for it: with none (nothing to say), the issue is answered again next time, which changes nothing."""
    have = mine(number, login)
    if have:
        forge_gh.forgejo("PATCH", f"repos/{forge_gh.REPO}/issues/comments/{have[-1]['id']}",
                        body={"body": (have[-1].get("body") or "") + f"\n{SEEN}{key} -->"})


def as_event(issue: dict, action: str = "opened", label: str | None = None, sender: str | None = None) -> dict:
    """The issue as GitHub's issue event gave it to submit_bot.py."""
    event = {"action": action, "issue": {
        "number": issue["number"], "title": issue.get("title") or "", "body": issue.get("body") or "",
        "state": issue.get("state") or "open", "labels": [{"name": l["name"]} for l in issue.get("labels") or []],
        "user": {"login": (issue.get("user") or {}).get("login", ""), "id": (issue.get("user") or {}).get("id")}}}
    if label:
        event["label"] = {"name": label}
        event["sender"] = {"login": sender or ""}
    return event


def form_key(issue: dict) -> str:
    text = json.dumps([issue.get("title"), issue.get("body"), sorted(l["name"] for l in issue.get("labels") or [])])
    return "form-" + hashlib.sha256(text.encode()).hexdigest()[:16]


def last_label(number: int, name: str) -> dict | None:
    """The newest timeline event that added label NAME (Forgejo: type "label", body "1")."""
    found = None
    for item in forge_gh.pages(f"repos/{forge_gh.REPO}/issues/{number}/timeline"):
        if item.get("type") == "label" and item.get("body") == "1" and (item.get("label") or {}).get("name") == name:
            found = item
    return found


def answer_form(issue: dict, run_id: str) -> None:
    out = ROOT / ".crow-out" / "bot" / str(issue["number"])
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    http = bot.b.Http()
    vips = bot.media.run_vips if bot.media.have_vips() else None
    try:
        result = bot.check(as_event(issue), ROOT, http, bot.time.time(), out, vips)
    except Exception:  # noqa: BLE001 - the author gets a plain message, the log the traceback
        traceback.print_exc()
        result = {"issue": issue["number"], "error": True}
    print(json.dumps({k: result.get(k) for k in ("issue", "form", "id", "ok", "skip", "error")}))
    try:
        bot.apply(result, out / "files", ROOT, run_id=run_id)
    except Exception:  # noqa: BLE001
        traceback.print_exc()
        bot.upsert_comment(issue["number"], bot.render({"error": True}, run=run_id))


def run_bot(only: int | None) -> int:
    git_auth()
    login = me()
    run_id = os.environ.get("CI_PIPELINE_NUMBER", "?")
    if only is not None:
        wanted = [forge_gh.forgejo("GET", f"repos/{forge_gh.REPO}/issues/{only}")]
    else:
        wanted = forge_gh.issues("open", None, None)
    links = listing_pulls()
    failed = 0
    for issue in wanted:
        if issue.get("pull_request") or issue.get("state") != "open":
            continue
        number = issue["number"]
        names = {l["name"] for l in issue.get("labels") or []}
        try:
            if number in links:
                relink(number, login, links[number])
            # A maintainer's label on a review or held issue.
            for label, kind in LABELS.items():
                if label not in names or kind not in names:
                    continue
                added = last_label(number, label)
                key = f"label-{label}-{(added or {}).get('id', 0)}"
                if only is None and seen(number, key, login, (added or {}).get("created_at") or ""):
                    continue
                fresh_master()
                sender = ((added or {}).get("user") or {}).get("login", "")
                print(f"#{number}: {label} by {sender or '?'}")
                bot.main(["approve", "--event", write_event(as_event(issue, "labeled", label, sender))])
                if forge_gh.forgejo("GET", f"repos/{forge_gh.REPO}/issues/{number}").get("state") == "open":
                    mark(number, key, login)
            # A form: new, or edited since the bot answered it.
            title = (issue.get("title") or "").strip().lower()
            if names & set(bot.FORMS) or any(title.startswith(t) for t in bot.FORM_TITLES):
                if (issue.get("user") or {}).get("id") == GHOST:
                    print(f"#{number}: form moved from GitHub, not answered again")
                    continue
                key = form_key(issue)
                if only is None and seen(number, key, login):
                    continue
                fresh_master()
                print(f"#{number}: form")
                answer_form(issue, run_id)
                mark(number, key, login)
        except Exception:  # noqa: BLE001 - one issue's failure does not stop the others
            traceback.print_exc()
            failed += 1
    fresh_master()
    try:
        merged(login)
    except Exception:  # noqa: BLE001
        traceback.print_exc()
        failed += 1
    return 1 if failed else 0


def merged(login: str) -> int:
    """The issues of the bot's pull requests that were closed: the checklist comment gets a status
    line (added, or not and why), and a merged one closes its issue. The newest 50 closed pull
    requests are enough for an hourly run. A status is written once per pull request."""
    bot_login = forge.request("GET", "user")["login"]
    pulls = forge.request("GET", forge.repo_path("pulls") + "?state=closed&sort=recentupdate&limit=50") or []
    for pull in pulls:
        number = issue_of(pull, bot_login)
        if number is None:
            continue
        issue = forge_gh.forgejo("GET", f"repos/{forge_gh.REPO}/issues/{number}", ok_missing=True)
        if not issue or issue.get("state") != "open" or issue.get("pull_request"):
            continue
        url = pull["html_url"]
        if pull.get("merged"):
            text = f"✅ Done: {url} was merged. The next index build (within the hour) follows it."
        else:
            text = (f"❌ Not added: a maintainer closed {url} without merging it. The reason is in its "
                    "comments. Edit this issue to try again.")
        print(f"#{number}: {'merged' if pull.get('merged') else 'closed'} {url}")
        relink(number, login, url)
        status(number, login, pull["number"], text, pull.get("closed_at") or "")
        if pull.get("merged"):
            forge_gh.forgejo("PATCH", f"repos/{forge_gh.REPO}/issues/{number}", body={"state": "closed"})
    return 0


def issue_of(pull: dict, bot_login: str) -> int | None:
    """The issue a listing pull request came from: the bot's ("From #N" or "From GH-N"), or one the GitHub
    workflow opened and the move brought over ("From #N, checked by the listing bot")."""
    poster = pull.get("user") or {}
    if poster.get("login") == bot_login:
        found = FROM.match(pull.get("body") or "")
    elif poster.get("id") == -1:
        found = MIGRATED.match(pull.get("body") or "")
    else:
        found = None
    return int(found.group(1)) if found else None


def listing_pulls() -> dict[int, str]:
    """Issue number -> address of its newest listing pull request on Forgejo, open or closed."""
    bot_login = forge.request("GET", "user")["login"]
    found: dict[int, tuple[int, str]] = {}
    page = 1
    while True:
        pulls = forge.request("GET", forge.repo_path("pulls") + f"?state=all&limit=50&page={page}") or []
        for pull in pulls:
            number = issue_of(pull, bot_login)
            if number is not None and pull["number"] > found.get(number, (0, ""))[0]:
                found[number] = (pull["number"], pull["html_url"])
        if len(pulls) < 50:
            return {k: url for k, (_, url) in found.items()}
        page += 1


def relink(number: int, login: str, url: str) -> None:
    """The GitHub workflow's comments point at the pull request on GitHub: point them at URL, its
    copy on Forgejo. Only a link: a comment the bot may not edit (403) is left as it is."""
    for c in mine(number, login):
        body = c.get("body") or ""
        new = GITHUB_PULL.sub(url, body)
        if new == body:
            continue
        try:
            forge_gh.forgejo("PATCH", f"repos/{forge_gh.REPO}/issues/comments/{c['id']}", body={"body": new})
        except forge.ForgeError as error:
            if error.code != 403:
                raise
            print(f"#{number}: may not edit comment {c['id']}, its link stays on GitHub")


def when(text: str) -> datetime.datetime:
    return datetime.datetime.fromisoformat(text.replace("Z", "+00:00"))


def status(number: int, login: str, pull: int, text: str, closed_at: str) -> None:
    """TEXT on top of the bot's checklist comment, once per pull request (a new comment if the
    issue has none). A checklist written after the pull request was closed (the author edited the
    issue) is newer news: it stays as it is."""
    tag = f"{STATUS}{pull} -->"
    have = mine(number, login)
    if any(tag in (c.get("body") or "") for c in have):
        return
    checklist = [c for c in have if bot.MARKER in (c.get("body") or "")]
    if checklist and closed_at and when(checklist[-1].get("updated_at") or closed_at) > when(closed_at):
        return
    if checklist:
        body = checklist[-1].get("body") or ""
        head, _, rest = body.partition(bot.MARKER)
        forge_gh.forgejo("PATCH", f"repos/{forge_gh.REPO}/issues/comments/{checklist[-1]['id']}",
                        body={"body": f"{head}{bot.MARKER}\n**{text}**\n{tag}{rest}"})
    else:
        forge_gh.comment(number, f"{text}\n{tag}")


def write_event(event: dict) -> str:
    path = ROOT / ".crow-out" / "bot" / "event.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(event), encoding="utf-8")
    return str(path)


def broken(run_url: str) -> int:
    forge_gh.main(["label", "create", "index-broken", "--color", "B60205",
                   "--description", "The mod index build failed", "--force"])
    body = f"The mod index build failed: {run_url}. The last good index.json stays live."
    found = forge_gh.issues("open", "index-broken", None)
    if found:
        forge_gh.comment(found[0]["number"], body)
        return 0
    forge_gh.forgejo("POST", f"repos/{forge_gh.REPO}/issues", body={
        "title": "The mod index build failed", "body": body, "labels": forge_gh.ids_of(["index-broken"])})
    return 0


def fixed(run_url: str) -> int:
    for issue in forge_gh.issues("open", "index-broken", None):
        forge_gh.comment(issue["number"], f"Published again: {run_url}")
        forge_gh.forgejo("PATCH", f"repos/{forge_gh.REPO}/issues/{issue['number']}", body={"state": "closed"})
    return 0


def discussions(files: list[str]) -> int:
    """One GitHub Discussion per listed mod; their numbers go to master on Forgejo."""
    git_auth()
    fresh_master()
    args = ["discussions"]
    for name in files:
        args += ["--index", name]
    return bot.main(args)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("bot").add_argument("--issue", type=int)
    commands.add_parser("broken").add_argument("run_url", nargs="?", default="")
    commands.add_parser("fixed").add_argument("run_url", nargs="?", default="")
    commands.add_parser("discussions").add_argument("files", nargs="+")
    commands.add_parser("merged")
    args = parser.parse_args(argv)
    # submit_bot.py's `gh` is forge_gh.py.
    os.environ["BOT_FORGE"] = "1"
    bot.ON_FORGE = True
    bot.BOT_NAME = os.environ.get("BOT_NAME") or "OpenRAC CI"
    bot.BOT_EMAIL = os.environ.get("BOT_EMAIL") or "ci@openrac.dev"
    try:
        if args.command == "bot":
            return run_bot(args.issue)
        if args.command == "broken":
            return broken(args.run_url)
        if args.command == "discussions":
            return discussions(args.files)
        if args.command == "merged":
            return merged(me())
        return fixed(args.run_url)
    except (forge.ForgeError, gh.GitHubError) as error:
        print(f"forge_issues: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
