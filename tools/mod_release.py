#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""What a Crow pipeline releases, and the checks before it does (.crow/README.md, Releases).

    mod_release.py plan [--out FILE]
    mod_release.py notes MOD VERSION SHA
    mod_release.py expect MOD

plan writes the releases of this pipeline to FILE (JSON, default .crow-out/release.json) and prints
them. One release per mod: tag <id>-v<version> on the commit. A release comes from:

- a tag <id>-v<version> pushed to Forgejo, on a commit of master whose manifest has that version;
- a manual run with RELEASE=<id>[,<id>...] on master: each mod's version from its manifest;
- a push to master that adds or changes .crow/mod-releases/<id>.json ({"version": "X.Y.Z"}) to the
  version the manifest has, whose tag does not exist yet.

DRY_RUN=true checks and builds everything, and uploads nothing. A version that is not newer than
the mod's last tag is refused (ALLOW_OLDER=true allows it). A tag already on another commit is
refused: bump the version. A tag already on this commit is built again: the draft is finished and
published, a published release is left as it is.

notes prints a release's text. expect prints the files a release must hold. Stdlib only.
"""

from __future__ import annotations

import argparse
import base64
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SEMVER = r"\d+\.\d+\.\d+(?:-[0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*)?"
TAG_RE = re.compile(rf"^([a-z0-9]+(?:-[a-z0-9]+)*)-v({SEMVER})$")
ID_RE = re.compile(r"^[a-z0-9]+(?:-[a-z0-9]+)*$")
# The systems every native mod is built for (.crow/build.yaml): one archive each.
SYSTEMS = ("windows-x86_64", "linux-x86_64", "macos-arm64", "macos-x86_64", "android-arm64")
REQUESTS = ROOT / ".crow" / "mod-releases"


class ReleaseError(Exception):
    pass


def git(*args: str, env: dict | None = None) -> str:
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True,
                          env=env).stdout.strip()


def remote_git(*args: str) -> str:
    """git against Forgejo, signed in when FORGEJO_REPO_TOKEN is set: OpenRAC's repositories are
    for signed-in users only. The token goes in a header through the environment, never argv."""
    token = os.environ.get("FORGEJO_REPO_TOKEN")
    if not token:
        return git(*args)
    env = dict(os.environ)
    n = int(env.get("GIT_CONFIG_COUNT", "0"))
    env[f"GIT_CONFIG_KEY_{n}"] = "http.extraHeader"
    env[f"GIT_CONFIG_VALUE_{n}"] = "Authorization: Basic " + base64.b64encode(f"ci:{token}".encode()).decode()
    env["GIT_CONFIG_COUNT"] = str(n + 1)
    return git(*args, env=env)


def semver_key(version: str):
    """Sort key: a pre-release sorts before its release (semver 2.0.0)."""
    core, _, pre = version.partition("-")
    parts = tuple(int(n) for n in core.split("."))
    if not pre:
        return parts + (1, ())
    return parts + (0, tuple((0, int(p), "") if p.isdigit() else (1, 0, p) for p in pre.split(".")))


def mods() -> dict[str, dict]:
    """Every mod of the repository by its id: folder, version, kind."""
    found = {}
    for manifest in sorted(ROOT.glob("*/openrac-mod.json")):
        data = json.loads(manifest.read_text(encoding="utf-8"))
        found[data["id"]] = {"id": data["id"], "folder": manifest.parent.name, "version": data["version"],
                             "type": data.get("type", "native")}
    return found


def find_mod(name: str, known: dict[str, dict]) -> dict:
    """A mod by its id or its folder."""
    if name in known:
        return known[name]
    for mod in known.values():
        if mod["folder"] == name:
            return mod
    raise ReleaseError(f"no mod {name!r}: ids are {', '.join(sorted(known))}")


def repo_url() -> str:
    server = os.environ.get("CI_FORGE_URL") or "https://git.openrac.dev"
    return f"{server.rstrip('/')}/{os.environ.get('CI_REPO') or 'OpenRAC/openrac-mods'}.git"


def tags() -> dict[str, str]:
    """Every tag on Forgejo and its commit."""
    out = {}
    for line in remote_git("ls-remote", "--tags", repo_url()).splitlines():
        sha, ref = line.split("\t")
        name = ref.removeprefix("refs/tags/")
        if name.endswith("^{}"):
            out[name[:-3]] = sha
        else:
            out.setdefault(name, sha)
    return out


def on_master(sha: str) -> bool:
    """Whether SHA is among master's last 500 commits on Forgejo."""
    remote_git("fetch", "-q", "--depth=500", repo_url(), "+refs/heads/master:refs/remotes/release/master")
    return subprocess.run(["git", "merge-base", "--is-ancestor", sha, "refs/remotes/release/master"],
                          cwd=ROOT).returncode == 0


