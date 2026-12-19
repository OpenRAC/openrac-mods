#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""The few `gh` commands the listing bot (submit_bot.py) runs, for Crow CI.

submit_bot.py's run_cmd starts this file in place of `gh` when BOT_FORGE is set, with the same
arguments, so the bot's own code stays as it is:

  api PATH | api -X PATCH PATH -f body=TEXT                    Forgejo
  api graphql ...                                              GitHub (Discussions)
  issue comment|edit|create|close|reopen|list ...              Forgejo
  label list|create ...                                        Forgejo
  pr list|create|merge ...                                     Forgejo
  auth setup-git | workflow run ...                            nothing

Issues, labels, code and pull requests are on Forgejo: CI_REPO on CI_FORGE_URL, with
FORGEJO_REPO_TOKEN. Only Discussions stay on GitHub (OpenRAC/openrac-mods), done with the GitHub
App's token (GITHUB_APP_ID, GITHUB_APP_KEY). `auth setup-git` does nothing: forge_issues.py gives
git the token. `workflow run` does nothing: the hourly run builds the index next. Stdlib only.
"""

from __future__ import annotations

import argparse
import json
import sys
import urllib.parse
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import forge  # noqa: E402
import github_release as gh  # noqa: E402

REPO = forge.REPO
PAGE = 50  # Forgejo's largest page
_token: list[str] = []


class Failed(Exception):
    pass


def github(method: str, path: str, body=None, ok_missing: bool = False):
    """A GitHub REST call as the GitHub App (its token is made once per process)."""
    if not _token:
        _token.append(gh.token())
    return gh.call(method, path, _token[0], body=body, ok_missing=ok_missing)


def forgejo(method: str, path: str, body=None, ok_missing: bool = False):
    """A Forgejo API call on this repository's issues; {owner}/{repo} is this repository."""
    owner, repo = REPO.split("/")
    path = path.replace("{owner}", owner).replace("{repo}", repo)
    return forge.request(method, path, body=body, ok_missing=ok_missing)


def number_of(ref: str) -> int:
    """An issue or pull request by its number or its address."""
    return int(str(ref).rstrip("/").rsplit("/", 1)[-1])


def body_of(args, stdin: str) -> str | None:
    if getattr(args, "body_file", None) == "-":
        return stdin
    if getattr(args, "body_file", None):
        return Path(args.body_file).read_text(encoding="utf-8")
    return getattr(args, "body", None)


def pages(path: str) -> list[dict]:
    found, page = [], 1
    sep = "&" if "?" in path else "?"
    while True:
        batch = forgejo("GET", f"{path}{sep}limit={PAGE}&page={page}") or []
        found += batch
        if len(batch) < PAGE:
            return found
        page += 1


def label_ids() -> dict[str, int]:
    return {label["name"]: label["id"] for label in pages(f"repos/{REPO}/labels")}


def labels() -> list[str]:
    return list(label_ids())


def ids_of(names: list[str]) -> list[int]:
    have = label_ids()
    return [have[name] for name in names if name in have]


def issues(state: str, label: str | None, search: str | None, author: str | None = None) -> list[dict]:
    """Issues (no pull requests); SEARCH keeps those whose title holds it."""
    query = {"state": state, "type": "issues"}
    if label:
        query["labels"] = label
    if author:
        query["created_by"] = author
    found = [i for i in pages(f"repos/{REPO}/issues?" + urllib.parse.urlencode(query)) if not i.get("pull_request")]
    if search:
        found = [i for i in found if search.lower() in (i.get("title") or "").lower()]
    return found


def comment(number: int, text: str) -> None:
    forgejo("POST", f"repos/{REPO}/issues/{number}/comments", body={"body": text})


def gh_api(rest: list[str], stdin: str) -> int:
    p = argparse.ArgumentParser(prog="gh api")
    p.add_argument("path")
    p.add_argument("-X", "--method", default="GET")
    p.add_argument("-f", "--raw-field", action="append", default=[])
    p.add_argument("-F", "--field", action="append", default=[])
    args = p.parse_args(rest)
    body = None
    if args.raw_field or args.field:
        body = {}
        for item in args.raw_field:
            key, _, value = item.partition("=")
            body[key] = value
        for item in args.field:
            key, _, value = item.partition("=")
            body[key] = int(value) if value.lstrip("-").isdigit() else value
    if args.path == "graphql":
        query = body.pop("query", "") if body else ""
        answer = github("POST", "graphql", body={"query": query, "variables": body or {}})
    else:
        answer = forgejo(args.method, args.path, body=body)
    print(json.dumps(answer if answer is not None else []))
    return 0


