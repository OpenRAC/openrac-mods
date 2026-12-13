#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""The listing bot's issues on Forgejo, for Crow CI, which has no issue event (.crow/bot.yaml).

    forge_issues.py bot [--issue N]   the forms and maintainers' labels: one issue, or every open one
    forge_issues.py broken RUN_URL    open or add to the index-broken issue (a failed index build)
    forge_issues.py fixed RUN_URL     close the index-broken issue (a good index build)
    forge_issues.py discussions FILE...  the GitHub Discussion of each listed mod (submit_bot.py)

bot reads each open issue as GitHub's issue event would have given it and hands it to
submit_bot.py: a form (by label or title) to check and apply, an `approved` label on a review
issue, `cleared` or `revoke` on a held issue. An issue is done once: the bot's comment keeps a
hidden key of what it answered (the form's text and labels, or the label's event), and the next
run skips it until the author edits the form or a maintainer labels it again. --issue N answers
issue N whatever its key says.

The token is FORGEJO_REPO_TOKEN (the openrac-ci bot); git gets it in an HTTP header for this
process only. Stdlib only.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import shutil
import subprocess
import sys
import traceback
from pathlib import Path

os.environ["BOT_FORGE"] = "1"
os.environ.setdefault("BOT_NAME", "OpenRAC CI")
os.environ.setdefault("BOT_EMAIL", "ci@openrac.dev")
sys.path.insert(0, str(Path(__file__).resolve().parent))
import alert  # noqa: E402
import forge  # noqa: E402
import forge_gh  # noqa: E402
import submit_bot as bot  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SEEN = "<!-- openrac-seen:"
LABELS = {"approved": "mod-review", "cleared": "held", "revoke": "held"}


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
    git("fetch", "-q", "origin", "+refs/heads/master:refs/remotes/origin/master")
    git("checkout", "-q", "-f", "-B", "master", "refs/remotes/origin/master")
    git("clean", "-q", "-fd", "--", "index", "trust")


def me() -> str:
    return forge.request("GET", "user")["login"]


def comments(number: int) -> list[dict]:
    found, page = [], 1
    while True:
        batch = forge.request("GET", forge.repo_path("issues", number, "comments") + f"?limit=50&page={page}") or []
        found += batch
        if len(batch) < 50:
            return found
        page += 1


def seen(number: int, key: str, login: str) -> bool:
    return any(f"{SEEN}{key} -->" in (c.get("body") or "") for c in comments(number)
               if (c.get("user") or {}).get("login") == login)


def mark(number: int, key: str, login: str) -> None:
    """The key in the bot's newest comment on the issue (a new one if it has none)."""
    mine = [c for c in comments(number) if (c.get("user") or {}).get("login") == login]
    tag = f"\n{SEEN}{key} -->"
    if mine:
        forge.request("PATCH", forge.repo_path("issues", "comments", mine[-1]["id"]),
                      body={"body": (mine[-1].get("body") or "") + tag})
    else:
        forge.request("POST", forge.repo_path("issues", number, "comments"), body={"body": tag.strip()})


def as_event(issue: dict, action: str = "opened", label: str | None = None, sender: str | None = None) -> dict:
    """The issue as GitHub's issue event gave it to submit_bot.py."""
    event = {"action": action, "issue": {
        "number": issue["number"], "title": issue.get("title") or "", "body": issue.get("body") or "",
        "state": issue.get("state") or "open", "labels": [{"name": l["name"]} for l in issue.get("labels") or []],
        "user": {"login": (issue.get("user") or {}).get("login", ""), "id": None}}}
    if label:
        event["label"] = {"name": label}
        event["sender"] = {"login": sender or ""}
    return event


def form_key(issue: dict) -> str:
    text = json.dumps([issue.get("title"), issue.get("body"), sorted(l["name"] for l in issue.get("labels") or [])])
    return "form-" + hashlib.sha256(text.encode()).hexdigest()[:16]


def last_label(number: int, name: str) -> dict | None:
    """The newest timeline event that added label NAME."""
    found, page = None, 1
    while True:
        batch = forge.request("GET", forge.repo_path("issues", number, "timeline") + f"?limit=50&page={page}") or []
        for item in batch:
            if item.get("type") == "label" and (item.get("label") or {}).get("name") == name and item.get("body") == "1":
                found = item
        if len(batch) < 50:
            return found
        page += 1


def answer_form(issue: dict, run_id: str) -> None:
    out = ROOT / ".crow-out" / "bot" / str(issue["number"])
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    http = bot.b.Http(os.environ.get("GITHUB_READ_TOKEN") or None)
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
        wanted = [forge.request("GET", forge.repo_path("issues", only))]
    else:
        wanted = forge_gh.issues("open", None, None)
    failed = 0
    for issue in wanted:
        if issue.get("pull_request") or issue.get("state") != "open":
            continue
        number = issue["number"]
        names = {l["name"] for l in issue.get("labels") or []}
        try:
            # A maintainer's label on a review or held issue.
            for label, kind in LABELS.items():
                if label not in names or kind not in names:
                    continue
                added = last_label(number, label)
                key = f"label-{label}-{(added or {}).get('id', 0)}"
                if only is None and seen(number, key, login):
                    continue
                fresh_master()
                sender = ((added or {}).get("user") or {}).get("login", "")
                print(f"#{number}: {label} by {sender or '?'}")
                bot.main(["approve", "--event", write_event(as_event(issue, "labeled", label, sender))])
                if forge.request("GET", forge.repo_path("issues", number)).get("state") == "open":
                    mark(number, key, login)
            # A form: new, or edited since the bot answered it.
            title = (issue.get("title") or "").strip().lower()
            if names & set(bot.FORMS) or any(title.startswith(t) for t in bot.FORM_TITLES):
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
    return 1 if failed else 0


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
        forge.request("POST", forge.repo_path("issues", found[0]["number"], "comments"), body={"body": body})
        return 0
    made = forge.request("POST", forge.repo_path("issues"), body={
        "title": "The mod index build failed", "body": body, "labels": forge_gh.label_ids(["index-broken"])})
    # Only the first failure pings Discord; the hourly retries add to the issue instead.
    alert.main(["alert", f"The mod list could not be published, and the last good one stays live. {made['html_url']}"])
    return 0


def fixed(run_url: str) -> int:
    for issue in forge_gh.issues("open", "index-broken", None):
        forge.request("POST", forge.repo_path("issues", issue["number"], "comments"),
                      body={"body": f"Published again: {run_url}"})
        forge.request("PATCH", forge.repo_path("issues", issue["number"]), body={"state": "closed"})
        alert.main(["alert", f"The mod list is published again. {run_url}"])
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
    args = parser.parse_args(argv)
    try:
        if args.command == "bot":
            return run_bot(args.issue)
        if args.command == "broken":
            return broken(args.run_url)
        if args.command == "discussions":
            return discussions(args.files)
        return fixed(args.run_url)
    except forge.ForgeError as error:
        print(f"forge_issues: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
