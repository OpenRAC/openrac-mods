#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""The mod index: every mod of this repository and every listed external mod, in one index.json.

    python3 tools/build_index.py [--out DIR] [--check] [--offline FIXTURE_DIR] [--check-entry FILE]
    python3 tools/build_index.py --validate index.json [--with index.json]

Lists the in-repo mods (each top-level folder with an openrac-mod.json, plus its optional
listing.json) and the external entries index/<id>.json, reads their releases (tags
<id>-v<version> or v<version>; this repository's on OpenRAC's Forgejo, the others' on GitHub), and writes DIR/index.json (format 1, INDEX_FORMAT), DIR/stats.json
(daily download totals) and DIR/media-src/ (the pictures for tools/media.py).

GitHub is read with no token (60 API calls an hour). So GitHub's answers are kept in
DIR/github-cache.json, and a build asks again for at most API_BUDGET calls' worth of repos: new ones,
then ones whose tags changed (seen the way git does, with no API), then the longest unread. Hashes,
owners and attestations still come only from the API.

Every mod gets a trust label (tools/trust.py: trust/verified.json, trust/trusted.json), every new
native version is scanned (tools/binary_scan.py); a dangerous finding not in index/cleared.json
holds the version (DIR/held.json, one issue each). Also writes DIR/details/details-<id>.json,
DIR/picks.json, DIR/maps.json (the shared maps, read only by launchers that install maps) and,
with index/policy.json community on, DIR/community.json. Each map file is checked before it is
listed (tools/map_check.py).

--check only validates (PR CI). A broken release skips only that version (the last good one stays);
a broken entry fails. An external mod whose openrac-mod.json at its default branch breaks, or a
dependency cycle, fails --check; the hourly build keeps that mod's last listing (or drops the
versions that close the cycle) so the other mods still update. --offline reads recorded responses (FIXTURE_DIR/routes.json) instead of the
network, for tests. GITHUB_TOKEN, if set, is sent to api.github.com only. MOD_INDEXES (comma-separated
index URLs) lists the other indexes ids must not clash with. Stdlib only.
"""
from __future__ import annotations

import argparse
import datetime as dt
import email.utils
import hashlib
import json
import math
import os
import random
import re
import struct
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import binary_scan  # noqa: E402
import map_check  # noqa: E402
import media  # noqa: E402

import trust  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
# OpenRAC's Forgejo: this repository, its releases and the index are there. Listed mods of other
# authors are on GitHub.
FORGE = (os.environ.get("CI_FORGE_URL") or "https://git.openrac.dev").rstrip("/")
SOURCE = f"{FORGE}/OpenRAC/openrac-mods"
OLD_SOURCE = "https://github.com/OpenRAC/openrac-mods"  # in entries written before the move
INDEX_TAG = "index"
MEDIA_BASE = f"{SOURCE}/releases/download/{INDEX_TAG}/"
INDEX_URL = MEDIA_BASE + "index.json"
PORT_REPO = "OpenRAC/OpenRAC"
PORT_HEADER = "sdk/include/openrac/openrac_mod.h"
DEV_BRANCH = "develop"
# Each channel's latest.json: on Forgejo, else the last one GitHub got.
STABLE_MANIFESTS = (f"{FORGE}/{PORT_REPO}/releases/download/launcher-stable/latest.json",
                    f"https://github.com/{PORT_REPO}/releases/latest/download/latest.json")
DEV_MANIFESTS = (f"{FORGE}/{PORT_REPO}/releases/download/launcher-dev-{DEV_BRANCH}/latest.json",
                 f"https://github.com/{PORT_REPO}/releases/download/launcher-dev-{DEV_BRANCH}/latest.json")

FORMAT = 1
EXPIRES = dt.timedelta(days=7)
STATS_DAYS = 30
TAGS = ["gameplay", "controls", "cosmetic", "qol", "speedrun", "randomizer", "multiplayer", "accessibility",
        "camera", "audio", "ui", "tools"]
IMPACT = ["cosmetic", "gameplay", "speedrun-safe", "touches-saves", "online"]
LINK_KEYS = ["bugs", "discord", "docs"]
TYPES = ["script", "native", "data", "pack", "map"]
PLATFORMS = ["linux-x86_64", "linux-aarch64", "windows-x86_64", "windows-arm64", "macos-arm64", "macos-x86_64",
             "android-arm64"]
ID_RE = re.compile(r"^[a-z0-9]+(-[a-z0-9]+)*$")
SEMVER_RE = re.compile(r"^(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*))?$")
SEMVER = r"\d+\.\d+\.\d+(?:-[0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*)?"
API_RE = re.compile(r"^\d+\.\d+$")
CONSTRAINT_RE = re.compile(r"^(>=|=)" + SEMVER + "$")
HEX64 = re.compile(r"^[0-9a-f]{64}$")
REPO_RE = re.compile(r"^https://github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+)$")
OWN_REPOS = (SOURCE.removeprefix(FORGE + "/"), PORT_REPO)  # read from Forgejo
FORGE_PAGE = 50  # Forgejo's largest page
SETTING_KEY_RE = re.compile(r"^[a-z0-9_]{1,64}$")

MAX_ID = 64
MAX_DESCRIPTION = 300
MAX_TEXT = 64 * 1024  # readme, changelog
MAX_FILES = 500
MAX_SCREENSHOTS = 12
MAX_VIDEOS = 4
MAX_CAPTION = 200
MAX_ALIASES = 10
MAX_SETTINGS = 64  # values a pack gives one mod
MAX_SETTING_TEXT = 200
MAX_SUMS = 256 * 1024
MAX_CD = 2 * 1024 * 1024
COOL_DOWN = 3600  # seconds a new external native version waits
INDEX_FILES = ("schema.json", "revoked.json", "approved.json", "discussions.json",
               "cleared.json", "policy.json", "picks-pin.json")
SCAN_LIMIT = 256 * 1024 * 1024  # the largest archive downloaded for the scan
TOO_BIG = "an archive too large to scan"
SCANS_PER_RUN = 20  # full archive scans in one build; the rest wait for the next hour
WORKERS = 8  # mods built at once: most of the time is waiting for GitHub
GONE_RUNS = 3  # hourly builds a deleted or private repo's mod stays listed
API_BUDGET = 40  # GitHub API calls a build spends on repos' releases: GitHub gives 60 an hour with no token
API_RESERVE = 10  # calls of the hour left for the rest: attestations of new versions, the bot
API_CACHE = "github-cache.json"  # the answers kept between builds, beside index.json
MAX_REFS = 8 * 1024 * 1024
AUTHOR_LISTING = "openrac-listing.json"  # listing fields the author keeps in their own repo
AUTHOR_REVOKED = "openrac-revoked.json"  # versions the author pulled: [{versions, reason}]
LISTING_KEYS = {"id", "description", "tags", "impact", "links", "recommends", "suggests", "aliases", "featured",
                "media", "aiAssisted", "readmeFile"}
ENTRY_KEYS = LISTING_KEYS | {"repo", "path", "type", "name", "author", "license", "homepage", "games", "readme",
                             "versions"}


class EntryError(Exception):
    """An entry that is broken: fails --check and the build."""


class ReleaseError(Exception):
    """One release that is broken: only its version is skipped."""


class RepoGone(Exception):
    """The repo of an external entry is deleted or private."""


class NotRead(Exception):
    """An external repo with no kept answer, in a build with no API calls left: read in a later one."""


class HeadError(EntryError):
    """An external entry's openrac-mod.json at its default branch is missing or broken: a change in the
    author's repo. It fails --check; the hourly build keeps the mod's last listing instead."""


class NetError(Exception):
    """The network failed after the retries. status: the HTTP status, when an answer came."""

    def __init__(self, message: str = "", status: int | None = None):
        super().__init__(message)
        self.status = status


# ------------------------------------------------------------------------------------------------
# Versions
# ------------------------------------------------------------------------------------------------

def semver_key(v: str):
    """Sort key: a pre-release sorts before its release (semver 2.0.0 precedence)."""
    m = SEMVER_RE.match(v)
    if not m:
        return (-1, -1, -1, 0, ())
    pre = m.group(4)
    ids = ()
    if pre:
        ids = tuple((0, int(p), "") if p.isdigit() else (1, 0, p) for p in pre.split("."))
    return (int(m.group(1)), int(m.group(2)), int(m.group(3)), 0 if pre else 1, ids)


def iso(t: dt.datetime) -> str:
    return t.astimezone(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def norm_time(s: str | None) -> str:
    if not s:
        return ""
    try:
        return iso(dt.datetime.fromisoformat(s.replace("Z", "+00:00")))
    except ValueError:
        return ""


# ------------------------------------------------------------------------------------------------
# HTTP, with retries
# ------------------------------------------------------------------------------------------------

class Response:
    def __init__(self, status: int, headers, body: bytes):
        self.status, self.headers, self.body = status, headers or {}, body

    def header(self, name: str) -> str | None:
        for k, v in dict(self.headers).items():
            if k.lower() == name.lower():
                return v
        return None

    def json(self):
        return json.loads(self.body)


class Http:
    """GET with full-jitter backoff; honours Retry-After and X-RateLimit-Reset. The token goes to
    api.github.com only, and never across a redirect."""

    def __init__(self, token: str | None = None, sleep=time.sleep, rand=random.random, attempts: int = 5,
                 clock=time.time):
        self.token, self.sleep, self.rand, self.attempts, self.clock = token, sleep, rand, attempts, clock
        self.calls = 0

    def _open(self, url: str, headers: dict, limit: int) -> Response:
        req = urllib.request.Request(url, headers={"User-Agent": "openrac-mod-index", **headers})
        if self.token and urllib.parse.urlsplit(url).hostname == "api.github.com":
            req.add_unredirected_header("Authorization", f"Bearer {self.token}")
        with urllib.request.urlopen(req, timeout=30) as r:
            body = r.read(limit + 1)
            if len(body) > limit:
                raise NetError(f"{url}: over {limit} bytes")
            return Response(r.status, r.headers, body)

    def wait_for(self, status: int, headers, attempt: int) -> float | None:
        """How long to wait before trying again, or None to give up now."""
        r = Response(status, headers, b"")
        retry_after = r.header("Retry-After")
        if retry_after:
            try:
                return float(retry_after)
            except ValueError:
                when = email.utils.parsedate_to_datetime(retry_after)
                return max(0.0, when.timestamp() - self.clock())
        if r.header("X-RateLimit-Remaining") == "0" and r.header("X-RateLimit-Reset"):
            return max(0.0, float(r.header("X-RateLimit-Reset")) - self.clock()) + 1
        if status == 429 or status >= 500:
            return self.rand() * min(60.0, 2.0 ** attempt)
        return None

    def get(self, url: str, headers: dict | None = None, limit: int = 32 * 1024 * 1024) -> Response:
        headers = headers or {}
        for attempt in range(self.attempts):
            self.calls += 1
            try:
                return self._open(url, headers, limit)
            except urllib.error.HTTPError as e:
                wait = self.wait_for(e.code, e.headers, attempt) if e.code in (403, 429) or e.code >= 500 else None
                if wait is None:
                    return Response(e.code, e.headers, e.read(2048) if e.fp else b"")
                if wait > 900:
                    raise NetError(f"{url}: rate limited for {int(wait)} s") from None
            except (urllib.error.URLError, TimeoutError, ConnectionError) as e:
                wait = self.rand() * min(60.0, 2.0 ** attempt)
                if attempt == self.attempts - 1:
                    raise NetError(f"{url}: {e}") from None
            if attempt < self.attempts - 1:
                self.sleep(wait)
        raise NetError(f"{url}: gave up after {self.attempts} tries")


class Offline(Http):
    """Recorded responses: FIXTURE_DIR/routes.json maps a URL to a file (or {file, status}).
    An unknown URL is a 404. Range requests get the slice."""

    def __init__(self, fixture: Path):
        super().__init__()
        self.fixture = Path(fixture)
        self.routes = json.loads((self.fixture / "routes.json").read_text())
        self.seen: list[str] = []

    def get(self, url: str, headers: dict | None = None, limit: int = 32 * 1024 * 1024) -> Response:
        self.calls += 1
        self.seen.append(url)
        route = self.routes.get(url)
        if route is None:
            return Response(404, {}, b"")
        if isinstance(route, str):
            route = {"file": route}
        body = (self.fixture / route["file"]).read_bytes() if route.get("file") else b""
        status = route.get("status", 200)
        rng = (headers or {}).get("Range")
        if rng and status == 200:
            m = re.match(r"bytes=(\d+)-(\d+)", rng)
            if m:
                body = body[int(m.group(1)):int(m.group(2)) + 1]
                status = 206
        if len(body) > limit:
            raise NetError(f"{url}: over {limit} bytes")
        return Response(status, route.get("headers", {}), body)


# ------------------------------------------------------------------------------------------------
# GitHub
# ------------------------------------------------------------------------------------------------

def why(r: Response) -> str:
    """GitHub's reason for a refusal, short: a refused token says so."""
    try:
        message = str(r.json().get("message") or "")
    except (ValueError, AttributeError):
        message = ""
    if not message:
        return ""
    if r.status == 401 or "suspended" in message.lower() or "bad credentials" in message.lower():
        return f": {message[:120]} (the token is refused: replace GITHUB_TOKEN)"
    return f": {message[:120]}"


RELEASE_KEYS = ("tag_name", "draft", "prerelease", "published_at", "created_at", "body")
ASSET_KEYS = ("name", "state", "size", "digest", "browser_download_url", "download_count")