def check(mod: dict, sha: str, have: dict[str, str], allow_older: bool) -> dict:
    """The release of MOD at its manifest's version on SHA. A tag on SHA already is kept: the
    run finishes its draft or finds it published."""
    version = mod["version"]
    if not re.fullmatch(SEMVER, version):
        raise ReleaseError(f"{mod['id']}: version {version!r} is not X.Y.Z")
    tag = f"{mod['id']}-v{version}"
    if tag in have and have[tag] != sha:
        raise ReleaseError(f"{tag} is on {have[tag][:12]} already, not on {sha[:12]}: bump {mod['id']}'s version")
    older = [t.removeprefix(f"{mod['id']}-v") for t in have
             if t != tag and TAG_RE.match(t) and TAG_RE.match(t).group(1) == mod["id"]]
    newest = max(older, key=semver_key, default=None)
    if newest and semver_key(version) <= semver_key(newest) and not allow_older:
        raise ReleaseError(f"{mod['id']} {version} is not newer than its last release {newest} "
                           "(ALLOW_OLDER=true to release it anyway)")
    return {**mod, "tag": tag, "sha": sha, "apworld": mod["id"] == "archipelago"}


def plan(env: dict[str, str]) -> dict:
    event = env.get("CI_PIPELINE_EVENT", "manual")
    branch = env.get("CI_COMMIT_BRANCH", "")
    dry_run = env.get("DRY_RUN", "false") == "true"
    allow_older = env.get("ALLOW_OLDER", "false") == "true"
    sha = env.get("CI_COMMIT_SHA") or git("rev-parse", "HEAD")
    known = mods()
    have = tags()
    wanted: list[dict] = []
    if event == "tag":
        tag = env.get("CI_COMMIT_TAG", "")
        match = TAG_RE.match(tag)
        if not match:
            # Not a mod's tag (the index pre-release, an old v* tag): nothing to release.
            return {"releases": [], "dry_run": dry_run, "why": f"{tag} is not <id>-v<version>"}
        mod = find_mod(match.group(1), known)
        if mod["version"] != match.group(2):
            raise ReleaseError(f"{tag}: {mod['folder']}/openrac-mod.json says {mod['version']} on this commit")
        if not on_master(sha):
            raise ReleaseError(f"{tag} is on {sha[:12]}, which is not in master's last 500 commits")
        have.pop(tag, None)
        wanted.append(mod)
    elif event == "manual" and env.get("RELEASE", "").strip():
        if branch != "master" and not dry_run:
            raise ReleaseError(f"releases are made from master, not {branch!r} (DRY_RUN=true to try a branch)")
        for name in env["RELEASE"].replace(" ", "").split(","):
            if name:
                wanted.append(find_mod(name, known))
    elif event == "push" and branch == "master":
        for request in sorted(REQUESTS.glob("*.json")):
            mod = find_mod(request.stem, known)
            version = json.loads(request.read_text(encoding="utf-8"))["version"]
            # A later manifest version needs its own request; a released one is done.
            if version == mod["version"] and f"{mod['id']}-v{version}" not in have:
                wanted.append(mod)
    releases = []
    for mod in {m["id"]: m for m in wanted}.values():
        releases.append(check(mod, sha, have, allow_older))
    if releases:
        lock = json.loads((ROOT / "sdk.lock").read_text(encoding="utf-8"))
        if lock.get("dev_ref"):
            raise ReleaseError("sdk.lock builds against an unreleased SDK (dev_ref): pin a released SDK first")
    return {"releases": releases, "dry_run": dry_run}


def expected(mod: dict, version: str) -> list[str]:
    stem = f"{mod['id']}-{version}"
    if mod["type"] == "script":
        files = [f"{stem}.zip"]
    else:
        files = [f"{stem}.zip"] + [f"{stem}-{system}.zip" for system in SYSTEMS]
    if mod["id"] == "archipelago":
        files.append("rac1.apworld")
    return files + ["SHA256SUMS"]


def notes(mod: str, version: str, sha: str) -> str:
    sdk = json.loads((ROOT / "sdk.lock").read_text(encoding="utf-8"))["version"]
    return (f"{mod} {version}, built by Crow CI from {sha}, against the OpenRAC mod SDK {sdk}.\n\n"
            "Install: OpenRAC launcher, Mods tab. Or add the .zip there.\n")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    p = commands.add_parser("plan")
    p.add_argument("--out", type=Path, default=ROOT / ".crow-out" / "release.json")
    p = commands.add_parser("notes")
    for name in ("mod", "version", "sha"):
        p.add_argument(name)
    commands.add_parser("expect").add_argument("mod")
    args = parser.parse_args(argv)
    try:
        if args.command == "plan":
            result = plan(dict(os.environ))
            args.out.parent.mkdir(parents=True, exist_ok=True)
            args.out.write_text(json.dumps(result, indent=1) + "\n", encoding="utf-8")
            for release in result["releases"]:
                print(f"release {release['tag']} ({release['type']}) from {release['sha'][:12]}"
                      + (" (dry run)" if result["dry_run"] else ""))
            if not result["releases"]:
                print(f"no release: {result.get('why', 'nothing asked for')}")
        elif args.command == "notes":
            print(notes(args.mod, args.version, args.sha), end="")
        elif args.command == "expect":
            mod = find_mod(args.mod, mods())
            print("\n".join(expected(mod, mod["version"])))
    except (ReleaseError, subprocess.CalledProcessError, KeyError, ValueError) as error:
        print(f"mod_release.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
