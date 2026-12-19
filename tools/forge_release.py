#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""
The mods' releases on OpenRAC's Forgejo, for CI (.crow/). Made after OpenRAC's
tools/forge_release.py: keep the two alike.

  forge_release.py stage TAG SYSTEM SHA FILE...
  forge_release.py fetch TAG SHA DIR --systems A,B
  forge_release.py publish TAG SHA --systems A,B [--prerelease] [--title T] [--notes-file F]
  forge_release.py prune MOD
  forge_release.py state TAG
  forge_release.py list PATTERN
  forge_release.py assets TAG

A mod's release is <id>-v<version>. It is a draft while it is built, and never changes once it is
published. stage puts one system's FILEs on the draft TAG (made when there is none) with a list
of them (SYSTEM.json: the commit, each file's size and SHA-256). fetch downloads the files of
SYSTEMS into DIR when this commit's builds put them there. publish checks that every file on the
draft is one that this commit's builds of SYSTEMS staged, whole, removes the lists and makes the
draft public, its tag on SHA. Forgejo makes that tag when it publishes: nobody pushes it. prune
deletes MOD's releases but the KEEP newest; their tags stay. state prints none, draft or
published; list prints the tag and state of each release whose tag matches PATTERN (shell-style).

The server comes from CI_FORGE_URL, else https://git.openrac.dev; the repository from
FORGE_RELEASE_REPO, else OpenRAC/openrac-mods; the token from FORGEJO_REPO_TOKEN. Standard
library only. Network failures are tried again (ci_retry.py).
"""

import argparse
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ci_retry  # noqa: E402

SERVER = (os.environ.get("CI_FORGE_URL") or "https://git.openrac.dev").rstrip("/")
REPO = os.environ.get("FORGE_RELEASE_REPO") or "OpenRAC/openrac-mods"
# Seconds a new draft waits before it looks for one another build made at the same moment.
SETTLE = float(os.environ.get("FORGE_RELEASE_SETTLE") or 1)
# Forgejo's largest page.
PAGE = 50
# The releases of a mod that stay: the newest and the one before it.
KEEP = 2
SEMVER = r"\d+\.\d+\.\d+(?:-[0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*)?"
MOD_TAG = re.compile(rf"([a-z0-9]+(?:-[a-z0-9]+)*)-v({SEMVER})")
# A system's list of the files it staged, on the draft until it is published.
LIST = re.compile(r"stage-([a-z0-9_]+)\.json")


class ForgeError(Exception):
    pass


def call(method, path, body=None, data=None, headers=None, ok_missing=False, raw=False):
    """One API call: its JSON answer, or bytes with RAW. None for 404 with OK_MISSING."""
    headers = dict(headers or {})
    token = os.environ.get("FORGEJO_REPO_TOKEN")
    if token:
        headers["Authorization"] = f"token {token}"
    if body is not None:
        data = json.dumps(body).encode()
        headers["Content-Type"] = "application/json"
    url = path if path.startswith(("https://", "http://")) else f"{SERVER}/api/v1/{path}"

    def attempt():
        if hasattr(data, "seek"):
            data.seek(0)  # a file sent again from its start
        with urllib.request.urlopen(urllib.request.Request(url, data=data, method=method, headers=headers),
                                    timeout=1800) as answer:
            return answer.read()

    try:
        text = ci_retry.call(f"{method} {url.split('?')[0]}", attempt, idempotent=method != "POST")
    except urllib.error.HTTPError as error:
        if error.code == 404 and ok_missing:
            return None
        raise ForgeError(f"{method} {url}: HTTP {error.code} {error.read().decode(errors='replace')[:300]}") from None
    if raw:
        return text
    return json.loads(text) if text.strip() else None


def repo(*parts):
    return "/".join([f"repos/{REPO}", *(urllib.parse.quote(str(part), safe="") for part in parts)])


def releases():
    """Every release, drafts too, newest first."""
    found, page = [], 1
    while True:
        batch = call("GET", f"{repo('releases')}?limit={PAGE}&page={page}")
        found += batch
        if len(batch) < PAGE:
            return found
        page += 1


def drafts(tag):
    """Every release of TAG, oldest first (two builds may make a draft at once)."""
    return sorted((r for r in releases() if r["tag_name"] == tag), key=lambda r: r["id"])


def find(tag):
    return next(iter(drafts(tag)), None)


def assets_of(release):
    return call("GET", repo("releases", release["id"]))["assets"]


def remove(release, asset, why, live=()):
    """The only way a file is deleted. Only from a draft, or a file named in LIVE (the index's own
    files, swapped for new ones); only the very file that was looked at (same id and name, asked
    again just now). Returns False when it is gone already."""
    fresh = call("GET", repo("releases", release["id"]))
    if fresh["tag_name"] != release["tag_name"]:
        raise ForgeError(f"not deleting {asset['name']}: the release is {fresh['tag_name']} now, not {release['tag_name']}")
    if not fresh["draft"] and asset["name"] not in live:
        raise ForgeError(f"not deleting {asset['name']}: {fresh['tag_name']} is published")
    now = next((a for a in fresh["assets"] if a["id"] == asset["id"]), None)
    if now is None:
        return False
    if now["name"] != asset["name"]:
        raise ForgeError(f"not deleting {asset['name']}: that file is {now['name']} now")
    call("DELETE", repo("releases", release["id"], "assets", asset["id"]), ok_missing=True)
    print(f"{fresh['tag_name']}: deleted {asset['name']} ({why})")
    return True


def draft(tag, title=None, body=""):
    """The draft TAG, made when there is none; the oldest when two builds made one at once."""
    have = drafts(tag)
    if not have:
        made = call("POST", repo("releases"), body={"tag_name": tag, "name": title or tag, "body": body, "draft": True})
        time.sleep(SETTLE)
        have = drafts(tag)
        if have[0]["id"] != made["id"]:
            # Another build made one at the same moment: the oldest stays, this one goes. Only a
            # draft just made here and still empty, so nothing can be lost.
            fresh = call("GET", repo("releases", made["id"]))
            if fresh["draft"] and fresh["tag_name"] == tag and not fresh["assets"]:
                call("DELETE", repo("releases", made["id"]), ok_missing=True)
        else:
            print(f"made the draft {tag}")
    if not have[0]["draft"]:
        raise ForgeError(f"{tag} is published: its files are not changed")
    return have[0]


def put(release, path, name=None, live=False):
    """Uploads PATH under a passing name, then swaps it in for the file of its name: a run again
    replaces its own file, and a LIVE file (the index's) is missing for a moment only."""
    name = name or path.name.replace(" ", ".")
    passing = f"{name}.part"
    allowed = (name, passing) if live else ()
    for asset in assets_of(release):
        if asset["name"] == passing:
            remove(release, asset, "left by an upload that stopped", allowed)
    size = path.stat().st_size
    with path.open("rb") as stream:
        new = call("POST", f"{repo('releases', release['id'], 'assets')}?{urllib.parse.urlencode({'name': passing})}",
                   data=stream, headers={"Content-Type": "application/octet-stream", "Content-Length": str(size)})
    for asset in assets_of(release):
        if asset["name"] == name:
            remove(release, asset, "replaced by the new upload", allowed)
    call("PATCH", repo("releases", release["id"], "assets", new["id"]), body={"name": name})
    print(f"{release['tag_name']}: {name}")


def add(release, path):
    """Uploads a file that is not on the release yet, in one call: for files named by their hash,
    which are never replaced."""
    size = path.stat().st_size
    with path.open("rb") as stream:
        call("POST", f"{repo('releases', release['id'], 'assets')}?{urllib.parse.urlencode({'name': path.name})}",
             data=stream, headers={"Content-Type": "application/octet-stream", "Content-Length": str(size)})
    print(f"{release['tag_name']}: {path.name}")


def read(asset):
    """A file's bytes."""
    return call("GET", asset["browser_download_url"], raw=True)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        while chunk := stream.read(1 << 20):
            digest.update(chunk)
    return digest.hexdigest()


def lists(release):
    """Each system's list of staged files on the draft, by system."""
    found = {}
    for asset in assets_of(release):
        match = LIST.fullmatch(asset["name"])
        if match:
            found[match.group(1)] = json.loads(read(asset))
    return found


def stage(args):
    paths = [Path(f) for f in args.files]
    names = [path.name.replace(" ", ".") for path in paths]
    if len(set(names)) != len(names):
        raise ForgeError(f"two files share a name: {' '.join(names)}")
    reserved = [n for n in names if LIST.fullmatch(n) or n.endswith(".part")]
    if reserved:
        raise ForgeError(f"names the staging keeps for itself: {' '.join(reserved)}")
    release = draft(args.tag)
    staged = lists(release)
    mine = staged.pop(args.system, None)
    theirs = {name: system for system, listed in staged.items() for name in listed["files"]}
    clash = [f"{name} ({theirs[name]})" for name in names if name in theirs]
    if clash:
        raise ForgeError(f"other systems' files have these names: {' '.join(clash)}")
    for path, name in zip(paths, names):
        put(release, path, name)
    # This system's files from an earlier run that this run does not make. Never another
    # system's, never a file this run just put there.
    left = [n for n in (mine or {}).get("files", {}) if n not in names and n not in theirs]
    for asset in assets_of(release):
        if asset["name"] in left or asset["name"].removesuffix(".part") in left:
            remove(release, asset, f"an earlier {args.system} build's, not made by this one")
    files = {name: {"size": path.stat().st_size, "sha256": sha256(path)} for path, name in zip(paths, names)}
    listed = {"tag": args.tag, "system": args.system, "sha": args.sha, "files": files}
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / f"stage-{args.system}.json"
        path.write_text(json.dumps(listed, indent=1) + "\n", encoding="utf-8")
        put(release, path)


def check_staging(tag, sha, systems, whole=True):
    """The draft TAG and the files this commit's builds of SYSTEMS staged on it (name: size and
    SHA-256). With WHOLE, nothing else may be on the draft. Else a ForgeError that names each
    problem."""
    found = drafts(tag)
    if len(found) != 1 or not found[0]["draft"]:
        raise ForgeError(f"want one draft {tag}, found {len(found)}{'' if not found or found[0]['draft'] else ' (published)'}")
    release = found[0]
    staged = lists(release)
    problems, expected = [], {}
    for system in systems:
        listed = staged.get(system)
        if listed is None:
            problems.append(f"no files from {system}")
        elif listed.get("tag") != tag:
            problems.append(f"{system}'s list is of another release")
        elif listed.get("sha") != sha:
            problems.append(f"{system} was built from {str(listed.get('sha'))[:9]}, not {sha[:9]}")
        else:
            expected.update(listed["files"])
    have = {}
    for asset in assets_of(release):
        if LIST.fullmatch(asset["name"]):
            if whole and LIST.fullmatch(asset["name"]).group(1) not in systems:
                problems.append(f"{asset['name']} is of a system this release does not build")
            continue
        have[asset["name"]] = asset
        want = expected.get(asset["name"])
        if want is None:
            if whole:
                problems.append(f"{asset['name']} is not from this commit's builds")
        elif asset["size"] != want["size"]:
            problems.append(f"{asset['name']} is not whole")
    problems += [f"{name} is missing" for name in expected if name not in have]
    if problems:
        raise ForgeError(f"{tag} is not ready: " + "; ".join(problems))
    return release, expected, have


def fetch(args):
    _, expected, have = check_staging(args.tag, args.sha, args.systems.split(","), whole=False)
    token = os.environ.get("FORGEJO_REPO_TOKEN")
    for name, want in expected.items():
        dest = Path(args.dir) / name

        def attempt(asset=have[name], dest=dest):
            headers = {"Authorization": f"token {token}"} if token else {}
            request = urllib.request.Request(asset["browser_download_url"], headers=headers)
            with urllib.request.urlopen(request, timeout=1800) as answer, dest.open("wb") as out:
                while chunk := answer.read(1 << 20):
                    out.write(chunk)

        ci_retry.call(f"download {name}", attempt, idempotent=True)
        if sha256(dest) != want["sha256"]:
            raise ForgeError(f"{name} is not the file its build staged (another SHA-256)")
        print(f"{args.tag}: fetched {name}")


def tag_for_release(tag, sha):
    """Readies TAG for a draft that publishes onto it on SHA: Forgejo makes the tag itself then,
    and a bare tag of that name (left by a stopped run) would clash with the release, so it goes.
    A tag on another commit stops."""
    there = call("GET", repo("tags", tag), ok_missing=True)
    if there is None:
        return
    if there["commit"]["sha"] != sha:
        raise ForgeError(f"{tag} is on {there['commit']['sha'][:9]} already, not on {sha[:9]}")
    if find(tag) is None:
        call("DELETE", repo("tags", tag))
        print(f"removed the bare tag {tag}: publishing makes it again")


def publish(args):
    if not MOD_TAG.fullmatch(args.tag):
        raise ForgeError(f"{args.tag} is not a mod's tag (<id>-v<version>)")
    release, _, _ = check_staging(args.tag, args.sha, args.systems.split(","))
    for asset in assets_of(release):
        if LIST.fullmatch(asset["name"]):
            remove(release, asset, "the staging's list, not a release file")
    tag_for_release(args.tag, args.sha)
    edit = {"draft": False, "prerelease": bool(args.prerelease), "target_commitish": args.sha,
            "name": args.title or args.tag}
    if args.notes_file:
        edit["body"] = Path(args.notes_file).read_text(encoding="utf-8")
    call("PATCH", repo("releases", release["id"]), body=edit)
    print(f"published {args.tag}")


def version_key(version):
    """Sort key: a pre-release sorts before its release (semver 2.0.0)."""
    core, _, pre = version.partition("-")
    parts = tuple(int(n) for n in core.split("."))
    if not pre:
        return parts + (1, ())
    return parts + (0, tuple((0, int(p), "") if p.isdigit() else (1, 0, p) for p in pre.split(".")))


def versions_of(mod, found):
    """The published releases of MOD, newest first."""
    mine = [r for r in found if not r["draft"] and MOD_TAG.fullmatch(r["tag_name"])
            and MOD_TAG.fullmatch(r["tag_name"]).group(1) == mod]
    return sorted(mine, key=lambda r: version_key(MOD_TAG.fullmatch(r["tag_name"]).group(2)), reverse=True)


def prune(args):
    """Deletes MOD's published releases but the KEEP newest. A deleted release keeps its git tag."""
    for old in versions_of(args.mod, releases())[KEEP:]:
        fresh = call("GET", repo("releases", old["id"]))
        if fresh["tag_name"] != old["tag_name"] or not versions_of(args.mod, [fresh]):
            raise ForgeError(f"not deleting {old['tag_name']}: it changed since it was looked at")
        call("DELETE", repo("releases", fresh["id"]), ok_missing=True)
        print(f"deleted the release {fresh['tag_name']} ({len(fresh['assets'])} files); its tag stays")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    p = commands.add_parser("stage")
    for name in ("tag", "system", "sha"):
        p.add_argument(name)
    p.add_argument("files", nargs="+")
    p = commands.add_parser("fetch")
    for name in ("tag", "sha", "dir"):
        p.add_argument(name)
    p.add_argument("--systems", required=True)
    p = commands.add_parser("publish")
    p.add_argument("tag")
    p.add_argument("sha", help="the commit its tag goes on: Forgejo makes the tag")
    p.add_argument("--systems", required=True)
    p.add_argument("--prerelease", action="store_true")
    p.add_argument("--title")
    p.add_argument("--notes-file")
    commands.add_parser("prune").add_argument("mod")
    for name in ("state", "assets"):
        commands.add_parser(name).add_argument("tag")
    commands.add_parser("list").add_argument("pattern")
    args = parser.parse_args()
    try:
        if args.command == "stage":
            stage(args)
        elif args.command == "fetch":
            fetch(args)
        elif args.command == "publish":
            publish(args)
        elif args.command == "prune":
            prune(args)
        elif args.command == "state":
            found = find(args.tag)
            print("none" if found is None else "draft" if found["draft"] else "published")
        elif args.command == "list":
            for release in releases():
                if fnmatch.fnmatchcase(release["tag_name"], args.pattern):
                    print(release["tag_name"], "draft" if release["draft"] else "published")
        elif args.command == "assets":
            release = find(args.tag)
            for asset in assets_of(release) if release else []:
                print(asset["name"])
    except ForgeError as error:
        print(f"forge_release.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