def slim(releases: list) -> list:
    """The parts of GitHub's releases the index reads: what is kept between builds."""
    out = []
    for rel in releases:
        item = {k: rel[k] for k in RELEASE_KEYS if k in rel}
        item["body"] = str(item.get("body") or "")[:MAX_TEXT]
        item["assets"] = [{k: a[k] for k in ASSET_KEYS if k in a} for a in rel.get("assets", [])]
        out.append(item)
    return out


def valid_record(record) -> bool:
    """Whether a kept answer has the shape this tool wrote, with every file on github.com."""
    try:
        if record["info"] is None:  # the repo is gone: nothing else was asked
            return isinstance(record["read"], int)
        return (isinstance(record["read"], int) and isinstance(record["releases"], list)
                and isinstance(record["info"]["owner"], dict)
                and isinstance(record.get("commits", {}), dict)
                and all(isinstance(a["name"], str) and a["browser_download_url"].startswith("https://github.com/")
                        for rel in record["releases"] for a in rel["assets"]))
    except (KeyError, TypeError, AttributeError):
        return False


def ref_state(refs: dict[str, str] | None) -> tuple[str | None, str | None]:
    """(a hash of every tag and its commit, the default branch's commit); (None, None) when unread."""
    if refs is None:
        return None, None
    tags = "\n".join(f"{name} {sha}" for name, sha in sorted(refs.items()) if name.startswith("refs/tags/"))
    return hashlib.sha256(tags.encode()).hexdigest(), refs.get("HEAD")


class GitHub:
    """The repositories' releases and files: GitHub's, and Forgejo's for OpenRAC's own (OWN_REPOS)."""

    def __init__(self, http: Http):
        self.http = http
        self._releases: dict[str, list] = {}
        self._locks: dict[str, threading.Lock] = {}
        self.modes: dict[str, str] = {}  # per planned repo: "fresh", "kept" or "skip" (plan)
        self.old: dict[str, dict] = {}  # the last build's answers
        self.new: dict[str, dict] = {}  # this build's

    def refs(self, owner: str, repo: str) -> dict[str, str] | None:
        """{ref: commit} of a GitHub repo, read the way git does (not the API, so no limit). None
        when it cannot be read. It only says whether a repo changed: nothing in the index comes from it."""
        url = f"https://github.com/{owner}/{repo}.git/info/refs?service=git-upload-pack"
        try:
            r = self.http.get(url, limit=MAX_REFS)
        except NetError:
            return None
        if r.status != 200:
            return None
        out, body, at = {}, r.body, 0
        while at + 4 <= len(body):
            try:
                size = int(body[at:at + 4], 16)
            except ValueError:
                return None
            if size == 0:  # a flush line
                at += 4
                continue
            if size < 4 or at + size > len(body):
                return None
            line = body[at + 4:at + size].split(b"\0")[0].rstrip(b"\n")
            at += size
            if line.startswith(b"#"):
                continue
            m = re.fullmatch(rb"([0-9a-f]{40}|[0-9a-f]{64}) (\S+)", line)
            if not m:
                return None
            out[m.group(2).decode("utf-8", "replace")] = m.group(1).decode()
        return out if at == len(body) and out else None

    def calls_left(self) -> int | None:
        """The API calls GitHub still gives this address in this hour, or None when it does not say.
        Asking is free: it is not counted."""
        try:
            r = self.http.get("https://api.github.com/rate_limit", {"Accept": "application/vnd.github+json"})
            left = r.json()["resources"]["core"]["remaining"] if r.status == 200 else None
        except (NetError, ValueError, KeyError, TypeError):
            return None
        return left if isinstance(left, int) and not isinstance(left, bool) else None

    def plan(self, repos: list[tuple[str, str]], cache, budget: int, now: float) -> None:
        """Which external repos this build asks GitHub's API about, within BUDGET calls and what
        GitHub has left for this hour (another run may have used it): first the ones with no kept
        answer, then the ones whose tags changed (refs), then the longest unread. The others get
        the last build's answers."""
        cache = cache if isinstance(cache, dict) else {}
        left = self.calls_left()
        if left is not None:
            budget = max(0, min(budget, left - API_RESERVE))
        keys = sorted({f"{o}/{r}" for o, r in repos})
        self.old = {k: cache[k] for k in keys if valid_record(cache.get(k))}
        with ThreadPoolExecutor(WORKERS) as pool:
            states = dict(zip(keys, pool.map(lambda k: ref_state(self.refs(*k.split("/", 1))), keys)))

        def rank(k: str):
            old = self.old.get(k)
            if old is None:
                return (0, 0, k)
            tags, head = states[k]
            if tags is None and old["info"] is None:  # gone, and still not readable: no hurry
                return (2, old["read"], k)
            changed = tags is None or tags != old.get("tags") or (old.get("commits") and head != old.get("head"))
            return (1 if changed else 2, old["read"], k)

        for k in sorted(keys, key=rank):
            old = self.old.get(k) or {}
            cost = 1 if old and old["info"] is None else 2 + len(old.get("commits") or {})
            if cost <= budget:
                budget -= cost
                self.modes[k] = "fresh"
                self.new[k] = {"read": int(now), "tags": states[k][0], "head": states[k][1], "commits": {}}
            else:
                self.modes[k] = "kept" if k in self.old else "skip"

    def answer(self, key: str, what: str, read, commit: str | None = None):
        """One API answer about an external repo: read now and kept for the next builds, or the
        kept one. A repo outside the plan is always read (the bot's checks)."""
        mode = self.modes.get(key)
        if mode is None:
            return read()
        if mode == "skip":
            raise NotRead(f"{key}: not read in this build (GitHub's hourly limit); it is next")
        old = self.old.get(key) or {}
        had = (old.get("commits") or {}) if commit is not None else old
        name = commit if commit is not None else what
        if mode == "kept" and name in had:
            return had[name]
        with self._locks.setdefault(key, threading.Lock()):
            new = self.new.setdefault(key, {**old, "commits": dict(old.get("commits") or {})})
            got = new["commits"] if commit is not None else new
            if name not in got:
                try:
                    got[name] = read()
                except NetError as err:
                    if name not in had:
                        if err.status in (403, 429) or "rate limited" in str(err):
                            raise NotRead(f"{key}: GitHub's hourly limit is used up; it is read in a later build") from None
                        raise
                    got[name] = had[name]  # GitHub did not answer: the last answer stays
                    new["read"] = old["read"]
            return got[name]

    def cache(self) -> dict:
        """The answers to keep for the next build (API_CACHE)."""
        return {k: self.new.get(k) or self.old[k] for k in sorted(self.modes) if k in self.new or k in self.old}

    def repo_info(self, owner: str, repo: str) -> dict | None:
        """{"owner": {login, id}} of a GitHub repo, or None when it is not there."""
        def read():
            info = self.api(f"repos/{owner}/{repo}")
            if info is None:
                return None
            who = info.get("owner") or {}
            return {"owner": {"login": who.get("login", owner), "id": who.get("id")}}
        return self.answer(f"{owner}/{repo}", "info", read)

    def api(self, path: str):
        r = self.http.get("https://api.github.com/" + path.lstrip("/"),
                          {"Accept": "application/vnd.github+json", "X-GitHub-Api-Version": "2022-11-28"})
        if r.status == 404:
            return None
        if r.status != 200:
            raise NetError(f"GitHub API {path}: HTTP {r.status}{why(r)}", status=r.status)
        return r.json()

    def forge(self, path: str):
        """One call of Forgejo's API, with no sign-in: OpenRAC's repositories are public."""
        r = self.http.get(f"{FORGE}/api/v1/{path.lstrip('/')}")
        if r.status == 404:
            return None
        if r.status != 200:
            raise NetError(f"Forgejo API {path}: HTTP {r.status}", status=r.status)
        return r.json()

    def releases(self, owner: str, repo: str) -> list:
        key = f"{owner}/{repo}"
        own = key in OWN_REPOS
        size = FORGE_PAGE if own else 100
        def read() -> list:
            out = []
            for page in range(1, 11):
                if own:
                    batch = self.forge(f"repos/{key}/releases?limit={size}&page={page}") or []
                else:
                    batch = self.api(f"repos/{key}/releases?per_page={size}&page={page}") or []
                out += batch
                if len(batch) < size:
                    break
            return out

        if not own and key in self.modes:
            return self.answer(key, "releases", lambda: slim(read()))
        with self._locks.setdefault(key, threading.Lock()):  # mods of one repo read its releases once
            if key not in self._releases:
                self._releases[key] = read()
            return self._releases[key]

    def release(self, owner: str, repo: str, tag: str) -> dict | None:
        """The release of TAG, or None."""
        path = f"repos/{owner}/{repo}/releases/tags/{urllib.parse.quote(tag, safe='')}"
        return self.forge(path) if f"{owner}/{repo}" in OWN_REPOS else self.api(path)

    def last_commit(self, owner: str, repo: str, path: str) -> dict | None:
        """The newest commit that changed PATH, or None."""
        where = urllib.parse.quote(path)
        if f"{owner}/{repo}" in OWN_REPOS:
            found = self.forge(f"repos/{owner}/{repo}/commits?path={where}&limit=1&stat=false&verification=false&files=false")
            return found[0] if found else None

        def read():
            found = self.api(f"repos/{owner}/{repo}/commits?path={where}&per_page=1")
            c = found[0] if found else None
            return c and {"sha": c["sha"], "commit": {"committer": {"date": c["commit"]["committer"]["date"]}}}
        return self.answer(f"{owner}/{repo}", "commits", read, commit=path)

    def raw(self, owner: str, repo: str, ref: str, path: str, limit: int = MAX_TEXT * 4) -> bytes | None:
        if f"{owner}/{repo}" in OWN_REPOS:
            at = "" if ref == "HEAD" else f"?ref={urllib.parse.quote(ref, safe='')}"
            url = f"{FORGE}/api/v1/repos/{owner}/{repo}/raw/{urllib.parse.quote(path.lstrip('/'))}{at}"
        else:
            url = f"https://raw.githubusercontent.com/{owner}/{repo}/{urllib.parse.quote(ref, safe='')}/" + \
                urllib.parse.quote(path.lstrip("/"))
        r = self.http.get(url, limit=limit)
        if r.status == 404:
            return None
        if r.status != 200:
            raise NetError(f"{url}: HTTP {r.status}")
        return r.body

    def download(self, url: str, limit: int) -> bytes | None:
        r = self.http.get(url, limit=limit)
        if r.status == 404:
            return None
        if r.status != 200:
            raise NetError(f"{url}: HTTP {r.status}")
        return r.body

    def zip_names(self, url: str, size: int) -> list[str]:
        """The file names in a zip's central directory, read with HTTP Range (no full download)."""
        if size < 22:
            raise ReleaseError(f"{url}: too small to be a zip")
        tail_len = min(size, 65536 + 22)
        start = size - tail_len
        r = self.http.get(url, {"Range": f"bytes={start}-{size - 1}"}, limit=max(tail_len, MAX_CD) + 1)
        if r.status == 200 and len(r.body) == size:
            whole, tail = r.body, r.body[start:]
        elif r.status == 206:
            whole, tail = None, r.body
        else:
            raise ReleaseError(f"{url}: HTTP {r.status} for its zip directory")
        i = tail.rfind(b"PK\x05\x06")
        if i < 0 or i + 22 > len(tail):
            raise ReleaseError(f"{url}: no zip directory")
        count, cd_size, cd_off = struct.unpack("<xxxxxxxxxxHII", tail[i:i + 20])[0:3]
        if cd_off == 0xFFFFFFFF or cd_size > MAX_CD:
            return []  # zip64 or a huge directory: no file list
        if whole is not None:
            cd = whole[cd_off:cd_off + cd_size]
        elif cd_off >= start:
            cd = tail[cd_off - start:cd_off - start + cd_size]
        else:
            r = self.http.get(url, {"Range": f"bytes={cd_off}-{cd_off + cd_size - 1}"}, limit=MAX_CD + 1)
            if r.status != 206:
                raise ReleaseError(f"{url}: HTTP {r.status} for its zip directory")
            cd = r.body
        names, p = [], 0
        while p + 46 <= len(cd) and cd[p:p + 4] == b"PK\x01\x02":
            n, m, k = struct.unpack("<HHH", cd[p + 28:p + 34])
            name = cd[p + 46:p + 46 + n].decode("utf-8", "replace")
            if not name.endswith("/") and name not in names:
                names.append(name)
            p += 46 + n + m + k
        return names[:MAX_FILES]


# ------------------------------------------------------------------------------------------------
# Entries: in-repo folders and index/<id>.json
# ------------------------------------------------------------------------------------------------

def is_https(url) -> bool:
    return isinstance(url, str) and url.startswith("https://") and len(url) <= 500 and " " not in url


def check_id(value, what: str) -> str:
    if not isinstance(value, str) or not ID_RE.match(value) or len(value) > MAX_ID:
        raise EntryError(f"{what}: {value!r} is not a valid id (a-z, 0-9 and single hyphens, at most {MAX_ID})")
    return value