def gh_issue(rest: list[str], stdin: str) -> int:
    action, rest = rest[0], rest[1:]
    p = argparse.ArgumentParser(prog=f"gh issue {action}")
    if action in ("comment", "edit", "close", "reopen"):
        p.add_argument("number")
    p.add_argument("--body")
    p.add_argument("--body-file")
    p.add_argument("--comment")
    p.add_argument("--title")
    p.add_argument("--label", action="append", default=[])
    p.add_argument("--remove-label", action="append", default=[])
    p.add_argument("--state", default="open")
    p.add_argument("--search")
    p.add_argument("--author")
    p.add_argument("--json")
    p.add_argument("--limit")
    args = p.parse_args(rest)
    if action == "comment":
        comment(number_of(args.number), body_of(args, stdin) or "")
    elif action == "edit":
        number = number_of(args.number)
        text = body_of(args, stdin)
        if text is not None:
            forgejo("PATCH", f"repos/{REPO}/issues/{number}", body={"body": text})
        for label in ids_of(args.remove_label):
            forgejo("DELETE", f"repos/{REPO}/issues/{number}/labels/{label}", ok_missing=True)
        if args.label:
            forgejo("POST", f"repos/{REPO}/issues/{number}/labels", body={"labels": ids_of(args.label)})
    elif action in ("close", "reopen"):
        number = number_of(args.number)
        if args.comment:
            comment(number, args.comment)
        forgejo("PATCH", f"repos/{REPO}/issues/{number}", body={"state": "closed" if action == "close" else "open"})
    elif action == "create":
        made = forgejo("POST", f"repos/{REPO}/issues", body={
            "title": args.title or "", "body": body_of(args, stdin) or "", "labels": ids_of(args.label)})
        print(made["html_url"])
    elif action == "list":
        # gh's search "TEXT" in:title: the caller's own title check picks the right one.
        search = (args.search or "").replace(" in:title", "").strip('"') or None
        found = issues(args.state, args.label[0] if args.label else None, search, args.author)
        fields = (args.json or "number").split(",")
        print(json.dumps([{f: (i.get(f) if f != "state" else i.get("state", "").upper()) for f in fields}
                          for i in found]))
    else:
        raise Failed(f"gh issue {action} is not done here")
    return 0


def gh_label(rest: list[str], stdin: str) -> int:
    action, rest = rest[0], rest[1:]
    p = argparse.ArgumentParser(prog=f"gh label {action}")
    if action == "create":
        p.add_argument("name")
    p.add_argument("--color", default="ededed")
    p.add_argument("--description", default="")
    p.add_argument("--force", action="store_true")
    p.add_argument("--limit")
    p.add_argument("--json")
    args = p.parse_args(rest)
    if action == "list":
        print(json.dumps([{"name": name} for name in labels()]))
    elif action == "create":
        body = {"name": args.name, "color": "#" + args.color.lstrip("#").lower(), "description": args.description}
        have = label_ids()
        if args.name in have:
            if not args.force:
                raise Failed(f"label {args.name} exists")
            forgejo("PATCH", f"repos/{REPO}/labels/{have[args.name]}", body=body)
        else:
            forgejo("POST", f"repos/{REPO}/labels", body=body)
    else:
        raise Failed(f"gh label {action} is not done here")
    return 0


def gh_pr(rest: list[str], stdin: str) -> int:
    action, rest = rest[0], rest[1:]
    p = argparse.ArgumentParser(prog=f"gh pr {action}")
    if action == "merge":
        p.add_argument("ref")
    p.add_argument("--head")
    p.add_argument("--base", default="master")
    p.add_argument("--state", default="open")
    p.add_argument("--json")
    p.add_argument("--title")
    p.add_argument("--body")
    p.add_argument("--auto", action="store_true")
    p.add_argument("--squash", action="store_true")
    args = p.parse_args(rest)
    if action == "list":
        if args.state != "open":
            raise Failed("gh pr list: only --state open is done here")
        found = forge.open_pull(args.base, args.head)
        print(json.dumps([{"url": found["html_url"], "number": found["number"]}] if found else []))
    elif action == "create":
        made = forge.request("POST", forge.repo_path("pulls"), body={
            "head": args.head, "base": args.base, "title": args.title or "", "body": args.body or ""})
        print(made["html_url"])
    elif action == "merge":
        # The merge queue (OpenRAC/merge-queue) merges it once its checks pass.
        forge.request("POST", forge.repo_path("pulls", number_of(args.ref), "merge"),
                      body={"Do": "squash", "merge_when_checks_succeed": bool(args.auto)})
    else:
        raise Failed(f"gh pr {action} is not done here")
    return 0


def main(argv: list[str] | None = None) -> int:
    argv = list(sys.argv[1:] if argv is None else argv)
    stdin = "" if sys.stdin is None or sys.stdin.isatty() else sys.stdin.read()
    if not argv:
        print(__doc__)
        return 2
    try:
        if argv[0] == "api":
            return gh_api(argv[1:], stdin)
        if argv[0] == "issue":
            return gh_issue(argv[1:], stdin)
        if argv[0] == "label":
            return gh_label(argv[1:], stdin)
        if argv[0] == "pr":
            return gh_pr(argv[1:], stdin)
        if argv[:2] == ["auth", "setup-git"]:
            return 0
        if argv[:2] == ["workflow", "run"]:
            print("forge_gh: the next hourly run builds the index")
            return 0
        raise Failed(f"gh {' '.join(argv[:2])} is not done here")
    except (Failed, forge.ForgeError, gh.GitHubError) as error:
        print(f"forge_gh: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