def check_listing(d: dict, where: str, extra_keys=frozenset()) -> None:
    """The listing fields (listing.json or an index entry): the fixed lists and the caps."""
    if not isinstance(d, dict):
        raise EntryError(f"{where}: not a JSON object")
    unknown = set(d) - LISTING_KEYS - set(extra_keys)
    if unknown:
        raise EntryError(f"{where}: unknown field(s) {', '.join(sorted(unknown))}")
    if "description" in d and (not isinstance(d["description"], str) or len(d["description"]) > MAX_DESCRIPTION):
        raise EntryError(f"{where}: description must be text of at most {MAX_DESCRIPTION} characters")
    for key, allowed in (("tags", TAGS), ("impact", IMPACT)):
        v = d.get(key, [])
        if not isinstance(v, list):
            raise EntryError(f"{where}: {key} must be a list")
        unknown = [x for x in v if x not in allowed]
        if unknown:
            raise EntryError(
                f"{where}: unknown {key} {', '.join(repr(x) for x in unknown)}. "
                f"{key.capitalize()} must be strictly chosen from: {', '.join(allowed)}"
            )
        if len(set(v)) != len(v):
            raise EntryError(f"{where}: {key} must not contain duplicate values: {', '.join(v)}")
    for key in ("recommends", "suggests", "aliases"):
        v = d.get(key, [])
        if not isinstance(v, list) or len(v) > MAX_ALIASES * 3:
            raise EntryError(f"{where}: {key} must be a list")
        for x in v:
            if key == "aliases":
                if not isinstance(x, str) or not x or len(x) > 64:
                    raise EntryError(f"{where}: aliases must be short names")
            else:
                check_id(x, f"{where}: {key}")
    if len(d.get("aliases", [])) > MAX_ALIASES:
        raise EntryError(f"{where}: at most {MAX_ALIASES} aliases")
    links = d.get("links", {})
    if not isinstance(links, dict) or set(links) - set(LINK_KEYS) or not all(is_https(u) for u in links.values()):
        raise EntryError(f"{where}: links may be {', '.join(LINK_KEYS)}, each an https URL")
    if not isinstance(d.get("featured", False), bool):
        raise EntryError(f"{where}: featured must be true or false")
    if not isinstance(d.get("aiAssisted", False), bool):
        raise EntryError(f"{where}: aiAssisted must be true or false")
    if "readmeFile" in d:
        check_src(d["readmeFile"], f"{where}: readmeFile")
        if not d["readmeFile"].endswith(".md"):
            raise EntryError(f"{where}: readmeFile must be a Markdown file (.md)")
    m = d.get("media", {})
    if not isinstance(m, dict) or set(m) - {"icon", "banner", "screenshots", "videos"}:
        raise EntryError(f"{where}: media may have icon, banner, screenshots, videos")
    for key in ("icon", "banner"):
        if m.get(key) is not None:
            check_src(m[key], f"{where}: media.{key}")
    shots = m.get("screenshots", [])
    if not isinstance(shots, list) or len(shots) > MAX_SCREENSHOTS:
        raise EntryError(f"{where}: at most {MAX_SCREENSHOTS} screenshots")
    for s in shots:
        if not isinstance(s, dict) or set(s) - {"src", "caption"}:
            raise EntryError(f"{where}: a screenshot is {{src, caption}}")
        check_src(s.get("src"), f"{where}: screenshot")
        check_caption(s.get("caption", ""), where)
    videos = m.get("videos", [])
    if not isinstance(videos, list) or len(videos) > MAX_VIDEOS:
        raise EntryError(f"{where}: at most {MAX_VIDEOS} videos")
    for v in videos:
        if not isinstance(v, dict) or set(v) - {"youtube", "caption"}:
            raise EntryError(f"{where}: a video is {{youtube, caption}}")
        try:
            media.youtube_id(v.get("youtube", ""))
        except media.MediaError as e:
            raise EntryError(f"{where}: {e}") from None
        check_caption(v.get("caption", ""), where)


def check_src(src, where: str) -> None:
    if not isinstance(src, str) or not src or src.startswith("/") or "\\" in src or ".." in src.split("/") \
            or "://" in src or len(src) > 200:
        raise EntryError(f"{where}: {src!r} must be a path inside the mod's folder")


def readme_file_ok(src) -> bool:
    try:
        check_src(src, "readmeFile")
    except EntryError:
        return False
    return src.endswith(".md")


def check_caption(c, where: str) -> None:
    if not isinstance(c, str) or len(c) > MAX_CAPTION:
        raise EntryError(f"{where}: a caption is text of at most {MAX_CAPTION} characters")


def read_json(path: Path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        raise EntryError(f"{path.name}: {e}") from None


def load_entries(root: Path, extra: Path | None = None) -> tuple[list[dict], list[str]]:
    """Every entry, with the errors of the broken ones."""
    entries, errors = [], []
    folders = sorted(p for p in root.iterdir() if p.is_dir() and (p / "openrac-mod.json").is_file())
    listed = root / "openrac-mods.json"
    if listed.is_file():
        names = set(read_json(listed).get("mods", []))
        folders = [p for p in folders if p.name in names]
    for folder in folders:
        try:
            manifest = read_json(folder / "openrac-mod.json")
            mid = check_id(manifest.get("id"), f"{folder.name}/openrac-mod.json")
            listing = read_json(folder / "listing.json") if (folder / "listing.json").is_file() else {}
            check_listing(listing, f"{folder.name}/listing.json")
            if listing.get("id", mid) != mid:
                raise EntryError(f"{folder.name}/listing.json: id {listing['id']!r} is not the manifest's {mid!r}")
            entries.append({"id": mid, "repo": SOURCE, "path": folder.name, "local": folder, "listing": listing,
                            "manifest": manifest, "where": f"{folder.name}/"})
        except EntryError as e:
            errors.append(str(e))
    files = sorted((root / "index").glob("*.json")) if (root / "index").is_dir() else []
    files = [f for f in files if f.name not in INDEX_FILES]
    if extra is not None:
        files = [f for f in files if f.stem != extra.stem] + [extra]
    for f in files:
        try:
            d = read_json(f)
            where = f"index/{f.name}"
            check_listing(d, where, ENTRY_KEYS - LISTING_KEYS)
            mid = check_id(d.get("id"), where)
            if f.stem != mid:
                raise EntryError(f"{where}: the file is named {f.stem}.json but its id is {mid!r}")
            if d.get("repo") == OLD_SOURCE:
                d["repo"] = SOURCE
            if d.get("repo") != SOURCE and not REPO_RE.match(d.get("repo") or ""):
                raise EntryError(f"{where}: repo must be https://github.com/<owner>/<repo>")
            path = d.get("path", "")
            if not isinstance(path, str) or path.startswith("/") or ".." in path.split("/"):
                raise EntryError(f"{where}: path must be a folder inside the repo ('' for its top)")
            if d.get("type", "pack" if "versions" in d else None) == "pack":
                check_pack(d, where)
            listing = {k: v for k, v in d.items() if k in LISTING_KEYS}
            entries.append({"id": mid, "repo": d["repo"], "path": path.strip("/"), "local": None,
                            "listing": listing, "entry": d, "where": where})
        except EntryError as e:
            errors.append(str(e))
    seen: dict[str, str] = {}
    unique = []
    for e in entries:
        if e["id"] in seen:
            errors.append(f"{e['where']}: id {e['id']!r} is already used by {seen[e['id']]}")
        else:
            seen[e["id"]] = e["where"]
            unique.append(e)
    return unique, errors


def check_pack(d: dict, where: str) -> None:
    try:
        _check_pack(d, where)
    except ReleaseError as e:
        raise EntryError(str(e)) from None


def _check_pack(d: dict, where: str) -> None:
    for key in ("name", "author", "description"):
        if not isinstance(d.get(key), str) or not d[key]:
            raise EntryError(f"{where}: a pack needs {key}")
    if "readmeFile" in d:
        raise EntryError(f"{where}: a pack's page is its readme text, not a readmeFile")
    if len(d["description"]) > MAX_DESCRIPTION:
        raise EntryError(f"{where}: description over {MAX_DESCRIPTION} characters")
    vs = d.get("versions")
    if not isinstance(vs, list) or not vs:
        raise EntryError(f"{where}: a pack needs versions: [{{version, released, requires}}]")
    for v in vs:
        if not isinstance(v, dict) or not SEMVER_RE.match(str(v.get("version"))):
            raise EntryError(f"{where}: a pack version needs a semver version")
        if not norm_time(v.get("released")):
            raise EntryError(f"{where}: pack {v.get('version')} needs released (ISO time)")
        reqs(v.get("requires", []), where, pack=True)


def reqs(value, where: str, pack: bool = False) -> list[dict]:
    """A requires list. A pack's items may also give the mod's settings values (`settings`); a
    manifest's never do."""
    if not isinstance(value, list):
        raise ReleaseError(f"{where}: requires must be a list")
    out = []
    for r in value:
        if not isinstance(r, dict):
            raise ReleaseError(f"{where}: requires item must be {{id, version}}")
        item = {"id": check_id(r.get("id"), f"{where}: requires")}
        if r.get("version") is not None:
            if not isinstance(r["version"], str) or not CONSTRAINT_RE.match(r["version"]):
                raise ReleaseError(f"{where}: requires {item['id']}: version must be >=X.Y.Z or =X.Y.Z")
            item["version"] = r["version"]
        if pack and r.get("settings"):
            item["settings"] = setting_values(r["settings"], f"{where}: requires {item['id']}")
        out.append(item)
    if pack and len({r["id"] for r in out}) != len(out):
        raise ReleaseError(f"{where}: requires names a mod twice")
    return out


def setting_values(value, where: str) -> dict:
    """A pack's values for one mod's settings: {key: bool, number or text}."""
    if not isinstance(value, dict) or len(value) > MAX_SETTINGS:
        raise ReleaseError(f"{where}: settings must be {{key: value}}, at most {MAX_SETTINGS}")
    for key, v in value.items():
        if not SETTING_KEY_RE.match(key):
            raise ReleaseError(f"{where}: setting {key!r}: keys are [a-z0-9_]+")
        if isinstance(v, float) and not math.isfinite(v):
            raise ReleaseError(f"{where}: setting {key}: not a finite number")
        if not isinstance(v, (bool, int, float, str)) or (isinstance(v, str) and len(v) > MAX_SETTING_TEXT):
            raise ReleaseError(f"{where}: setting {key}: a value is true/false, a number or text "
                               f"of at most {MAX_SETTING_TEXT} characters")
    return dict(value)


def setting_problem(spec, value) -> str | None:
    """Why a mod's setting (a manifest `settings` item) does not take `value`, or None: the
    launcher's rule (plugins.rs check_value)."""
    if not isinstance(spec, dict):
        return "the manifest's setting is malformed"
    kind = spec.get("type")
    number = isinstance(value, (int, float)) and not isinstance(value, bool)
    lo, hi = spec.get("min"), spec.get("max")
    in_range = number and (not isinstance(lo, (int, float)) or value >= lo) and (
        not isinstance(hi, (int, float)) or value <= hi)
    if kind == "bool":
        ok = isinstance(value, bool)
    elif kind == "int":
        ok = isinstance(value, int) and in_range
    elif kind == "float":
        ok = in_range
    elif kind == "choice":
        choices = [c.get("value") for c in spec.get("choices", []) if isinstance(c, dict)]
        ok = isinstance(value, str) and value in choices
    elif kind == "string":
        most = spec.get("maxLength", spec.get("max_length"))
        ok = isinstance(value, str) and (not isinstance(most, int) or len(value) <= most)
    elif kind == "keybind":
        ok = isinstance(value, str)
    else:
        return f"the manifest's setting has an unknown type {kind!r}"
    return None if ok else f"{json.dumps(value)} is not a value of this {kind} setting"


# ------------------------------------------------------------------------------------------------
# One mod from its releases
# ------------------------------------------------------------------------------------------------

def parse_sums(text: bytes) -> dict[str, str]:
    out = {}
    for line in text.decode("utf-8", "replace").splitlines():
        m = re.match(r"^([0-9a-fA-F]{64})\s+\*?(.+?)\s*$", line)
        if m:
            out[m.group(2)] = m.group(1).lower()
    return out


def owner_repo(url: str) -> tuple[str, str]:
    owner, repo = url.rsplit("/", 2)[1:]
    return owner, repo


def join(path: str, name: str) -> str:
    return f"{path}/{name}" if path else name


def manifest_fields(m: dict, where: str) -> dict:
    """The version fields from an openrac-mod.json (a broken one is a ReleaseError)."""
    if not isinstance(m, dict):
        raise ReleaseError(f"{where}: openrac-mod.json is not an object")
    version = m.get("version")
    if not isinstance(version, str) or not SEMVER_RE.match(version):
        raise ReleaseError(f"{where}: version {version!r} is not MAJOR.MINOR.PATCH[-suffix]")
    kind = "data" if m.get("format") == 1 else m.get("type", "native")
    if kind not in ("native", "script", "data", "map"):
        raise ReleaseError(f"{where}: type {kind!r} is not native, script or map")
    api = None
    if kind not in ("data", "map"):
        api = m.get("api")
        if not isinstance(api, str) or not API_RE.match(api):
            raise ReleaseError(f"{where}: api {api!r} is not MAJOR.MINOR")
    games = m.get("games", {"rac1": ["pal", "ntsc"]})
    if not isinstance(games, dict) or not games or not all(
            isinstance(k, str) and isinstance(v, list) and all(isinstance(x, str) for x in v) for k, v in games.items()):
        raise ReleaseError(f"{where}: games must be {{game: [discs]}}")
    conflicts = []
    if not isinstance(m.get("conflicts", []) or [], list):
        raise ReleaseError(f"{where}: conflicts must be a list")
    for c in m.get("conflicts", []) or []:
        if not isinstance(c, dict):
            raise ReleaseError(f"{where}: conflicts item must be {{id, reason}}")
        try:
            item = {"id": check_id(c.get("id"), f"{where}: conflicts")}
        except EntryError as e:
            raise ReleaseError(str(e)) from None
        if isinstance(c.get("reason"), str) and c["reason"]:
            item["reason"] = c["reason"][:200]
        conflicts.append(item)
    hooks = m.get("hooks", []) or []
    if not isinstance(hooks, list) or not all(isinstance(h, str) for h in hooks):
        raise ReleaseError(f"{where}: hooks must be a list of ids")
    try:
        requires = reqs(m.get("requires", []) or [], where)
    except EntryError as e:
        raise ReleaseError(str(e)) from None
    if kind == "map":
        check_map_manifest(games, requires, hooks, where)
    return {"version": version, "type": kind, "api": api, "games": games, "requires": requires,
            "conflicts": conflicts, "hooks": hooks}


def check_map_manifest(games: dict, requires: list, hooks: list, where: str) -> None:
    """A map's openrac-mod.json: one game, discs the map can be for, and nothing the launcher would run."""
    if len(games) > 1:
        raise ReleaseError(f"{where}: a map is for one game")
    for game, discs in games.items():
        known = map_check.GAMES.get(game)
        if known is None:
            raise ReleaseError(f"{where}: maps are for {', '.join(map_check.GAMES)} only, not {game}")
        if not discs or any(d not in known for d in discs):
            raise ReleaseError(f"{where}: a map's discs are some of {', '.join(known)}")
    if requires or hooks:
        raise ReleaseError(f"{where}: a map needs no other mods and no hooks")


def map_assets(mid: str, f: dict, tag: str, assets: dict, sums: dict, gh: GitHub, checked: dict | None) -> dict:
    """A map release's files, {disc: {asset, sha256, size, mapId}}: one per disc, or "online" alone
    for a map that game servers hand out (map_check.file_keys). Each needs a hash,
    and is downloaded and checked (tools/map_check.py) unless `checked` (the last index's) has it
    already. mapId is the id in its map.json, which names the player's pack; an online map has none
    and takes the mod's."""
    out = {}
    for disc in map_check.file_keys(f["games"]):
        name = map_check.asset_name(mid, f["version"], disc)
        a = assets.get(name)
        if a is None:
            continue
        digest = (a.get("digest") or "").lower().removeprefix("sha256:")
        digest = digest if HEX64.match(digest) else None
        listed = sums.get(name)
        if digest and listed and digest != listed:
            raise ReleaseError(f"{tag}: {name}'s SHA256SUMS line differs from the uploaded file")
        sha = digest or listed
        if sha is None:
            raise ReleaseError(f"{tag}: {name} has no digest and no line in SHA256SUMS")
        size = int(a.get("size", 0))
        if size > map_check.MAX_DOWNLOAD:
            raise ReleaseError(f"{tag}: {name} is over {map_check.MAX_DOWNLOAD >> 20} MiB")
        record = {"asset": name, "sha256": sha, "size": size}
        before = (checked or {}).get(disc) or {}
        if {k: before.get(k) for k in record} == record and isinstance(before.get("mapId"), str):
            record["mapId"] = before["mapId"]
        else:
            data = gh.download(a["browser_download_url"], map_check.MAX_DOWNLOAD)
            if data is None:
                raise ReleaseError(f"{tag}: {name} cannot be downloaded")
            if hashlib.sha256(data).hexdigest() != sha:
                raise ReleaseError(f"{tag}: {name} is not the file its hash names")
            try:
                doc = map_check.check(data, disc)
            except map_check.MapError as e:
                raise ReleaseError(f"{tag}: {name}: {e}") from None
            record["size"] = len(data)
            record["mapId"] = doc.get("id", mid)
        out[disc] = record
    if len({r["mapId"] for r in out.values()}) > 1:
        raise ReleaseError(f"{tag}: the discs' files are different maps: export each from the same project")
    if not out:
        discs = ", ".join(map_check.file_keys(f["games"]))
        raise ReleaseError(f"{tag}: no {map_check.asset_name(mid, f['version'], '<disc>')} file (discs: {discs})")
    return out


def build_version(entry: dict, rel: dict, gh: GitHub, by_id_tag: bool,
                  checked_maps: dict | None = None) -> tuple[dict, dict] | None:
    """One release as a Version, with the archives' download counts. None: not this mod's release.
    `checked_maps`: a map version's files as the last index listed them (not downloaded again)."""
    mid, tag = entry["id"], rel["tag_name"]
    owner, repo = owner_repo(entry["repo"])
    raw = gh.raw(owner, repo, tag, join(entry["path"], "openrac-mod.json"))
    if raw is None:
        if by_id_tag:
            raise ReleaseError(f"{tag}: no {join(entry['path'], 'openrac-mod.json')} at the tag")
        return None
    try:
        manifest = json.loads(raw)
    except ValueError as e:
        raise ReleaseError(f"{tag}: openrac-mod.json: {e}") from None
    if not isinstance(manifest, dict):
        raise ReleaseError(f"{tag}: openrac-mod.json is not an object")
    if manifest.get("id") != mid:
        if by_id_tag:
            raise ReleaseError(f"{tag}: the manifest's id is {manifest.get('id')!r}, not {mid!r}")
        return None
    f = manifest_fields(manifest, tag)
    ver = f["version"]
    if by_id_tag and tag != f"{mid}-v{ver}":
        raise ReleaseError(f"{tag}: the manifest says version {ver}")
    assets = {a["name"]: a for a in rel.get("assets", []) if a.get("state", "uploaded") == "uploaded"}
    sums = {}
    if "SHA256SUMS" in assets:
        text = gh.download(assets["SHA256SUMS"]["browser_download_url"], MAX_SUMS)
        sums = parse_sums(text or b"")
    platforms = {}
    maps = map_assets(mid, f, tag, assets, sums, gh, checked_maps) if f["type"] == "map" else None
    if f["type"] == "native":
        names = [(p, f"{mid}-{ver}-{p}.zip") for p in PLATFORMS]
    elif maps is not None:
        names = []
    else:
        names = [("any", f"{mid}-{ver}.zip")]
    for plat, name in names:
        a = assets.get(name)
        if a is None:
            continue
        # GitHub's hash of the upload; older uploads and Forgejo's have none, and need a SHA256SUMS line.
        digest = (a.get("digest") or "").lower().removeprefix("sha256:")
        digest = digest if HEX64.match(digest) else None
        listed = sums.get(name)
        if digest and listed and digest != listed:
            raise ReleaseError(f"{tag}: {name}'s SHA256SUMS line differs from the uploaded file")
        sha = digest or listed
        if sha is None:
            if f["type"] == "native":
                raise ReleaseError(f"{tag}: {name} has no digest and no line in SHA256SUMS")
            continue  # a script mod without hashes is read from the repo at its tag
        platforms[plat] = {"asset": name, "sha256": sha, "size": int(a.get("size", 0))}
    if f["type"] == "native" and not platforms:
        raise ReleaseError(f"{tag}: no {mid}-{ver}-<platform>.zip archive")
    files: list[str] = []
    merged = assets.get(f"{mid}-{ver}.zip")
    sources = [merged] if merged else [assets[p["asset"]] for p in platforms.values()]
    for a in sources:
        for n in gh.zip_names(a["browser_download_url"], int(a.get("size", 0))):
            if n not in files:
                files.append(n)
    files = files[:MAX_FILES]
    mine = [a for n, a in assets.items() if n != "SHA256SUMS" and (by_id_tag or n.startswith(f"{mid}-{ver}"))]
    counts = {"downloads": sum(int(a.get("download_count", 0)) for a in mine)}
    games = f["games"]
    if maps is not None and map_check.ONLINE not in maps:  # the discs it has a file for
        games = {g: [d for d in ds if d in maps] for g, ds in games.items()}
    version = {
        "version": ver,
        "api": f["api"],
        "games": games,
        "requires": f["requires"],
        "conflicts": f["conflicts"],
        "hooks": f["hooks"],
        "tag": tag,
        "released": norm_time(rel.get("published_at") or rel.get("created_at")),
        "prerelease": bool(rel.get("prerelease")) or "-" in ver,
        "changelog": clip(rel.get("body") or ""),
        "size": max((p["size"] for p in [*platforms.values(), *(maps or {}).values()]), default=0),
        "files": files,
        "platforms": platforms,
        **({"maps": maps} if maps is not None else {}),
    }
    return version, {"type": f["type"], **counts}


def clip(text: str, limit: int = MAX_TEXT) -> str:
    b = text.replace("\r\n", "\n").encode("utf-8")
    return b[:limit].decode("utf-8", "ignore") if len(b) > limit else text.replace("\r\n", "\n")


def short_description(text: str) -> str:
    text = " ".join(str(text or "").split())
    if len(text) <= MAX_DESCRIPTION:
        return text
    cut = text[:MAX_DESCRIPTION - 1]
    for stop in (". ", "; ", ": "):
        i = cut.rfind(stop)
        if i > MAX_DESCRIPTION // 2:
            return cut[:i + 1]
    return cut[:cut.rfind(" ")].rstrip(",;:") + "…"


def archive_hashes(v: dict) -> dict:
    """{platform: sha256} of a version's archives: what a review approves."""
    return {p: a["sha256"] for p, a in v["platforms"].items()}


def approval(approved: list, version: str) -> str | dict | None:
    """The approved.json item of `version`: a dict with the reviewed hashes, or (older approvals)
    the bare version string."""
    return next((a for a in approved if (a["version"] if isinstance(a, dict) else a) == version), None)


def published_before(prev: dict | None, version: str) -> dict | None:
    """The newest version players have now, older than `version`, with native archives: its tag and
    archives, which the review issue's scan compares against (tools/binary_scan.py)."""
    older = [v for v in (prev or {}).get("versions", [])
             if v.get("platforms") and v.get("tag") and semver_key(v["version"]) < semver_key(version)]
    if not older:
        return None
    v = max(older, key=lambda v: semver_key(v["version"]))
    return {"version": v["version"], "tag": v["tag"], "platforms": v["platforms"]}


def held(entry: dict, v: dict, kind: str, hold: dict | None) -> str | None:
    """Why a new version waits (cool-down for external native mods), or None to publish it."""
    if hold is None or entry["local"] is not None or kind != "native":
        return None
    ok = approval(hold["approved"].get(entry["id"], []), v["version"])
    if ok is None:
        return "waits for a maintainer's review (index/approved.json)"
    if isinstance(ok, dict) and ok["sha256"] != archive_hashes(v):
        return "has archives that differ from the reviewed ones (index/approved.json)"
    released = dt.datetime.fromisoformat(v["released"].replace("Z", "+00:00")).timestamp() if v["released"] else 0
    if hold["now"] - released < COOL_DOWN:
        return "is less than 1 h old"
    return None


def scan_release(repo: str, tag: str, platforms: dict, http) -> dict | None:
    """binary_scan's view of a release's archives (all platforms together), each checked against
    its SHA-256 first; None when one cannot be downloaded."""
    merged = {"libraries": {}, "urls": set(), "ips": set(), "telling": set(), "problems": []}
    for plat, a in sorted(platforms.items()):
        r = http.get(f"{repo}/releases/download/{tag}/{a['asset']}", limit=SCAN_LIMIT)
        if r.status != 200 or hashlib.sha256(r.body).hexdigest() != a["sha256"]:
            return None
        one = binary_scan.scan_archive(r.body)
        merged["libraries"].update({f"{plat}: {k}": v for k, v in one["libraries"].items()})
        for key in ("urls", "ips", "telling"):
            merged[key] |= one[key]
        merged["problems"] += [f"{plat}: {p}" for p in one["problems"]]
    return merged


def version_scan(entry: dict, v: dict, gh: GitHub, hold: dict) -> tuple[list[str], list[str]] | None:
    """(labels, dangerous findings) of a native version's archives: from the last build's
    held.json when the archives are the same, else scanned now. None: not scanned in this run."""
    key = f"{entry['id']}@{v['tag']}"
    hashes = archive_hashes(v)
    cached = hold["cache"].get(key)
    if isinstance(cached, dict) and cached.get("sha256") == hashes:
        return list(cached.get("labels", [])), list(cached.get("danger", []))
    if any(a["size"] > SCAN_LIMIT for a in v["platforms"].values()):
        # Never downloaded, so it would wait "not scanned yet" forever: held for a person instead.
        hold["cache"][key] = {"sha256": hashes, "labels": [], "danger": [TOO_BIG]}
        return [], [TOO_BIG]
    with SCAN_BUDGET:
        if hold["scans"] <= 0:
            return None
        hold["scans"] -= 1
    try:
        found = scan_release(entry["repo"], v["tag"], v["platforms"], gh.http)
    except (NetError, OSError, ValueError):
        found = None
    if found is None:
        return None
    labels, danger = trust.findings(found)
    hold["cache"][key] = {"sha256": hashes, "labels": labels, "danger": danger}
    return labels, danger


SCAN_BUDGET = threading.Lock()  # mods are built at once (WORKERS)


def attested(entry: dict, v: dict, gh: GitHub) -> str | None:
    """"ci" when GitHub's build attestation of the version's first archive says a workflow of the
    mod's repo built it from its tag, "hand" when not, None when GitHub did not answer."""
    if entry["local"] is not None:
        return "ci"
    if not v.get("platforms"):
        return None
    owner, repo = owner_repo(entry["repo"])
    sha = next(iter(sorted(v["platforms"].items())))[1]["sha256"]
    try:
        att = gh.api(f"repos/{owner}/{repo}/attestations/sha256:{sha}")
    except NetError:
        return None
    return "ci" if trust.built_by_ci(att, entry["repo"], v["tag"]) else "hand"


def gate(entry: dict, v: dict, kind: str, hold: dict | None, gh: GitHub) -> str | None:
    """Why a new version is not published in this run, or None. With index/policy.json review
    "scan": an external native version waits 1 h, every native version is scanned, and a
    dangerous finding not in index/cleared.json holds it for a maintainer (v["danger"])."""
    if hold is None:
        return None
    if hold["policy"]["review"] == "approve":
        return held(entry, v, kind, hold)
    if kind != "native" or not v.get("platforms"):
        return None
    if entry["local"] is None:
        released = dt.datetime.fromisoformat(v["released"].replace("Z", "+00:00")).timestamp() if v["released"] else 0
        if hold["now"] - released < COOL_DOWN:
            return "is less than 1 h old"
        if hold["policy"]["provenanceRequired"]:
            v["built"] = attested(entry, v, gh)
            if v["built"] != "ci":
                return "was not built by a workflow of its repo from its tag (build provenance)"
    got = version_scan(entry, v, gh, hold)
    if got is None:
        return "is not scanned yet"
    labels, danger = got
    v["scan"] = {"labels": labels, "new": []}
    left = [] if entry["local"] is not None else trust.not_cleared(danger, entry["id"], hold["lists"])
    if left:
        v["danger"] = left
        return "is held for review: the scan found " + ", ".join(left)
    return None


def author_files(entry: dict, gh: GitHub, log) -> None:
    """The listing fields (openrac-listing.json) and pulled versions (openrac-revoked.json) the
    author keeps in their repo, read at its default branch. A broken file is skipped with a warning."""
    owner, repo = owner_repo(entry["repo"])
    mid, where = entry["id"], f"{entry['repo']}: "
    try:
        raw = gh.raw(owner, repo, "HEAD", join(entry["path"], AUTHOR_LISTING))
        if raw is not None:
            d = json.loads(raw)
            check_listing(d, where + AUTHOR_LISTING)
            if d.get("id", mid) != mid or "featured" in d:
                raise EntryError(f"{where}{AUTHOR_LISTING}: id must be {mid!r}; featured is not the author's to set")
            entry["listing"] = {**entry["listing"], **{k: x for k, x in d.items() if k != "id"}}
    except (EntryError, ValueError, NetError) as err:
        log(f"{mid}: {AUTHOR_LISTING} skipped: {err}")
    try:
        raw = gh.raw(owner, repo, "HEAD", join(entry["path"], AUTHOR_REVOKED))
        if raw is not None:
            d = json.loads(raw)
            out = []
            for r in d if isinstance(d, list) else [None]:
                vs = r.get("versions") if isinstance(r, dict) else None
                if not isinstance(vs, list) or not vs or not all(isinstance(x, str) and (x == "*" or SEMVER_RE.match(x))
                                                                 for x in vs):
                    raise EntryError(f"{where}{AUTHOR_REVOKED}: each item is {{versions: [semver or \"*\"], reason}}")
                reason = str(r.get("reason") or "pulled by the author")
                out.append({"id": mid, "versions": list(vs), "reason": ("By the author: " + reason)[:MAX_DESCRIPTION]})
            entry["author_revoked"] = out
    except (EntryError, ValueError, NetError) as err:
        log(f"{mid}: {AUTHOR_REVOKED} skipped: {err}")


def version_is_revoked(mid: str, version: str, revoked: list[dict]) -> bool:
    return any(
        r["id"] == mid
        and ("*" in r["versions"] or version in r["versions"])
        for r in revoked
    )


def build_mod(entry: dict, gh: GitHub, prev: dict | None, log, hold: dict | None = None, revoked: list[dict] | None = None) -> tuple[dict | None, int]:
    """The Mod of one entry (None when it has no usable version yet), and its download total. With
    `hold`, new versions of external native mods wait for review and 1 h."""
    mid = entry["id"]
    owner, repo = owner_repo(entry["repo"])
    revocations = list(revoked or [])
    e = entry.get("entry", {})
    lists = (hold or {}).get("lists")
    if e.get("type") == "pack" or ("versions" in e and "type" not in e):
        entry["trust"] = trust.label(mid, entry["local"] is not None or entry["repo"] == SOURCE, {"login": owner},
                                     lists) if lists else None
        return build_pack(entry), pack_downloads(gh, mid, prev)
    if entry["local"] is None and lists is not None:
        info = gh.repo_info(owner, repo)
        if info is None:
            raise RepoGone(f"{entry['where']}: {entry['repo']} is not found (deleted or private)")
        entry["owner"] = dict(info["owner"])
        author_files(entry, gh, log)
    if lists is not None:
        entry["trust"] = trust.label(mid, entry["local"] is not None or entry["repo"] == SOURCE, entry.get("owner"), lists)
    head = entry.get("manifest")
    broken = EntryError if entry["local"] is not None else HeadError
    if head is None:
        raw = gh.raw(owner, repo, "HEAD", join(entry["path"], "openrac-mod.json"))
        if raw is None:
            raise broken(f"{entry['where']}: no {join(entry['path'], 'openrac-mod.json')} in {entry['repo']}")
        try:
            head = json.loads(raw)
        except ValueError as err:
            raise broken(f"{entry['where']}: openrac-mod.json: {err}") from None
    if not isinstance(head, dict):
        raise broken(f"{entry['where']}: openrac-mod.json is not an object")
    if head.get("id") != mid:
        raise broken(f"{entry['where']}: the manifest's id is {head.get('id')!r}, not {mid!r}")
    entry["manifest"] = head  # its settings check the packs' values (check_pack_settings)
    try:
        head_f = manifest_fields(head, entry["where"])
    except ReleaseError as err:
        raise broken(str(err)) from None
    prev_versions = {v["tag"]: v for v in (prev or {}).get("versions", []) if v.get("tag")}
    versions, downloads = [], 0
    kinds: dict[str, str] = {}  # each release's type; a version kept from the last index has the mod's
    id_tag = re.compile(rf"^{re.escape(mid)}-v({SEMVER})$")
    for rel in gh.releases(owner, repo):
        tag = rel.get("tag_name", "")
        if rel.get("draft") or tag == INDEX_TAG:
            continue
        by_id = bool(id_tag.match(tag))
        if not by_id and not re.match(rf"^v{SEMVER}$", tag):
            continue
        if by_id:  # every archive of the mod's own release counts, even a broken one
            downloads += sum(int(a.get("download_count", 0)) for a in rel.get("assets", []) if a["name"] != "SHA256SUMS")
        try:
            built = build_version(entry, rel, gh, by_id, (prev_versions.get(tag) or {}).get("maps"))
        except (ReleaseError, EntryError, NetError) as err:
            old = prev_versions.get(tag)
            log(f"{mid}: skipped {tag}: {err}" + ("; kept the last good one" if old else ""))
            if old and not version_is_revoked(mid, old["version"], revocations):
                versions.append(old)
            continue
        if built is None:
            continue
        v, info = built
        if not by_id:
            downloads += info["downloads"]
        if version_is_revoked(mid, v["version"], revocations):
            log(f"{mid}: skipped revoked version {v['version']}")
            continue
        old = prev_versions.get(tag)
        kinds[tag] = info["type"]
        if old and entry["repo"] == SOURCE:
            # The date first listed stays: a release copied from GitHub to Forgejo has the copy's date.
            v["released"] = old["released"]
        if old and entry["local"] is None and (old.get("platforms"), old.get("maps")) != (v["platforms"], v.get("maps")):
            # External archives swapped after they were indexed: keep the hashes first seen.
            log(f"{mid}: {tag}'s archives changed after they were indexed; kept the first ones")
            v = old
        why = None if old else gate(entry, v, info["type"], hold, gh)
        if why:
            log(f"{mid}: {v['version']} not published yet: it {why}")
            item = {"id": mid, "name": head.get("name", mid), "repo": entry["repo"],
                    "version": v["version"], "tag": tag, "released": v["released"],
                    "changelog": v["changelog"], "platforms": v["platforms"],
                    "changed": approval(hold["approved"].get(mid, []), v["version"]) is not None,
                    "previous": published_before(prev, v["version"])}
            if v.get("danger"):
                item["findings"] = v["danger"]
                entry["held"] = {"version": v["version"], "reasons": v["danger"]}
            hold["review"].append(item)
            continue
        versions.append(v)
    if not versions and head_f["type"] == "script":
        c = gh.last_commit(owner, repo, entry["path"])
        if c:
            kinds[c["sha"]] = "script"
            versions.append({
                "version": head_f["version"], "api": head_f["api"], "games": head_f["games"],
                "requires": head_f["requires"], "conflicts": head_f["conflicts"], "hooks": head_f["hooks"],
                "tag": c["sha"], "released": norm_time(c["commit"]["committer"]["date"]),
                "prerelease": "-" in head_f["version"], "changelog": "", "size": 0, "files": [], "platforms": {}})
    seen, unique = set(), []
    for v in sorted(versions, key=lambda v: (semver_key(v["version"]), v["released"]), reverse=True):
        if v["version"] not in seen:
            seen.add(v["version"])
            unique.append(v)
    if not unique:
        log(f"{mid}: no release yet; not listed")
        return None, downloads
    # The record's type is the newest version's: a mod that changed type (native to data, say) lists only
    # the versions of that type, or the index would have a data version with an api.
    kind = kinds.get(unique[0]["tag"], (prev or {}).get("type", head_f["type"]))
    other = [v["version"] for v in unique if kinds.get(v["tag"], (prev or {}).get("type", kind)) != kind]
    if other:
        log(f"{mid}: skipped {', '.join(other)}: not {kind} like the newest version")
        unique = [v for v in unique if v["version"] not in other]
    if hold is not None and kind == "native" and unique[0].get("platforms"):
        top = unique[0]
        if "scan" not in top:  # published before every version was scanned: its labels, once
            got = version_scan(entry, top, gh, hold)
            if got is not None:
                top["scan"] = {"labels": got[0], "new": []}
        built = attested(entry, top, gh)  # checked every hour: an attestation can come or go
        if built is not None:
            top["built"] = built
    for i, v in enumerate(unique):  # what a version can do that the one before it could not
        before = unique[i + 1].get("scan") if i + 1 < len(unique) else None
        if v.get("scan") is not None and before is not None:
            v["scan"]["new"] = [x for x in v["scan"]["labels"] if x not in before.get("labels", [])]
    readme_ref = unique[0]["tag"] or "HEAD"
    # The listing's readmeFile, if any, is the page; README.md when it names nothing or is not there.
    # The record names the file the text came from, so the page can resolve its relative links.
    default = join(entry["path"], "README.md")
    page_file = entry["listing"].get("readmeFile", "README.md")
    page = join(entry["path"], page_file)
    readme = gh.raw(owner, repo, readme_ref, page, limit=MAX_TEXT * 4)
    if readme is None and page != default:
        log(f"{mid}: no {page} at {readme_ref}; the page shows README.md")
        page_file = "README.md"
        readme = gh.raw(owner, repo, readme_ref, default, limit=MAX_TEXT * 4)
    text = clip((readme or b"").decode("utf-8", "replace"))
    return mod_record(entry, head, kind, unique, text, page_file), downloads


def pack_file(mid: str, version: str) -> str:
    """A pack version's own small file on the index release. The launcher reads it when it installs the
    pack, so its download count is the pack's, like a mod's archive."""
    return f"pack-{mid}-{version}.json"


def pack_downloads(gh: GitHub, mid: str, prev: dict | None) -> int:
    """How often the pack's files were downloaded; the last count when GitHub does not answer."""
    try:
        assets = [a for r in gh.releases(*owner_repo(SOURCE)) if r.get("tag_name") == INDEX_TAG
                  for a in r.get("assets", [])]
    except NetError:
        return int((prev or {}).get("downloads", 0))
    name = re.compile(rf"^pack-{re.escape(mid)}-({SEMVER})\.json$")
    return sum(int(a.get("download_count", 0)) for a in assets if name.match(a.get("name", "")))


def build_pack(entry: dict) -> dict:
    e = entry["entry"]
    games = e.get("games", {"rac1": ["pal", "ntsc"]})
    versions = []
    for v in e["versions"]:
        versions.append({
            "version": v["version"], "api": None, "games": games,
            "requires": reqs(v.get("requires", []), entry["where"], pack=True),
            "conflicts": [], "hooks": [], "tag": "", "released": norm_time(v["released"]),
            "prerelease": "-" in v["version"], "changelog": clip(v.get("changelog", "")), "size": 0, "files": [],
            "platforms": {}})
    versions.sort(key=lambda v: semver_key(v["version"]), reverse=True)
    head = {k: e[k] for k in ("name", "author", "description", "license", "homepage") if k in e}
    return mod_record(entry, head, "pack", versions, clip(e.get("readme", "")))


def mod_record(entry: dict, head: dict, kind: str, versions: list[dict], readme: str,
               readme_file: str | None = None) -> dict:
    """The index record. readme_file is the file the readme text was read from, a path from the mod's
    folder; None for a pack, whose readme is its entry's own text."""
    listing = entry["listing"]
    games: dict[str, list[str]] = {}
    for v in versions:
        for g, discs in v["games"].items():
            have = games.setdefault(g, [])
            have += [d for d in discs if d not in have]
    links = dict(listing.get("links", {}))
    links.setdefault("bugs", entry["repo"] + "/issues")
    mod = {
        "id": entry["id"],
        "name": str(head.get("name") or entry["id"])[:100],
        # A manifest may leave its author out: the repository's owner stands in.
        "author": (str(head.get("author") or "").strip() or owner_repo(entry["repo"])[0])[:100],
        "description": listing.get("description") or short_description(head.get("description", "")),
    }
    if isinstance(head.get("license"), str) and head["license"]:
        mod["license"] = head["license"][:64]
    if is_https(head.get("homepage")):
        mod["homepage"] = head["homepage"]
    mod.update({
        "repo": entry["repo"],
        "path": entry["path"],
        "type": kind,
        "games": games,
        "tags": list(listing.get("tags", [])),
        "impact": list(listing.get("impact", [])),
        "aliases": list(listing.get("aliases", [])),
        "links": {k: links[k] for k in LINK_KEYS if k in links},
        "downloads": 0,
        "downloads7d": 0,
        "created": min(v["released"] for v in versions),
        "updated": versions[0]["released"],
        "featured": bool(listing.get("featured", False)),
        **({"trust": entry["trust"]} if entry.get("trust") else {}),
        **({"held": entry["held"]} if entry.get("held") else {}),
        # What the author stated; left out when they have not said, which is not the same as "no".
        **({"aiAssisted": listing["aiAssisted"]} if "aiAssisted" in listing else {}),
        **({"discussion": entry["discussion"]} if entry.get("discussion") else {}),
        "recommends": list(listing.get("recommends", [])),
        "suggests": list(listing.get("suggests", [])),
        "readme": readme,
        **({"readmeFile": readme_file} if readme_file is not None else {}),
        "media": {"icon": None, "banner": None, "screenshots": [], "videos": []},
        "versions": versions,
    })
    return mod


# ------------------------------------------------------------------------------------------------
# Across the mods: dependencies, cycles, other indexes
# ------------------------------------------------------------------------------------------------

def check_dependencies(mods: dict[str, dict], log) -> None:
    """Drops versions whose requires name a mod not in the index (and mods left with no version), until
    nothing changes. Conflicts stay as they are: a player may still have a delisted mod, and the
    launcher only compares them with the mods that are on."""
    changed = True
    while changed:
        changed = False
        for mid in sorted(mods):
            mod = mods[mid]
            keep = []
            for v in mod["versions"]:
                missing = [r["id"] for r in v["requires"] if r["id"] not in mods]
                if missing:
                    log(f"{mid}: skipped {v['version']}: it names {', '.join(sorted(set(missing)))}, not in the index")
                    changed = True
                else:
                    keep.append(v)
            mod["versions"] = keep
            if not keep:
                log(f"{mid}: no usable version left; not listed")
                del mods[mid]


def one_owner_per_map(maps: dict[str, dict], log) -> None:
    """A map id (the player's pack) belongs to the map listed first: another mod's version with the
    same id would replace that map in players' packs. Such versions are dropped."""
    owner: dict[str, str] = {}
    for mid in sorted(maps, key=lambda k: (maps[k]["created"], k)):
        mod = maps[mid]
        keep = []
        for v in mod["versions"]:
            ids = {p["mapId"] for p in v.get("maps", {}).values()}
            taken = sorted(i for i in ids if owner.get(i, mid) != mid)
            if taken:
                log(f"{mid}: skipped {v['version']}: map {taken[0]} is {owner[taken[0]]}'s")
                continue
            owner.update((i, mid) for i in ids)
            keep.append(v)
        mod["versions"] = keep
        if not keep:
            log(f"{mid}: no usable version left; not listed")
            del maps[mid]


def check_pack_settings(mods: dict[str, dict], entries: dict[str, dict], log) -> None:
    """Drops each value a pack gives a mod's setting that the mod's manifest (its default branch's)
    does not declare or does not take. The launcher would skip it; the submit bot reports it."""
    for pid in sorted(mods):
        if mods[pid]["type"] != "pack":
            continue
        for v in mods[pid]["versions"]:
            for r in v["requires"]:
                if "settings" not in r:
                    continue
                manifest = entries.get(r["id"], {}).get("manifest")
                if not isinstance(manifest, dict):
                    continue  # its manifest could not be read this time: the values stay
                specs = {s.get("key"): s for s in manifest.get("settings", []) if isinstance(s, dict)}
                for key, value in list(r["settings"].items()):
                    why = "the mod has no such setting" if key not in specs else setting_problem(specs[key], value)
                    if why:
                        log(f"{pid}: {v['version']}: setting {r['id']}.{key} dropped: {why}")
                        del r["settings"][key]
                if not r["settings"]:
                    del r["settings"]


def find_cycle(mods: dict[str, dict]) -> list[str] | None:
    """A dependency cycle over every version's requires, or None."""
    graph = {m: sorted({r["id"] for v in mod["versions"] for r in v["requires"]}) for m, mod in mods.items()}
    state: dict[str, int] = {}
    stack: list[str] = []

    def visit(n: str):
        state[n] = 1
        stack.append(n)
        for d in graph.get(n, []):
            if state.get(d) == 1:
                return stack[stack.index(d):] + [d]
            if d in graph and state.get(d) is None:
                found = visit(d)
                if found:
                    return found
        stack.pop()
        state[n] = 2
        return None

    for n in sorted(graph):
        if state.get(n) is None:
            found = visit(n)
            if found:
                return found
    return None


def break_cycles(mods: dict[str, dict], report, log) -> None:
    """Reports each dependency cycle and drops the versions that close it (and what then needs them),
    so one author's requires cannot stop every other mod's update. --check reports it as an error."""
    while cycle := find_cycle(mods):
        report("dependency cycle: " + " -> ".join(cycle))
        for a, b in zip(cycle, cycle[1:]):
            mods[a]["versions"] = [v for v in mods[a]["versions"] if all(r["id"] != b for r in v["requires"])]
        for a in set(cycle):
            if not mods[a]["versions"]:
                log(f"{a}: no usable version left; not listed")
                del mods[a]
        check_dependencies(mods, log)


def other_index_ids(http: Http, log) -> dict[str, str]:
    """Mod ids of the other indexes in MOD_INDEXES, by id: the index URL."""
    out = {}
    for url in [u.strip() for u in os.environ.get("MOD_INDEXES", "").split(",") if u.strip()]:
        if url == INDEX_URL:
            continue
        try:
            r = http.get(url, limit=64 * 1024 * 1024)
            if r.status != 200:
                log(f"other index {url}: HTTP {r.status}; ids not checked against it")
                continue
            for m in r.json().get("mods", []):
                out[m.get("id")] = url
        except (NetError, ValueError) as e:
            log(f"other index {url}: {e}; ids not checked against it")
    return out


# ------------------------------------------------------------------------------------------------
# Ports, stats, revoked
# ------------------------------------------------------------------------------------------------

def parse_api(header: str) -> str:
    major = re.search(r"^\s*#\s*define\s+OPENRAC_MOD_API_MAJOR\s+(\d+)", header, re.M)
    minor = re.search(r"^\s*#\s*define\s+OPENRAC_MOD_API_MINOR\s+(\d+)", header, re.M)
    if not major or not minor:
        raise ValueError("no OPENRAC_MOD_API_MAJOR/MINOR")
    return f"{major.group(1)}.{minor.group(1)}"


def read_ports(http: Http, gh: GitHub, prev: dict | None, log) -> dict:
    owner, repo = PORT_REPO.split("/")
    out = {}
    for channel, manifest_urls in (("stable", STABLE_MANIFESTS), ("dev", DEV_MANIFESTS)):
        try:
            for manifest_url in manifest_urls:
                r = http.get(manifest_url, limit=4 * 1024 * 1024)
                if r.status == 200:
                    break
            else:
                raise NetError(f"{manifest_urls[0]}: HTTP {r.status}")
            launcher = str(r.json()["version"]).removeprefix("launcher-v").removeprefix("v")
            ref = f"launcher-v{launcher}" if channel == "stable" else DEV_BRANCH
            header = gh.raw(owner, repo, ref, PORT_HEADER, limit=1024 * 1024)
            if header is None:
                raise NetError(f"no {PORT_HEADER} at {ref}")
            out[channel] = {"launcher": launcher, "api": parse_api(header.decode("utf-8", "replace"))}
        except (NetError, ValueError, KeyError) as e:
            old = ((prev or {}).get("ports") or {}).get(channel)
            if not old:
                raise NetError(f"ports.{channel}: {e}") from None
            log(f"ports.{channel}: {e}; kept the last one")
            out[channel] = old
    return out


def update_stats(stats: dict | None, totals: dict[str, int], now: dt.datetime) -> tuple[dict, dict[str, int]]:
    """Adds today's totals, keeps 30 days, and gives each mod's growth over the last 7 days."""
    days = dict((stats or {}).get("days", {})) if isinstance(stats, dict) else {}
    today = now.date()
    days[today.isoformat()] = dict(sorted(totals.items()))
    keep_from = (today - dt.timedelta(days=STATS_DAYS - 1)).isoformat()
    days = {d: v for d, v in sorted(days.items()) if keep_from <= d <= today.isoformat()}
    week_ago = (today - dt.timedelta(days=7)).isoformat()
    older = [d for d in days if d <= week_ago]
    base_day = older[-1] if older else None
    growth = {}
    for mid, total in totals.items():
        growth[mid] = max(0, total - int(days[base_day].get(mid, 0))) if base_day else 0
    return {"format": 1, "days": days}, growth


def carried_downloads(stats: dict | None, gh: GitHub) -> tuple[dict[str, int], dict[str, int]]:
    """The downloads this repository's releases no longer count, by mod id, and each release's count
    now, by tag. CI deletes a mod's releases but the two newest: stats.json keeps each release's
    last count ("releases") and adds it to the mod's "carried" once the release is gone, so a total
    never goes down. "carried" also holds what GitHub counted before the files moved to Forgejo."""
    old = stats if isinstance(stats, dict) else {}
    carried = {mid: int(n) for mid, n in (old.get("carried") or {}).items()}
    before = {tag: int(n) for tag, n in (old.get("releases") or {}).items()}
    try:
        found = gh.releases(*owner_repo(SOURCE))
    except NetError:
        return carried, before
    now = {}
    for rel in found:
        tag = rel.get("tag_name", "")
        if not rel.get("draft") and re.match(rf"^.+-v{SEMVER}$", tag):
            now[tag] = sum(int(a.get("download_count", 0)) for a in rel.get("assets", []) if a["name"] != "SHA256SUMS")
    for tag, count in before.items():
        if tag not in now:
            mid = re.sub(rf"-v{SEMVER}$", "", tag)
            carried[mid] = carried.get(mid, 0) + count
    return carried, now


def load_map(path: Path, kind) -> dict:
    """index/approved.json ({id: [{version, sha256: {platform: hash}} or an older bare version]})
    or index/discussions.json ({id: number})."""
    if not path.is_file():
        return {}
    data = read_json(path)
    ok = isinstance(data, dict) and all(isinstance(k, str) and ID_RE.match(k) for k in data)
    if kind is list:
        ok = ok and all(isinstance(v, list) and all(approval_ok(x) for x in v) for v in data.values())
    else:
        ok = ok and all(isinstance(v, int) and not isinstance(v, bool) and v > 0 for v in data.values())
    if not ok:
        raise EntryError(f"index/{path.name}: must be " + (
            '{"<id>": [{"version": "1.2.0", "sha256": {"<platform>": "<hash>"}}]}' if kind is list else '{"<id>": 12}'))
    return data


def approval_ok(x) -> bool:
    """One approved.json item: a version with its reviewed archive hashes, or a bare version."""
    if isinstance(x, str):
        return bool(SEMVER_RE.match(x))
    return (isinstance(x, dict) and set(x) == {"version", "sha256"} and isinstance(x["version"], str)
            and bool(SEMVER_RE.match(x["version"])) and isinstance(x["sha256"], dict) and bool(x["sha256"])
            and all(p in PLATFORMS and isinstance(h, str) and HEX64.match(h) for p, h in x["sha256"].items()))


def load_revoked(root: Path) -> list[dict]:
    path = root / "index" / "revoked.json"
    if not path.is_file():
        return []
    data = read_json(path)
    if not isinstance(data, list):
        raise EntryError("index/revoked.json: must be a list")
    out = []
    for r in data:
        if not isinstance(r, dict) or set(r) - {"id", "versions", "reason"}:
            raise EntryError("index/revoked.json: each item is {id, versions, reason}")
        check_id(r.get("id"), "index/revoked.json")
        vs = r.get("versions")
        if not isinstance(vs, list) or not vs or not all(v == "*" or SEMVER_RE.match(str(v)) for v in vs):
            raise EntryError(f"index/revoked.json: {r['id']}: versions are semver or \"*\"")
        if not isinstance(r.get("reason"), str) or not r["reason"] or len(r["reason"]) > MAX_DESCRIPTION:
            raise EntryError(f"index/revoked.json: {r['id']}: a reason of at most {MAX_DESCRIPTION} characters")
        out.append({"id": r["id"], "versions": list(vs), "reason": r["reason"]})
    return sorted(out, key=lambda r: r["id"])


# ------------------------------------------------------------------------------------------------
# Media: collect the sources for tools/media.py, check the videos
# ------------------------------------------------------------------------------------------------

def media_source(entry: dict, src: str, gh: GitHub, root: Path) -> bytes:
    """The bytes of one picture: from this repo (in-repo mods, or index/media/<id>/...) or the author's."""
    if src.startswith("index/media/"):
        base, rel = root, src
        if not src.startswith(f"index/media/{entry['id']}/"):
            raise media.MediaError(f"{src}: pictures in index/media/ go under index/media/{entry['id']}/")
    elif entry["local"] is not None:
        base, rel = entry["local"], src
    else:
        owner, repo = owner_repo(entry["repo"])
        data = gh.raw(owner, repo, "HEAD", join(entry["path"], src), limit=media.MAX_BYTES)
        if data is None:
            raise media.MediaError(f"{src}: not found in {entry['repo']}")
        return data
    path = (base / rel).resolve()
    if not path.is_relative_to(base.resolve()) or not path.is_file():
        raise media.MediaError(f"{src}: not found")
    if path.stat().st_size > media.MAX_BYTES:
        raise media.MediaError(f"{src}: over the {media.MAX_BYTES // (1024 * 1024)} MB cap")
    return path.read_bytes()


def collect_media(entry: dict, mod: dict, gh: GitHub, http: Http, root: Path, out: Path | None,
                  requests: list, problem, log) -> None:
    m = entry["listing"].get("media", {})
    wanted = []
    if m.get("icon"):
        wanted.append(("icon", 0, m["icon"], "", f"{mod['name']} icon"))
    if m.get("banner"):
        wanted.append(("banner", 0, m["banner"], "", f"{mod['name']} banner"))
    for i, s in enumerate(m.get("screenshots", [])):
        cap = s.get("caption", "")
        wanted.append(("screenshot", i, s["src"], cap, cap or f"{mod['name']} screenshot {i + 1}"))
    for kind, i, src, caption, alt in wanted:
        try:
            data = media_source(entry, src, gh, root)
            info = media.check_source(data)
        except (media.MediaError, NetError) as e:
            problem(f"{entry['where']}: media {src}: {e}")
            continue
        for note in info["notes"]:
            log(f"{mod['id']}: {src}: {note}")
        if out is not None:
            name = hashlib.sha256(data).hexdigest() + "." + info["type"]
            (out / "media-src").mkdir(parents=True, exist_ok=True)
            (out / "media-src" / name).write_bytes(data)
            requests.append({"mod": mod["id"], "kind": kind, "index": i, "file": name, "src": src,
                             "caption": caption, "alt": alt})

    def fetch(url):
        try:
            r = http.get(url, limit=8 * 1024 * 1024)
            return r.status, r.body
        except NetError:
            return 0, b""

    for v in m.get("videos", []):
        vid = media.youtube_id(v["youtube"])
        ok = media.youtube_check(vid, fetch)
        if ok is None:
            log(f"{mod['id']}: video {vid} is private, removed or not embeddable; dropped")
            continue
        video = {"youtube": vid, "title": ok["title"], "caption": v.get("caption", "")}
        uploaded = media.youtube_uploaded(vid, fetch)
        if uploaded:
            video["uploaded"] = uploaded
        mod["media"]["videos"].append(video)


# ------------------------------------------------------------------------------------------------
# Index shape (the contract), used before writing and before publishing
# ------------------------------------------------------------------------------------------------

def validate_index(ix: dict, outside: set | frozenset = frozenset(), maps: bool = False) -> list[str]:
    """What is wrong with an index.json (or community.json) against format 1; [] when it is fine.
    `outside`: ids of the other file a mod here may need (community.json's mods need index.json's).
    `maps`: the file is maps.json, which holds the maps and nothing else."""
    errs: list[str] = []

    def need(cond, msg):
        if not cond:
            errs.append(msg)

    def is_time(s):
        return isinstance(s, str) and bool(re.match(r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$", s))

    need(ix.get("format") == FORMAT, "format must be 1")
    need(isinstance(ix.get("serial"), int) and ix["serial"] > 0, "serial must be a positive integer")
    need(is_time(ix.get("generated")) and is_time(ix.get("expires")), "generated/expires must be ISO UTC times")
    need(is_https(ix.get("source")) and is_https(ix.get("media")), "source/media must be https URLs")
    ports = ix.get("ports") or {}
    for ch in ("stable", "dev"):
        p = ports.get(ch) or {}
        need(isinstance(p.get("launcher"), str) and API_RE.match(str(p.get("api"))), f"ports.{ch} is malformed")
    need(ix.get("tags") == TAGS, "tags must be the fixed list")
    mods = ix.get("mods")
    need(isinstance(mods, list), "mods must be a list")
    mods = mods if isinstance(mods, list) else []
    ids = [m.get("id") for m in mods]
    need(ids == sorted(ids) and len(set(ids)) == len(ids), "mods must be sorted by id, each once")
    known = set(ids) | set(outside)
    for m in mods:
        w = f"mods[{m.get('id')}]"
        need(isinstance(m.get("id"), str) and ID_RE.match(m["id"]) and len(m["id"]) <= MAX_ID, f"{w}: bad id")
        for k in ("name", "author", "description", "repo", "path", "readme", "created", "updated"):
            need(isinstance(m.get(k), str), f"{w}: {k} must be text")
        need(len(m.get("description", "")) <= MAX_DESCRIPTION, f"{w}: description over {MAX_DESCRIPTION}")
        need(len(m.get("readme", "").encode()) <= MAX_TEXT, f"{w}: readme over 64 KiB")
        need(m.get("type") in TYPES, f"{w}: bad type")
        need((m.get("type") == "map") == maps, f"{w}: maps go in maps.json, and only maps")
        need(isinstance(m.get("games"), dict), f"{w}: games")
        need(all(t in TAGS for t in m.get("tags", [None])), f"{w}: tags")
        need(all(t in IMPACT for t in m.get("impact", [None])), f"{w}: impact")
        need(isinstance(m.get("aliases"), list), f"{w}: aliases")
        need(isinstance(m.get("links"), dict) and not set(m["links"]) - set(LINK_KEYS), f"{w}: links")
        need(isinstance(m.get("downloads"), int) and isinstance(m.get("downloads7d"), int), f"{w}: downloads")
        need(isinstance(m.get("featured"), bool), f"{w}: featured")
        need(isinstance(m.get("aiAssisted", False), bool), f"{w}: aiAssisted")
        need("discussion" not in m or (isinstance(m["discussion"], int) and m["discussion"] > 0), f"{w}: discussion")
        need("readmeFile" not in m or (m.get("type") != "pack" and readme_file_ok(m["readmeFile"])),
             f"{w}: readmeFile")
        need("trust" not in m or m["trust"] in trust.LABELS, f"{w}: trust")
        need("held" not in m or (isinstance(m["held"], dict) and isinstance(m["held"].get("version"), str)
                                 and isinstance(m["held"].get("reasons"), list)), f"{w}: held")
        need("details" not in m or (isinstance(m["details"], dict) and HEX64.match(str(m["details"].get("sha256")))
                                    and m["details"].get("asset") == f"details-{m.get('id')}.json"), f"{w}: details")
        need("unreachable" not in m or isinstance(m["unreachable"], int), f"{w}: unreachable")
        for k in ("recommends", "suggests"):
            need(isinstance(m.get(k), list) and all(x in known for x in m[k]), f"{w}: {k} names a mod not here")
        md = m.get("media") or {}
        need(set(md) >= {"icon", "banner", "screenshots", "videos"}, f"{w}: media")
        for img in [md.get("icon"), md.get("banner")] + list(md.get("screenshots") or []):
            if img is None:
                continue
            need(isinstance(img.get("hash"), str) and re.match(r"^[0-9a-f]{12}$", img["hash"]), f"{w}: image hash")
            need(isinstance(img.get("widths"), list) and img["widths"] and all(isinstance(x, int) for x in img["widths"]),
                 f"{w}: image widths")
            need(isinstance(img.get("width"), int) and isinstance(img.get("height"), int), f"{w}: image size")
        for v in md.get("videos") or []:
            need(isinstance(v.get("youtube"), str) and media.YOUTUBE_ID.match(v["youtube"]), f"{w}: video id")
        vs = m.get("versions")
        need(isinstance(vs, list) and vs, f"{w}: at least one version")
        vs = vs if isinstance(vs, list) else []
        keys = [semver_key(v.get("version", "")) for v in vs]
        need(keys == sorted(keys, reverse=True), f"{w}: versions must be newest first")
        for v in vs:
            vw = f"{w}@{v.get('version')}"
            need(isinstance(v.get("version"), str) and SEMVER_RE.match(v["version"]), f"{vw}: bad version")
            need(v.get("api") is None or (isinstance(v["api"], str) and API_RE.match(v["api"])), f"{vw}: bad api")
            need(m.get("type") not in ("data", "pack", "map") or v.get("api") is None, f"{vw}: a {m.get('type')} has api null")
            sc = v.get("scan")
            need(sc is None or (isinstance(sc, dict) and isinstance(sc.get("labels"), list)
                                and isinstance(sc.get("new", []), list)), f"{vw}: scan")
            need(v.get("built") in (None, "ci", "hand"), f"{vw}: built")
            for r in v.get("requires", []):
                need(r.get("id") in known, f"{vw}: requires {r.get('id')}, not in the index")
                need("version" not in r or CONSTRAINT_RE.match(r["version"]), f"{vw}: bad constraint")
                values = r.get("settings", {})
                need(("settings" not in r or m.get("type") == "pack") and isinstance(values, dict) and all(
                    SETTING_KEY_RE.match(k) and isinstance(x, (bool, int, float, str)) for k, x in values.items()),
                     f"{vw}: requires {r.get('id')}: bad settings")
            for c in v.get("conflicts", []):
                need(isinstance(c.get("id"), str) and ID_RE.match(c["id"]) and len(c["id"]) <= MAX_ID,
                     f"{vw}: conflicts with a bad id {c.get('id')!r}")
            need(isinstance(v.get("hooks"), list), f"{vw}: hooks")
            need(isinstance(v.get("tag"), str), f"{vw}: tag")
            need("file" not in v or (m.get("type") == "pack" and v["file"] == pack_file(m.get("id"), v.get("version"))),
                 f"{vw}: file")
            need(is_time(v.get("released")), f"{vw}: released")
            need(isinstance(v.get("prerelease"), bool), f"{vw}: prerelease")
            need(isinstance(v.get("changelog"), str), f"{vw}: changelog")
            need(isinstance(v.get("size"), int), f"{vw}: size")
            need(isinstance(v.get("files"), list) and len(v["files"]) <= MAX_FILES, f"{vw}: files")
            plats = v.get("platforms")
            need(isinstance(plats, dict), f"{vw}: platforms")
            for k, p in (plats or {}).items():
                need(k in PLATFORMS or k == "any", f"{vw}: platform {k}")
                need(isinstance(p.get("asset"), str) and HEX64.match(str(p.get("sha256"))) and isinstance(p.get("size"), int),
                     f"{vw}: platform {k} is malformed")
            if m.get("type") == "map":
                files = v.get("maps")
                discs = map_check.file_keys(v.get("games") or {})
                need(not plats and not v.get("requires") and not v.get("hooks"), f"{vw}: a map has no archives, requires or hooks")
                need(isinstance(files, dict) and files and sorted(files) == sorted(discs), f"{vw}: maps must be one file per disc")
                for d, p in (files or {}).items() if isinstance(files, dict) else []:
                    need(isinstance(p, dict) and p.get("asset") == map_check.asset_name(m.get("id"), v.get("version"), d)
                         and HEX64.match(str(p.get("sha256"))) and isinstance(p.get("size"), int)
                         and 0 < p["size"] <= map_check.MAX_DOWNLOAD and isinstance(p.get("mapId"), str)
                         and map_check.MAP_ID.match(p["mapId"]), f"{vw}: map file {d} is malformed")
                for g, ds in (v.get("games") or {}).items():
                    need(all(d in map_check.GAMES.get(g, []) for d in ds), f"{vw}: no maps for {g}")
            else:
                need("maps" not in v, f"{vw}: only a map has maps")
    for r in ix.get("revoked", None) if isinstance(ix.get("revoked"), list) else [None]:
        need(isinstance(r, dict) and isinstance(r.get("id"), str) and isinstance(r.get("versions"), list)
             and isinstance(r.get("reason"), str), "revoked is malformed")
    return errs


# ------------------------------------------------------------------------------------------------
# The build
# ------------------------------------------------------------------------------------------------

def kept(old: dict) -> dict:
    """A mod record kept from the last index. Its pictures and videos are made again like every
    other mod's (tools/media.py adds to the lists), so they start empty."""
    return {**old, "media": {"icon": None, "banner": None, "screenshots": [], "videos": []}}


def previous(http: Http, name: str):
    try:
        r = http.get(MEDIA_BASE + name, limit=64 * 1024 * 1024)
        return r.json() if r.status == 200 else None
    except (NetError, ValueError):
        return None


def build(root: Path, http: Http, now: float, out: Path | None, check: bool, extra: Path | None = None,
          log=None, review: list | None = None, listed: set | None = None) -> tuple[dict | None, list[str], list[str]]:
    """Builds the index. Returns (index, errors, warnings); index is None when there are errors.
    `review`, if given, gets the versions held for review; `listed` the ids published in any file
    (index.json, community.json, maps.json)."""
    warnings: list[str] = []
    out = None if check else out
    log = log or (lambda msg: (warnings.append(msg), print("warning: " + msg, file=sys.stderr)))
    gh = GitHub(http)
    entries, errors = load_entries(root, extra)
    try:
        revoked = load_revoked(root)
    except EntryError as e:
        errors.append(str(e))
        revoked = []
    try:
        approved = load_map(root / "index" / "approved.json", list)
        numbers = load_map(root / "index" / "discussions.json", int)
    except EntryError as e:
        errors.append(str(e))
        approved, numbers = {}, {}
    try:
        lists = trust.load_lists(root)
    except trust.ListError as e:
        errors.append(str(e))
        lists = trust.load_lists(Path("/nonexistent"))
    policy = lists["policy"]
    for e in entries:
        if numbers.get(e["id"]):
            e["discussion"] = numbers[e["id"]]
        if e["local"] is None and trust.reserved_name(e["id"], e.get("entry", {}).get("name", "")):
            errors.append(f"{e['where']}: ids and names with \"openrac\" are for the mods of {SOURCE}")
    prev_held = previous(http, "held.json")
    cache = prev_held.get("cache", {}) if isinstance(prev_held, dict) and isinstance(prev_held.get("cache"), dict) else {}
    hold = {"approved": approved, "now": now, "review": review if review is not None else [], "lists": lists,
            "policy": policy, "cache": cache, "scans": SCANS_PER_RUN}
    prev_index = previous(http, "index.json")
    prev_community = previous(http, "community.json")
    prev_maps = previous(http, "maps.json")
    prev_mods = {m["id"]: m for m in ((prev_index or {}).get("mods", []) + (prev_community or {}).get("mods", [])
                                      + (prev_maps or {}).get("mods", []))
                 if isinstance(m, dict)}
    entry_ids = {e["id"] for e in entries}
    others = other_index_ids(http, log)
    for e in entries:
        if e["id"] in others:
            errors.append(f"{e['where']}: id {e['id']!r} is already used by {others[e['id']]}")
        for key in ("recommends", "suggests"):
            for x in e["listing"].get(key, []):
                if x not in entry_ids and x not in others:
                    errors.append(f"{e['where']}: {key} {x!r}, which is not in the index")
                if x == e["id"]:
                    errors.append(f"{e['where']}: {key} itself")
    mods, totals, by_id = {}, {}, {e["id"]: e for e in entries}
    old_stats = previous(http, "stats.json")
    carried, release_counts = carried_downloads(old_stats, gh)
    outside = [owner_repo(e["repo"]) for e in entries if e["local"] is None and e["repo"] != SOURCE]
    gh.plan([x for x in outside if "/".join(x) not in OWN_REPOS], previous(http, API_CACHE), API_BUDGET, now)

    def one(e: dict):
        """build_mod in a worker: its warnings are kept and logged in the entries' order."""
        notes: list[str] = []
        try:
            return build_mod(e, gh, prev_mods.get(e["id"]), notes.append, hold, revoked), notes, None
        except Exception as err:  # noqa: BLE001 - raised again below, in order
            return None, notes, err

    with ThreadPoolExecutor(WORKERS) as pool:
        built = list(pool.map(one, entries))
    order = {e["id"]: i for i, e in enumerate(entries)}
    hold["review"].sort(key=lambda r: order.get(r["id"], len(order)))
    for e, (result, notes, failure) in zip(entries, built):
        for note in notes:
            log(note)
        try:
            if failure is not None:
                raise failure
            mod, downloads = result
        except RepoGone as err:
            old = prev_mods.get(e["id"])
            runs = int((old or {}).get("unreachable", 0)) + 1
            if old and runs < GONE_RUNS:
                log(f"{err}; kept listed ({runs} of {GONE_RUNS - 1} runs)")
                mods[e["id"]] = {**kept(old), "unreachable": runs}
                totals[e["id"]] = int(old.get("downloads", 0))
            else:
                log(f"{err}; not listed")
            continue
        except NotRead as err:
            old = prev_mods.get(e["id"])
            # Not an error, in --check too: nothing is listed before a build has read it.
            log(f"{e['where']}: {err}" + ("; kept its last listing" if old else ""))
            if old:
                mods[e["id"]] = kept(old)
                totals[e["id"]] = int(old.get("downloads", 0))
            continue
        except HeadError as err:
            old = prev_mods.get(e["id"])
            if check or not old:
                (errors.append if check else log)(f"{err}" + ("" if check else "; not listed"))
            else:
                log(f"{err}; kept its last listing")
                mods[e["id"]] = kept(old)
                totals[e["id"]] = int(old.get("downloads", 0))
            continue
        except EntryError as err:
            errors.append(str(err))
            continue
        except NetError as err:
            errors.append(f"{e['where']}: {err}")
            continue
        revoked += e.get("author_revoked", [])
        if e["repo"] == SOURCE:
            downloads += carried.get(e["id"], 0)
        totals[e["id"]] = downloads
        if mod is not None:
            mod["downloads"] = downloads
            mods[e["id"]] = mod
    check_dependencies(mods, log)
    check_pack_settings(mods, by_id, log)
    break_cycles(mods, errors.append if check else log, log)
    try:
        ports = read_ports(http, gh, prev_index, log)
    except NetError as e:
        errors.append(str(e))
        ports = {}
    requests: list = []
    problem = errors.append if check else log
    for mid in sorted(mods):
        try:
            collect_media(by_id[mid], mods[mid], gh, http, root, out, requests, problem, log)
        except media.MediaError as e:
            errors.append(f"{by_id[mid]['where']}: {e}")
    for mod in mods.values():
        for key in ("recommends", "suggests"):
            gone = [x for x in mod[key] if x not in mods]
            if gone:
                log(f"{mod['id']}: {key} {', '.join(gone)} dropped (not listed)")
            mod[key] = [x for x in mod[key] if x in mods]
    when = dt.datetime.fromtimestamp(int(now), dt.timezone.utc)
    stats, growth = update_stats(old_stats, totals, when)
    stats.update(carried=dict(sorted(carried.items())), releases=dict(sorted(release_counts.items())))
    for mid, mod in mods.items():
        mod["downloads7d"] = growth.get(mid, 0)
    revoked = sorted(revoked, key=lambda r: r["id"])
    # Details: the long texts, in details-<id>.json, each named in index.json by its SHA-256 (so the
    # signature of index.json covers them).
    details, packs = {}, {}
    for mid, mod in mods.items():
        d = {"id": mid, "readme": mod["readme"],
             "versions": [{"version": v["version"], "changelog": v["changelog"]} for v in mod["versions"]]}
        data = json_bytes(d)
        details[f"details-{mid}.json"] = data
        mod["details"] = {"asset": f"details-{mid}.json", "sha256": hashlib.sha256(data).hexdigest()}
        if mod["type"] == "pack":
            for v in mod["versions"]:
                v["file"] = pack_file(mid, v["version"])
                packs[v["file"]] = json_bytes({"id": mid, "version": v["version"], "requires": v["requires"]})
        if policy["slimIndex"]:
            mod["readme"] = ""
            for v in mod["versions"]:
                v["changelog"] = ""
    # Old launchers read only index.json. With policy community on, a Not checked mod that was not in
    # index.json before goes to community.json, which only launchers that show the labels read.
    # Every map goes to maps.json, which only launchers that install maps read: an older one would
    # take a map for a mod it cannot install.
    maps = {k: m for k, m in mods.items() if m["type"] == "map"}
    one_owner_per_map(maps, log)
    old_ids = {m["id"] for m in (prev_index or {}).get("mods", []) if isinstance(m, dict)}
    community = {k for k, m in mods.items()
                 if policy["community"] and m.get("trust") == "unchecked" and k not in old_ids and m["type"] != "map"}
    main = {k: m for k, m in mods.items() if k not in community and m["type"] != "map"}
    check_dependencies(main, log)  # a mod of index.json cannot need one only in community.json or maps.json
    side = {k: mods[k] for k in community}
    for mod in main.values():
        for key in ("recommends", "suggests"):
            mod[key] = [x for x in mod[key] if x in main]
    picked, picks_file = None, None
    if policy["picks"]:
        for mid, mod in main.items():
            m = by_id[mid]["listing"].get("media", {})
            mod["pictures"] = bool(m.get("banner") or m.get("screenshots"))
        picks_file = trust.picks(list(main.values()), stats["days"], when, ports, revoked, previous(http, "picks.json"),
                                 lists["pins"])
        for mod in main.values():
            mod.pop("pictures", None)
        picked = {"week": picks_file["week"], "games": picks_file["games"]}

    def serial_after(prev):
        n = int(now)
        if prev and isinstance(prev.get("serial"), int) and prev["serial"] >= n:
            n = prev["serial"] + 1
        return n

    def make(chosen, prev):
        return {
            "format": FORMAT,
            "serial": serial_after(prev),
            "generated": iso(when),
            "expires": iso(when + EXPIRES),
            "source": SOURCE,
            "media": MEDIA_BASE,
            "ports": ports,
            "tags": TAGS,
            "mods": [chosen[k] for k in sorted(chosen)],
            "revoked": revoked,
        }
    index = make(main, prev_index)
    if picked:
        index["picks"] = picked
    community_index = make(side, prev_community) if side else None
    # Always written, even empty, so a map taken out of the index leaves every launcher's list.
    maps_index = make(maps, prev_maps)
    if errors:
        return None, errors, warnings
    shape = validate_index(index)
    if community_index:
        shape += validate_index(community_index, set(main))
    shape += validate_index(maps_index, set(main) | set(side), maps=True)
    if shape:
        return None, shape, warnings
    if listed is not None:
        listed.update(main, side, maps)
    held_items = [r for r in hold["review"] if r.get("findings")]
    if out is not None and not check:
        out.mkdir(parents=True, exist_ok=True)
        write_json(out / "index.json", index)
        if community_index:
            write_json(out / "community.json", community_index)
        write_json(out / "maps.json", maps_index)
        write_json(out / "stats.json", stats)
        write_json(out / API_CACHE, gh.cache())
        write_json(out / "review.json", hold["review"] if policy["review"] == "approve" else [])
        write_json(out / "held.json", {"held": held_items, "cache": hold["cache"], "policy": policy})
        if picks_file:
            write_json(out / "picks.json", picks_file)
        (out / "details").mkdir(exist_ok=True)
        for name, data in details.items():
            (out / "details" / name).write_bytes(data)
        (out / "packs").mkdir(exist_ok=True)
        for name, data in packs.items():
            (out / "packs" / name).write_bytes(data)
        (out / "media-src").mkdir(exist_ok=True)
        write_json(out / "media-src" / "requests.json", requests)
        write_json(out / "media-src" / "cache.json", previous(http, "media-cache.json") or {})
        existing = []
        try:
            rel = gh.release(*owner_repo(SOURCE), INDEX_TAG)
            existing = sorted(a["name"] for a in (rel or {}).get("assets", []))
        except NetError:
            pass
        write_json(out / "media-src" / "existing.json", existing)
    return index, errors, warnings


def json_bytes(data) -> bytes:
    return (json.dumps(data, indent=1, ensure_ascii=False) + "\n").encode("utf-8")


def write_json(path: Path, data) -> None:
    path.write_bytes(json_bytes(data))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, default=ROOT / "out", help="where index.json goes (default out/)")
    ap.add_argument("--check", action="store_true", help="validate only, write nothing")
    ap.add_argument("--offline", type=Path, metavar="FIXTURE_DIR", help="recorded responses, no network")
    ap.add_argument("--root", type=Path, help="the repository to list (default this one, or FIXTURE_DIR/repo)")
    ap.add_argument("--check-entry", type=Path, metavar="FILE", help="check one index entry file as if added")
    ap.add_argument("--validate", type=Path, metavar="INDEX", help="check a built index.json's shape and exit")
    ap.add_argument("--with", dest="with_index", type=Path, metavar="INDEX", action="append",
                    help="with --validate: an index whose mods the checked file (community.json, maps.json) may need")
    ap.add_argument("--maps", action="store_true", help="with --validate: the file is maps.json")
    ap.add_argument("--now", type=float, help="build time, unix seconds (for tests)")
    args = ap.parse_args(argv)
    if args.validate:
        outside = {m.get("id") for f in args.with_index or [] for m in json.loads(f.read_text()).get("mods", [])}
        errs = validate_index(json.loads(args.validate.read_text()), outside, args.maps)
        for e in errs:
            print(f"error: {e}", file=sys.stderr)
        print(f"{args.validate}: {'ok' if not errs else f'{len(errs)} error(s)'}")
        return 1 if errs else 0
    if args.offline:
        http: Http = Offline(args.offline)
        root = args.root or (args.offline / "repo" if (args.offline / "repo").is_dir() else ROOT)
    else:
        http = Http(os.environ.get("GITHUB_TOKEN") or None)
        root = args.root or ROOT
    check = args.check or args.check_entry is not None
    index, errors, warnings = build(root, http, args.now if args.now is not None else time.time(),
                                    None if check else args.out, check, args.check_entry)
    for e in errors:
        print(f"error: {e}", file=sys.stderr)
    if index is None:
        print(f"index: {len(errors)} error(s)")
        return 1
    n = sum(len(m["versions"]) for m in index["mods"])
    print(f"index: {len(index['mods'])} mods, {n} versions, {len(warnings)} warning(s), serial {index['serial']}"
          + ("" if check else f", written to {args.out / 'index.json'}"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
