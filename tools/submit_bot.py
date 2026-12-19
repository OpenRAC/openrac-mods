#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""The listing bot: issue forms in, pull requests and a checklist comment out.

    python3 tools/submit_bot.py check   --event FILE --out DIR   # read-only: checks, files to change
    python3 tools/submit_bot.py apply   --event FILE --result DIR  # write: branch, PR, the comment
    python3 tools/submit_bot.py approve --event FILE             # a maintainer's `approved` label
    python3 tools/submit_bot.py approve --event FILE             # `cleared` / `revoke` on a held issue
    python3 tools/submit_bot.py review  --file out/review.json   # review issues (policy review "approve")
    python3 tools/submit_bot.py held    --file out/held.json     # held issues: the scan found something
    python3 tools/submit_bot.py discussions --index out/index.json  # one Discussion per mod

Forms (by label): mod-submission, mod-removal, mod-revoke (maintainers only). listing-update has no
form any more (authors keep their listing in openrac-listing.json); issues that have it still work.
The issue text is read from the event file only and is never run: it goes into files, JSON and
command arguments, not into a shell. Stdlib only, plus `git` and `gh` for the write steps.

With BOT_FORGE set (Crow CI, tools/forge_issues.py), `gh` is tools/forge_gh.py: the issues and
the pull requests are on Forgejo. A pull request says "From #N"; forge_issues.py closes issue N
once it is merged. A Forgejo account is not a GitHub one, so a mod's GitHub repository names the
Forgejo accounts that speak for it in .openrac/forgejo; without that file a maintainer confirms.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import traceback
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import binary_scan  # noqa: E402
import build_index as b  # noqa: E402
import media  # noqa: E402
import trust  # noqa: E402


# Who the bot's commits are by: openrac-bot, set by the workflow from its GitHub App (its avatar shows
# on them); Actions' own account when run without it.
BOT_NAME = os.environ.get("BOT_NAME") or "github-actions[bot]"
BOT_EMAIL = os.environ.get("BOT_EMAIL") or "41898282+github-actions[bot]@users.noreply.github.com"

ROOT = b.ROOT
REPO_SLUG = b.SOURCE.removeprefix("https://github.com/")
MAINTAINERS = "@OpenRAC/maintainers"
MARKER = "<!-- openrac-listing-bot -->"
SITE = "https://openrac.dev/mods/"
WRITERS = {"admin", "maintain", "write"}
MAINTAIN = {"admin", "maintain", "owner"}
MAX_OPEN_SUBMISSIONS = 3
FORGE = "https://git.openrac.dev"
# A picture uploaded into the form: GitHub's, or Forgejo's (the form may write it without the server).
ATTACHMENT = re.compile(r"https://github\.com/user-attachments/assets/[0-9A-Za-z-]+"
                        r"|(?:https://git\.openrac\.dev)?/attachments/[0-9a-f-]{36}")
# Crow CI: issues and pull requests on Forgejo (tools/forge_gh.py).
ON_FORGE = bool(os.environ.get("BOT_FORGE"))
# In a mod's GitHub repository: the Forgejo logins that may speak for it, one per line.
FORGEJO_PROOF = ".openrac/forgejo"

# Each form's headings (the templates' labels) to field ids.
COMMON = {"Short description": "description", "Tags": "tags", "Impact": "impact", "AI assistance": "ai",
          "Bug tracker": "bugs",
          "Discord": "discord", "Docs": "docs", "Mod page file": "page", "YouTube video": "video",
          "Screenshots": "screenshots"}
FORMS = {
    "mod-submission": {"Kind": "kind", "Repository": "repo", "Mod ids": "mods", "Modpack name": "name",
                       "Modpack settings": "settings", **COMMON, "Content rules": "rules"},
    "listing-update": {"Mod id": "mod", **COMMON},
    "mod-removal": {"Mod id": "mod", "Reason": "reason"},
    "mod-revoke": {"Mod id": "mod", "Versions": "versions", "Reason": "reason"},
}
# The forms' title prefixes. A form's label is lost when the label is missing in the repository, so
# the title still says which form it is.
FORM_TITLES = {"submit:": "mod-submission", "remove:": "mod-removal", "revoke:": "mod-revoke"}
# Labels the forms and the bot use. The bot creates a missing one.
LABELS = {"mod-submission": "0e8a16", "mod-removal": "b60205", "mod-revoke": "b60205", "mod-review": "fbca04",
          "approved": "0e8a16", "held": "d93f0b", "cleared": "0e8a16", "revoke": "b60205"}


class Unexpected(Exception):
    pass


# ------------------------------------------------------------------------------------------------
# Reading the form
# ------------------------------------------------------------------------------------------------

def parse_form(body: str, labels: dict[str, str]) -> dict:
    """An issue form's Markdown body ("### Label" then the value) as {field id: text}."""
    out: dict = {v: "" for v in labels.values()}
    current = None
    lines: list[str] = []

    def flush():
        if current is not None:
            text = "\n".join(lines).strip()
            out[current] = "" if text == "_No response_" else text

    for line in (body or "").replace("\r\n", "\n").split("\n"):
        m = re.match(r"^###\s+(.+?)\s*$", line)
        if m and m.group(1) in labels:
            flush()
            current, lines = labels[m.group(1)], []
        elif current is not None:
            lines.append(line)
    flush()
    return out


def split_list(text: str) -> list[str]:
    return [x.strip() for x in re.split(r"[,\n]", text or "") if x.strip()]


AI_ANSWERS = ("Yes", "No")


def checked(text: str) -> bool:
    return bool(re.search(r"^- \[[xX]\]", text or "", re.M))


def pictures(text: str) -> tuple[list[tuple[str, str]], list[str]]:
    """(url, caption) for each line of the screenshots field, and the lines that are not pictures."""
    found, bad = [], []
    for n, line in enumerate((text or "").split("\n"), 1):
        line = line.strip()
        if not line:
            continue
        left, _, caption = line.partition(" | ")
        urls = ATTACHMENT.findall(left)
        if len(urls) != 1:
            bad.append(f"line {n}")
            continue
        url = FORGE + urls[0] if urls[0].startswith("/") else urls[0]
        found.append((url, " ".join(caption.split())[:b.MAX_CAPTION]))
    return found, bad


SETTING_LINE = re.compile(r"^([a-z0-9]+(?:-[a-z0-9]+)*)\.([a-z0-9_]+)\s*=\s*(\S(?:.*\S)?)\s*$")


def setting_lines(text: str) -> tuple[dict[str, dict], list[str]]:
    """The modpack settings field's `mod-id.key = value` lines as {mod id: {key: value}}, and the
    lines that are not. A value is true or false, a number, or text (quoted to keep "true" text)."""
    out: dict[str, dict] = {}
    bad = []
    for n, line in enumerate((text or "").split("\n"), 1):
        line = line.strip()
        if not line:
            continue
        m = SETTING_LINE.match(line)
        if not m:
            bad.append(f"line {n}")
            continue
        out.setdefault(m.group(1), {})[m.group(2)] = setting_value(m.group(3))
    return out, bad


def setting_value(text: str):
    if text in ("true", "false"):
        return text == "true"
    if re.fullmatch(r"-?\d+", text):
        return int(text)
    if re.fullmatch(r"-?\d+\.\d+", text):
        return float(text)
    if len(text) >= 2 and text[0] == text[-1] == '"':
        return text[1:-1]
    return text


def slug(name: str) -> str:
    s = re.sub(r"[^a-z0-9]+", "-", (name or "").lower()).strip("-")
    return s[:b.MAX_ID].strip("-")


def md(text) -> str:
    """Untrusted text made safe for one table cell: no pipes, no newlines, no mentions."""
    return " ".join(str(text).replace("|", "\\|").replace("@", "@​").replace("<", "&lt;").split())[:300]


# ------------------------------------------------------------------------------------------------
# The checks
# ------------------------------------------------------------------------------------------------

class Bot:
    def __init__(self, root: Path, http: b.Http, now: float, vips=None):
        self.root, self.http, self.now = Path(root), http, now
        self.gh = b.GitHub(http)
        self.vips = vips  # a vips runner for the media table's output sizes, or None
        self.author_id = None  # the issue author's GitHub user id (not used on Forgejo)
        self.confirm = ""  # what a maintainer checks before merging
        self.user = ""  # the issue's author
        self.items: list[dict] = []
        self.media_rows: list[dict] = []
        self.changed: list[str] = []
        self.deleted: list[str] = []

    def item(self, ok: bool, text: str, fix: str = "") -> bool:
        self.items.append({"ok": bool(ok), "text": text, "fix": "" if ok else fix})
        return bool(ok)

    @property
    def ok(self) -> bool:
        return all(i["ok"] for i in self.items)

    def forgejo_names(self, owner: str, repo: str) -> set[str] | None:
        """The Forgejo logins the repository names in FORGEJO_PROOF (lower case), None without it."""
        raw = self.gh.raw(owner, repo, "HEAD", FORGEJO_PROOF, limit=4096)
        if raw is None:
            return None
        lines = (line.strip() for line in raw.decode("utf-8", "replace").splitlines())
        return {line.lstrip("@").lower() for line in lines if line and not line.startswith("#")}

    def permission(self, owner: str, repo: str, user: str) -> str:
        if ON_FORGE and f"{owner}/{repo}".lower() == REPO_SLUG.lower():
            return own_permission(user)
        if ON_FORGE:
            # The issue's author is a Forgejo account: a GitHub login of the same name proves nothing.
            try:
                names = self.forgejo_names(owner, repo)
            except b.NetError:
                return "unknown"
            if names is None:
                return "unknown"
            return "write" if user.lower() in names else "none"
        if user.lower() == owner.lower():
            return "admin"
        try:
            d = self.gh.api(f"repos/{owner}/{repo}/collaborators/{user}/permission")
        except b.NetError as e:
            # 403: GitHub tells only those with push access, which this token lacks on another's repo.
            return "unknown" if e.status == 403 else "none"
        if not d:
            return "none"
        return d.get("role_name") or d.get("permission") or "none"

    def entries(self) -> dict[str, dict]:
        entries, _ = b.load_entries(self.root)
        return {e["id"]: e for e in entries}

    def write(self, rel: str, data) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(data, (dict, list)):
            data = (json.dumps(data, indent=2, ensure_ascii=False) + "\n").encode()
        # The same bytes are no change: there would be nothing to commit.
        if path.is_file() and path.read_bytes() == data:
            return
        path.write_bytes(data)
        if rel not in self.changed:
            self.changed.append(rel)

    def remove(self, rel: str) -> None:
        path = self.root / rel
        if path.is_dir():
            for f in sorted(path.rglob("*")):
                if f.is_file():
                    self.deleted.append(str(f.relative_to(self.root)))
            shutil.rmtree(path)
        elif path.exists():
            path.unlink()
            self.deleted.append(rel)

    def find_mod(self, owner: str, repo: str, mid: str) -> tuple[str, dict] | None:
        """Where the mod's openrac-mod.json is in the repo (top, a listed folder, a folder <id>)."""
        cands = [""]
        listed = self.gh.raw(owner, repo, "HEAD", "openrac-mods.json")
        if listed:
            try:
                cands += [str(x) for x in json.loads(listed).get("mods", [])]
            except ValueError:
                pass
        cands.append(mid)
        top = self.gh.api(f"repos/{owner}/{repo}/contents/") or []
        cands += [x["name"] for x in top if isinstance(x, dict) and x.get("type") == "dir"][:60]
        for path in dict.fromkeys(cands):
            raw = self.gh.raw(owner, repo, "HEAD", b.join(path, "openrac-mod.json"))
            if not raw:
                continue
            try:
                m = json.loads(raw)
            except ValueError:
                continue
            if isinstance(m, dict) and m.get("id") == mid:
                return path, m
        return None

    # Listing fields shared by submit and update --------------------------------------------------

    def listing_fields(self, form: dict, mid: str, old: dict | None) -> dict:
        listing = dict(old or {})
        if form.get("description"):
            listing["description"] = " ".join(form["description"].split())
        for key in ("tags", "impact"):
            if form.get(key):
                listing[key] = [x.lower() for x in split_list(form[key])]
        # Left empty on an update, the answer already given stays.
        if form.get("ai") in AI_ANSWERS:
            listing["aiAssisted"] = form["ai"] == "Yes"
        links = dict(listing.get("links", {}))
        for key in b.LINK_KEYS:
            if form.get(key):
                links[key] = form[key].strip()
        if links:
            listing["links"] = links
        if form.get("page"):
            listing["readmeFile"] = form["page"].strip()
        m = dict(listing.get("media", {}))
        if form.get("video"):
            try:
                vid = media.youtube_id(form["video"])
                ok = media.youtube_check(vid, self.fetch)
                if self.item(ok is not None, "The YouTube video can be embedded",
                             "Make the video public and allow embedding, or leave the field empty."):
                    m["videos"] = [{"youtube": vid, "caption": "Trailer"}]
            except media.MediaError as e:
                self.item(False, "The video is a YouTube link", f"{md(e)}. Paste a youtube.com or youtu.be link.")
        if form.get("screenshots"):
            self.take_pictures(form["screenshots"], mid, m)
        if m:
            listing["media"] = m
        try:
            b.check_listing({k: v for k, v in listing.items() if k in b.LISTING_KEYS}, "the listing")
            self.item(True, "Description, tags, impact and links are valid")
        except b.EntryError as e:
            self.item(False, "Description, tags, impact and links are valid", md(e))
        return listing

    def fetch(self, url):
        try:
            r = self.http.get(url, limit=8 * 1024 * 1024)
            return r.status, r.body
        except b.NetError:
            return 0, b""

    def take_pictures(self, text: str, mid: str, m: dict) -> None:
        found, bad = pictures(text)
        self.item(not bad, "Each screenshots line is one picture uploaded into the form",
                  f"Fix {', '.join(bad)}: a link to a picture elsewhere does not work, so upload the file "
                  "into the field and leave what the form writes as it is. One picture per line; "
                  "for a caption, add ' | ' and the caption after it.")
        shots, kind_seen = [], set()
        for url, caption in found:
            name = url.rsplit("/", 1)[1][:12]
            try:
                r = self.http.get(url, limit=media.MAX_BYTES)
                if r.status != 200:
                    raise media.MediaError(f"download failed (HTTP {r.status})")
                info = media.check_source(r.body)
            except (media.MediaError, b.NetError) as e:
                self.media_rows.append({"file": name, "in": 0, "out": None, "notes": [str(e)], "ok": False})
                self.item(False, f"Picture {name} is accepted", md(e))
                continue
            data = r.body
            notes = list(info["notes"])
            if info["type"] == "jpeg" and b"Exif" in data[:65536] and b"\x88\x25" in data[:65536]:
                notes.append("GPS removed")
            kind = caption.lower() if caption.lower() in ("icon", "banner") and caption.lower() not in kind_seen \
                else "screenshot"
            kind_seen.add(kind)
            rel = f"index/media/{mid}/{hashlib.sha256(data).hexdigest()[:12]}.{info['type']}"
            self.write(rel, data)
            out = None
            if self.vips is not None:
                tmp = Path(tempfile.mkdtemp(prefix="openrac-bot-"))
                try:
                    res = media.process_image(data, kind, tmp, self.vips)
                    sizes = res["out"]
                    pick = [v for k, v in sizes.items() if k.endswith("-1600.avif")] or \
                        [v for k, v in sizes.items() if k.endswith(".avif")]
                    out = max(pick) if pick else None
                    notes += [n for n in res["notes"] if n not in notes]
                except (media.MediaError, subprocess.SubprocessError, OSError) as e:
                    notes.append(f"not converted here: {e}")
                finally:
                    shutil.rmtree(tmp, ignore_errors=True)
            self.media_rows.append({"file": name, "in": len(data), "out": out, "notes": notes, "ok": True,
                                    "size": f"{info['width']}x{info['height']}", "kind": kind})
            if kind == "screenshot":
                shots.append({"src": rel, **({"caption": caption} if caption else {})})
            else:
                m[kind] = rel
        if found:
            m["screenshots"] = shots

    def index_check(self, mid: str, where: str) -> dict | None:
        """The whole index checked with the change in place; this entry's problems become items."""
        review: list = []
        logged: list[str] = []
        listed: set = set()
        index, errors, warnings = b.build(self.root, self.http, self.now, None, True, log=logged.append,
                                          review=review, listed=listed)
        mine = [e for e in errors if (where and where in e) or re.search(rf"\b{re.escape(mid)}\b", e)]
        self.item(not mine, "The index builds with this entry",
                  "; ".join(md(e) for e in mine[:3]) or "")
        held = [r for r in review if r["id"] == mid]
        skipped = [w.removeprefix(f"{mid}: skipped ") for w in logged if w.startswith(f"{mid}: skipped ")]
        return {"index": index, "held": held, "skipped": skipped, "logged": logged, "listed": listed}

    def newest_release_usable(self, owner: str, repo: str, mid: str, skipped: list[str]) -> None:
        """The build leaves a broken release out and lists an older one: say so, or the author is
        listed on an old version without knowing."""
        tags = re.compile(rf"^(?:{re.escape(mid)}-)?v{b.SEMVER}$")
        newest = next((r["tag_name"] for r in self.gh.releases(owner, repo)
                       if not r.get("draft") and tags.match(r.get("tag_name", ""))), None)
        reason = next((s for s in skipped if newest and s.startswith(f"{newest}: ")), None)
        if reason:
            # The log line is "<tag>: <error>", and most errors name the tag again.
            why = reason.removeprefix(f"{newest}: ").removeprefix(f"{newest}: ")
            self.item(False, f"{mid}: the newest release, {md(newest)}, can be listed",
                      f"{md(why)}. Fix the release, then edit this issue: the bot checks it again.")

    # The forms -----------------------------------------------------------------------------------

    def submit(self, form: dict, user: str) -> dict:
        self.item(checked(form.get("rules")), "The content rules are accepted",
                  "Tick 'My mod follows the content rules' (see CONTENT.md).")
        if form.get("kind", "Mod").strip() == "Modpack":
            return self.submit_pack(form, user)
        self.item(form.get("ai") in AI_ANSWERS, "AI assistance is answered",
                  "Choose Yes or No under AI assistance: did AI tools help make this mod?")
        repo_url = (form.get("repo") or "").strip().removesuffix("/").removesuffix(".git")
        if not self.item(bool(b.REPO_RE.match(repo_url)), "The repository is https://github.com/owner/repo",
                         "Paste the repository's address, such as https://github.com/you/your-mod."):
            return {}
        owner, repo = b.owner_repo(repo_url)
        info = self.gh.api(f"repos/{owner}/{repo}")
        if not self.item(bool(info), "The repository is found",
                         "Check the address. A private repository looks missing too: make it public."):
            return {}
        if not self.item(not info.get("private"), "The repository is public",
                         "Make the repository public: the launcher reads it without an account."):
            return {}
        self.may_push(owner, repo, user)
        confirm = self.confirm
        if self.open_submissions(user) > MAX_OPEN_SUBMISSIONS:
            self.item(False, f"At most {MAX_OPEN_SUBMISSIONS} open submissions per account",
                      "Wait until your other submissions are merged or closed.")
        ids = split_list(form.get("mods"))
        if not self.item(bool(ids), "Mod ids are given", "List the ids of the mods to list, comma-separated."):
            return {}
        entries = self.entries()
        first = None
        danger = False
        for mid in ids:
            try:
                b.check_id(mid, "id")
            except b.EntryError as e:
                self.item(False, f"{md(mid)} is a valid id", md(e))
                continue
            found = self.find_mod(owner, repo, mid)
            if not self.item(found is not None, f"{mid}: openrac-mod.json is found",
                             f"Put {mid}'s openrac-mod.json at the top of the repository or in a folder of its own."):
                continue
            path, manifest = found
            if repo_url != b.SOURCE and not self.item(
                    not trust.reserved_name(mid, manifest.get("name", "")), f"{mid}: the name is free to use",
                    "Ids and names with \"OpenRAC\" are for the mods of OpenRAC/openrac-mods. Pick another."):
                continue
            try:
                b.manifest_fields(manifest, "openrac-mod.json")
                self.item(True, f"{mid}: the manifest is valid")
            except (b.ReleaseError, b.EntryError) as e:
                self.item(False, f"{mid}: the manifest is valid",
                          f"{md(e)}. Check it with the SDK's package_mod.py --check.")
                continue
            old = entries.get(mid)
            same = old is not None and old["repo"] == repo_url
            if not self.item(old is None or same, f"{mid}: the id is free",
                             f"{mid} is already listed from {old['repo'] if old else ''}; pick another id."):
                continue
            first = first or mid
            listing_form = form if mid == first else {k: v for k, v in form.items() if k != "screenshots"}
            if repo_url == b.SOURCE:
                rel = f"{path}/listing.json"
                cur = json.loads((self.root / rel).read_text()) if (self.root / rel).is_file() else {}
                listing = self.listing_fields(listing_form, mid, cur)
                self.write(rel, listing)
            else:
                cur = json.loads((self.root / f"index/{mid}.json").read_text()) if same else {}
                listing = self.listing_fields(listing_form, mid, {k: v for k, v in cur.items()
                                                                  if k in b.LISTING_KEYS})
                self.write(f"index/{mid}.json", {"id": mid, "repo": repo_url, "path": path,
                                                 **{k: v for k, v in listing.items() if k != "id"}})
            res = self.index_check(mid, mid)
            self.newest_release_usable(owner, repo, mid, res["skipped"])
            listed = mid in res["listed"]
            flagged = [h for h in res["held"] if h.get("findings")]
            if flagged:
                danger = True
                self.item(True, f"{mid}: the scan found {', '.join(flagged[0]['findings'])} in {flagged[0]['version']}: "
                                "a maintainer looks at it before this is merged")
            elif res["held"]:
                vs = ", ".join(h["version"] for h in res["held"])
                self.item(True, f"{mid}: releases found; {vs} wait for a maintainer's review "
                                "(native mods from other repositories: 1 h and an approval)")
            else:
                # Say why the build left it out; a missing release is only one reason.
                why = [w.removeprefix(f"{mid}: ") for w in res["logged"]
                       if w.startswith(f"{mid}: ") and ("skipped" in w or "not listed" in w or "not published" in w)]
                self.item(bool(listed) or res["index"] is None, f"{mid}: the index lists a release",
                          "; ".join(md(w) for w in why[:3]) if why else
                          f"Push a tag {mid}-v<version>: the SDK's workflow publishes the archives and SHA256SUMS.")
        auto = False
        if repo_url != b.SOURCE and not danger and not confirm:
            try:
                lists = trust.load_lists(self.root)
                auto = lists["policy"]["selfMerge"]
            except trust.ListError:
                auto = False
            auto = auto and self.author_owns(repo_url)
        return {"id": first or (ids[0] if ids else ""), "title": f"List {', '.join(ids)}", "confirm": confirm,
                "auto": auto}

    def submit_pack(self, form: dict, user: str) -> dict:
        mid = slug(form.get("name"))
        if not self.item(bool(mid) and bool(b.ID_RE.match(mid)), "The modpack has a name",
                         "Give the modpack a name (its id is made from it)."):
            return {}
        entries = self.entries()
        old = entries.get(mid)
        old_entry = old.get("entry", {}) if old else {}
        mine = old is not None and old_entry.get("type") == "pack" and (
            old_entry.get("author") == user or self.permission(*REPO_SLUG.split("/"), user) in MAINTAIN)
        self.item(old is None or mine, f"The id {mid} is free", "Pick another modpack name.")
        requires, bad = [], []
        for part in split_list(form.get("mods")):
            m = re.match(rf"^([a-z0-9-]+)(?:@(>=|=)?({b.SEMVER}))?$", part)
            if not m:
                bad.append(part)
                continue
            item = {"id": m.group(1)}
            if m.group(3):
                item["version"] = (m.group(2) or "=") + m.group(3)
            if m.group(1) not in entries or m.group(1) == mid:
                bad.append(part)
                continue
            requires.append(item)
        self.item(bool(requires) and not bad, "Every mod of the pack is in the index",
                  (f"Not found: {', '.join(md(x) for x in bad)}. " if bad else "") +
                  "List mods of the index as id or id@>=1.0.0.")
        values, bad_lines = setting_lines(form.get("settings"))
        if values or bad_lines:
            problems = [f"{md(x)} is not mod-id.key = value" for x in bad_lines]
            problems += [f"{md(x)} is not a mod of the pack" for x in values if x not in [r["id"] for r in requires]]
            for r in requires:
                if r["id"] in values:
                    try:
                        r["settings"] = b.setting_values(values[r["id"]], r["id"])
                    except b.ReleaseError as e:
                        problems.append(md(e))
            self.item(not problems, "The settings are mod-id.key = value lines for mods of the pack",
                      "; ".join(problems[:5]))
        desc = " ".join((form.get("description") or "").split())
        self.item(0 < len(desc) <= b.MAX_DESCRIPTION, "The description is 1 to 300 characters",
                  "Write a short description of the pack.")
        listing = self.listing_fields({k: v for k, v in form.items() if k not in ("description", "video", "page")}, mid,
                                      {k: v for k, v in old_entry.items() if k in b.LISTING_KEYS})
        versions = sorted(old_entry.get("versions", []), key=lambda v: b.semver_key(v["version"]), reverse=True)
        if not versions or versions[0].get("requires") != requires:
            ver = "1.0.0"
            if versions:  # a changed pack: the next minor version
                major, minor = b.SEMVER_RE.match(versions[0]["version"]).groups()[:2]
                ver = f"{major}.{int(minor) + 1}.0"
            when = b.iso(dt.datetime.fromtimestamp(int(self.now), dt.timezone.utc))
            versions.insert(0, {"version": ver, "released": when, "requires": requires})
        if not self.ok:
            return {"id": mid, "title": f"List the modpack {mid}"}
        self.write(f"index/{mid}.json", {"id": mid, "repo": b.SOURCE, "path": "", "type": "pack",
                                         "name": " ".join(form["name"].split())[:100], "author": user,
                                         "description": desc,
                                         **{k: v for k, v in listing.items() if k not in ("id", "description")},
                                         "versions": versions})
        res = self.index_check(mid, f"index/{mid}.json")
        if any("settings" in r for r in requires):
            # The build drops what the mods' manifests do not take: the launcher would skip it.
            head = f"{mid}: {versions[0]['version']}: setting "
            dropped = [w.removeprefix(head) for w in res["logged"] if w.startswith(head)]
            self.item(not dropped, "Each setting is one its mod has, with a value it takes",
                      "; ".join(md(d) for d in dropped[:5]) + ". See the mod's openrac-mod.json settings.")
        return {"id": mid, "title": f"List the modpack {mid}"}

    def may_push(self, owner: str, repo: str, user: str) -> bool:
        """The checklist line that USER speaks for OWNER/REPO. Unknown: a maintainer confirms it."""
        perm = self.permission(owner, repo, user)
        if perm == "unknown":
            why = (f"{owner}/{repo} has no {FORGEJO_PROOF}" if ON_FORGE
                   else f"Can't check that you can push to {owner}/{repo}")
            self.item(True, f"{why}: a maintainer confirms it")
            self.confirm = f"Maintainer: confirm that @{user} can speak for {owner}/{repo} before merging."
            return True
        if ON_FORGE:
            return self.item(perm in WRITERS, f"{owner}/{repo} names you in {FORGEJO_PROOF}",
                             f"Add the line {user} to {FORGEJO_PROOF} in the repository, or ask its owner to.")
        return self.item(perm in WRITERS, f"You can push to {owner}/{repo}",
                         "Open this issue from an account with write access to the repository, or ask its owner to.")

    def open_submissions(self, user: str) -> int:
        try:
            if ON_FORGE:
                out = run_cmd(["gh", "issue", "list", "--label", "mod-submission", "--state", "open", "--author", user,
                               "--json", "number"], check=False)
                return len(json.loads(out or "[]"))
            found = self.gh.api(f"search/issues?q=repo:{REPO_SLUG}+is:issue+is:open+label:mod-submission+author:{user}")
        except (b.NetError, ValueError):
            return 0
        return int((found or {}).get("total_count", 0))

    def owned(self, mid: str, user: str) -> dict | None:
        """The entry if the user may change it (push access to its repo; for a pack, its author)."""
        e = self.entries().get(mid)
        if not self.item(e is not None, f"{md(mid)} is in the index", "Check the mod id (as on its page)."):
            return None
        if e.get("entry", {}).get("type") == "pack":
            ok = e["entry"].get("author") == user or self.permission(*REPO_SLUG.split("/"), user) in MAINTAIN
        elif ON_FORGE:
            return e if self.may_push(*b.owner_repo(e["repo"]), user) else None
        else:
            ok = self.permission(*b.owner_repo(e["repo"]), user) in WRITERS
        return e if self.item(ok, f"You may change {mid}",
                              "Only someone with write access to the mod's repository (or the pack's author) can.") \
            else None

    def author_owns(self, repo_url: str) -> bool:
        """The issue's author is the personal account that owns the repository: same user id, and the
        repository was not moved or renamed (its owner's login still matches the listed address)."""
        if ON_FORGE:
            return repo_url != b.SOURCE and self.permission(*b.owner_repo(repo_url), self.user) == "write"
        if self.author_id is None or repo_url == b.SOURCE:
            return False
        owner, repo = b.owner_repo(repo_url)
        try:
            info = self.gh.api(f"repos/{owner}/{repo}") or {}
        except b.NetError:
            return False
        o = info.get("owner") or {}
        return o.get("type") == "User" and o.get("id") == self.author_id and \
            str(o.get("login", "")).lower() == owner.lower()

    def self_merge(self, repo_url: str) -> bool:
        """Merge by itself once the checks pass: the policy allows it and the author owns the repository."""
        if self.confirm:
            return False
        try:
            allowed = trust.load_lists(self.root)["policy"]["selfMerge"]
        except trust.ListError:
            return False
        return bool(allowed) and self.author_owns(repo_url)

    def update(self, form: dict, user: str) -> dict:
        mid = (form.get("mod") or "").strip()
        e = self.owned(mid, user)
        if e is None:
            return {"id": mid}
        if e["local"] is not None:
            rel = f"{e['path']}/listing.json"
            self.write(rel, self.listing_fields(form, mid, e["listing"]))
        else:
            rel = f"index/{mid}.json"
            cur = json.loads((self.root / rel).read_text())
            listing = self.listing_fields(form, mid, {k: v for k, v in cur.items() if k in b.LISTING_KEYS})
            self.write(rel, {**cur, **{k: v for k, v in listing.items() if k != "id"}})
        self.index_check(mid, mid)
        return {"id": mid, "title": f"Update the listing of {mid}", "auto": self.self_merge(e["repo"])}

    def removal(self, form: dict, user: str) -> dict:
        mid = (form.get("mod") or "").strip()
        e = self.owned(mid, user)
        if e is None:
            return {"id": mid}
        if not self.item(e["local"] is None, f"{mid} is listed from index/",
                         "Mods kept in this repository are removed by the maintainers: ask in this issue."):
            return {"id": mid}
        self.remove(f"index/{mid}.json")
        self.remove(f"index/media/{mid}")
        self.index_check(mid, None)
        return {"id": mid, "title": f"Remove {mid} from the index", "auto": self.self_merge(e["repo"])}

    def revoke(self, form: dict, user: str) -> dict | None:
        if self.permission(*REPO_SLUG.split("/"), user) not in MAINTAIN:
            return None  # maintainers only: ignored, no comment
        mid = (form.get("mod") or "").strip()
        versions = split_list(form.get("versions"))
        reason = " ".join((form.get("reason") or "").split())
        path = self.root / "index" / "revoked.json"
        current = json.loads(path.read_text()) if path.is_file() else []
        rest = [r for r in current if r.get("id") != mid]
        old = next((r for r in current if r.get("id") == mid), None)
        merged = sorted(set((old or {}).get("versions", [])) | set(versions), key=lambda v: (v != "*", b.semver_key(v)))
        if "*" in merged:
            merged = ["*"]
        new = sorted(rest + [{"id": mid, "versions": merged, "reason": reason}], key=lambda r: r["id"])
        self.write("index/revoked.json", new)
        try:
            b.load_revoked(self.root)
            self.item(True, "The revocation is valid")
        except b.EntryError as e:
            self.item(False, "The revocation is valid", md(e))
        return {"id": mid, "title": f"Revoke {mid} {', '.join(merged)}", "branch": f"revoke/{mid}"}


def check(event: dict, root: Path, http: b.Http, now: float, out: Path, vips=None) -> dict:
    """The read-only half: checks, and the files to change copied into OUT/files."""
    issue = event.get("issue") or {}
    labels = [l.get("name") for l in issue.get("labels", [])]
    result = {"issue": issue.get("number"), "skip": True}
    if event.get("action") == "labeled" and (event.get("label") or {}).get("name") not in FORMS:
        return result
    form_name = next((f for f in FORMS if f in labels), None)
    if form_name is None:
        title = (issue.get("title") or "").strip().lower()
        form_name = next((f for t, f in FORM_TITLES.items() if title.startswith(t)), None)
    if form_name is None or issue.get("state") == "closed":
        return result
    user = (issue.get("user") or {}).get("login", "")
    form = parse_form(issue.get("body") or "", FORMS[form_name])
    bot = Bot(root, http, now, vips)
    bot.author_id = (issue.get("user") or {}).get("id")
    bot.user = user
    try:
        handler = {"mod-submission": bot.submit, "listing-update": bot.update, "mod-removal": bot.removal,
                   "mod-revoke": bot.revoke}[form_name]
        meta = handler(form, user)
    except Exception:  # noqa: BLE001 - the author gets a plain message, the log the traceback
        traceback.print_exc()
        return {**result, "skip": False, "error": True, "form": form_name}
    if meta is None:
        return result
    mid = meta.get("id") or ""
    result.update({"skip": False, "form": form_name, "id": mid, "ok": bot.ok and bool(bot.changed or bot.deleted),
                   "items": bot.items, "media": bot.media_rows, "title": meta.get("title", mid),
                   "branch": meta.get("branch") or f"listing/{mid}", "changed": bot.changed,
                   "deleted": bot.deleted, "confirm": meta.get("confirm") or bot.confirm,
                   "auto": bool(meta.get("auto")),
                   "unchanged": bot.ok and bool(bot.items) and not bot.changed and not bot.deleted})
    for rel in bot.changed:
        dst = out / "files" / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(root / rel, dst)
    return result


# ------------------------------------------------------------------------------------------------
# The comment
# ------------------------------------------------------------------------------------------------

def size(n) -> str:
    if n is None:
        return "—"
    return f"{n / (1024 * 1024):.1f} MB" if n >= 1024 * 1024 else f"{max(1, round(n / 1024))} KB"


def render(result: dict, pr_url: str | None = None, run: str = "") -> str:
    if result.get("error"):
        return (f"{MARKER}\nSomething went wrong on our side (run #{run}). {MAINTAINERS}, please have a look. "
                "You do not need to do anything.")
    if result.get("unchanged"):
        head = "✅ Nothing to change: the listing already says this."
    elif result.get("ok") and pr_url and result.get("auto"):
        head = f"✅ Ready: {pr_url}. You own the repository: it merges by itself once its checks pass."
    elif result.get("ok") and pr_url:
        head = f"✅ Ready: {pr_url}. A maintainer reviews and merges it; the mod is live within the hour."
    else:
        head = "❌ Not yet. Fix the items marked ❌ and edit this issue: the bot checks it again."
    lines = [MARKER, f"**{md(result.get('title', ''))}**", "", head, "", "| | Check | How to fix |", "|---|---|---|"]
    for i in result.get("items", []):
        lines.append(f"| {'✅' if i['ok'] else '❌'} | {md(i['text'])} | {md(i['fix'])} |")
    rows = result.get("media") or []
    if rows:
        lines += ["", "| File | In | Out (1600w AVIF) | Saved | Notes |", "|---|---|---|---|---|"]
        for r in rows:
            saved = f"{round(100 * (1 - r['out'] / r['in']))}%" if r.get("out") and r.get("in") else "—"
            lines.append(f"| {md(r['file'])} | {size(r['in']) if r['in'] else '—'} | {size(r.get('out'))} | {saved} "
                         f"| {md('; '.join(r.get('notes') or []))} |")
    return "\n".join(lines) + "\n"


# ------------------------------------------------------------------------------------------------
# The write half: git and gh
# ------------------------------------------------------------------------------------------------

def own_permission(user: str) -> str:
    """USER's rights on this repository (Forgejo with BOT_FORGE, else GitHub as the GitHub App)."""
    out = run_cmd(["gh", "api", f"repos/{{owner}}/{{repo}}/collaborators/{user}/permission"], check=False)
    if not out:
        # Forgejo shows another user's rights only to a repository admin.
        print(f"warning: could not read {user}'s rights on this repository; the bot needs admin rights to",
              file=sys.stderr)
    try:
        d = json.loads(out or "{}") or {}
    except ValueError:
        return "none"
    if not isinstance(d, dict):
        return "none"
    return d.get("role_name") or d.get("permission") or "none"


def run_cmd(args: list[str], input: str | None = None, check: bool = True) -> str:
    if ON_FORGE and args[:1] == ["gh"]:
        args = [sys.executable, str(Path(__file__).resolve().parent / "forge_gh.py"), *args[1:]]
    r = subprocess.run(args, input=input, capture_output=True, text=True, check=False)
    if check and r.returncode:
        raise subprocess.CalledProcessError(r.returncode, args, r.stdout, r.stderr)
    return r.stdout


def upsert_comment(issue: int, body: str, run=run_cmd) -> None:
    comments = json.loads(run(["gh", "api", f"repos/{{owner}}/{{repo}}/issues/{issue}/comments?per_page=100"]) or "[]")
    mine = [c for c in comments if MARKER in (c.get("body") or "")]
    if mine:
        run(["gh", "api", "-X", "PATCH", f"repos/{{owner}}/{{repo}}/issues/comments/{mine[-1]['id']}",
             "-f", f"body={body}"])
    else:
        run(["gh", "issue", "comment", str(issue), "--body-file", "-"], input=body)


def ensure_labels(run=run_cmd) -> None:
    """Create the labels the forms and the bot need. A form whose label is missing opens the issue
    without it, and the bot then never sees the issue."""
    have = {l.get("name") for l in json.loads(run(["gh", "label", "list", "--limit", "200", "--json", "name"],
                                                  check=False) or "[]")}
    for name, color in LABELS.items():
        if name not in have:
            run(["gh", "label", "create", name, "--color", color], check=False)


def apply(result: dict, files: Path, repo: Path, run=run_cmd, run_id: str = "") -> int:
    if result.get("skip"):
        return 0
    ensure_labels(run)
    issue = result["issue"]
    pr_url = None
    if result.get("ok"):
        for rel in result["deleted"]:
            (repo / rel).unlink(missing_ok=True)
        for rel in result["changed"]:
            if not safe_rel(rel):
                raise Unexpected(f"refusing path {rel}")
            (repo / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(files / rel, repo / rel)
        branch = result["branch"]
        git = ["git", "-C", str(repo)]
        run(["gh", "auth", "setup-git"])
        run(git + ["config", "user.name", BOT_NAME])
        run(git + ["config", "user.email", BOT_EMAIL])
        run(git + ["switch", "-C", branch])
        run(git + ["add", "-A", "--", *sorted(set(result["changed"] + result["deleted"]))])
        run(git + ["commit", "-m", f"feat(index): {result['title']}"[:100]])
        run(git + ["push", "--force", "origin", f"HEAD:refs/heads/{branch}"])
        prs = json.loads(run(["gh", "pr", "list", "--head", branch, "--state", "open", "--json", "url"]) or "[]")
        body = (f"From #{issue}, checked by the listing bot. {MAINTAINERS}, please review." if ON_FORGE else
                f"From #{issue}, checked by the listing bot. {MAINTAINERS}, please review.\n\nCloses #{issue}")
        if result.get("confirm"):
            body += f"\n\n{result['confirm']}"
        if prs:
            pr_url = prs[0]["url"]
        else:
            pr_url = run(["gh", "pr", "create", "--base", "master", "--head", branch, "--title",
                          result["title"][:100], "--body", body]).strip()
        if result.get("auto"):
            # The repository's owner asked for it: merged once CI passes (policy selfMerge).
            run(["gh", "pr", "merge", pr_url, "--auto", "--squash"], check=False)
    upsert_comment(issue, render(result, pr_url, run_id), run)
    return 0


def safe_rel(rel: str) -> bool:
    parts = rel.split("/")
    return bool(rel) and not rel.startswith("/") and ".." not in parts and not rel.startswith(".git")


def push_master(repo: Path, paths: list[str], message: str, branch: str, run=run_cmd, write=None,
                closes: str = "") -> str:
    """Commits to master. Master moves often, so a refused push is retried on the new master, where
    `write()` makes the change again (False: it is already there). Last resort: a pull request."""
    git = ["git", "-C", str(repo)]
    run(["gh", "auth", "setup-git"])
    run(git + ["config", "user.name", BOT_NAME])
    run(git + ["config", "user.email", BOT_EMAIL])
    for attempt in range(4):
        if attempt:
            try:
                run(git + ["fetch", "origin", "master"])
                run(git + ["reset", "--hard", "FETCH_HEAD"])
            except subprocess.CalledProcessError:
                break
        if write is not None and not write():
            return "master"
        run(git + ["add", "--", *paths])
        run(git + ["commit", "-m", message])
        try:
            run(git + ["push", "origin", "HEAD:refs/heads/master"])
            return "master"
        except subprocess.CalledProcessError:
            if write is None:
                break
    run(git + ["push", "--force", "origin", f"HEAD:refs/heads/{branch}"])
    prs = json.loads(run(["gh", "pr", "list", "--head", branch, "--state", "open", "--json", "url"]) or "[]")
    if prs:
        return prs[0]["url"]
    body = "Opened by the index bot: master did not take a direct push."
    if closes:
        body = f"From #{closes}. {body}" if ON_FORGE else f"{body}\n\nCloses #{closes}"
    return run(["gh", "pr", "create", "--base", "master", "--head", branch, "--title", message,
                "--body", body]).strip()


# ------------------------------------------------------------------------------------------------
# Cool-down: review issues and approvals
# ------------------------------------------------------------------------------------------------

def review_title(item: dict) -> str:
    return f"Review {item['id']} {item['version']}"


SCAN_TITLE = binary_scan.TITLE
REVIEW_BY_HAND = "review by hand"


scan_release = b.scan_release


def scan_section(item: dict, http) -> str:
    """The review issue's account of what the new libraries can do, and what is new in them."""
    try:
        new = scan_release(item["repo"], item["tag"], item["platforms"], http)
        prev = item.get("previous")
        old = scan_release(item["repo"], prev["tag"], prev["platforms"], http) if prev else None
    except Exception as err:  # noqa: BLE001 - a scan that fails must not stop the review issue
        return f"{SCAN_TITLE}\n\nThe scan failed ({err.__class__.__name__}): {REVIEW_BY_HAND}.\n"
    if new is None:
        return f"{SCAN_TITLE}\n\nThe archives could not be downloaded for the scan: {REVIEW_BY_HAND}.\n"
    text = binary_scan.report(new, old)
    if prev:
        text += f"\nCompared with {prev['version']}" + ("." if old else f", whose archives could not be downloaded: {REVIEW_BY_HAND}.") + "\n"
    return text


def kept_scan(body: str | None, item: dict) -> str | None:
    """The scan an issue already shows, when it was made from these very archives and finished."""
    if not body or reviewed_hashes(body) != b.archive_hashes(item):
        return None
    # From the end: the changelog above it is the author's text and may hold the same words.
    end = body.rfind(f"{MAINTAINERS}: to approve")
    start = body.rfind(SCAN_TITLE, 0, max(end, 0))
    if start < 0 or end < 0:
        return None
    scan = body[start:end].rstrip("\n") + "\n"
    return None if REVIEW_BY_HAND in scan else scan


def review_body(item: dict, scan: str = "") -> str:
    fence = "~" * max(4, max((len(x) for x in re.findall(r"~+", item.get("changelog", ""))), default=0) + 1)
    rows = "\n".join(f"| {p} | `{v['asset']}` | `{v['sha256']}` | {v['size']} |"
                     for p, v in item["platforms"].items())
    return (f"A new version of an external native mod waits for review before players get it.\n\n"
            f"- Mod: `{item['id']}` ({md(item.get('name', ''))}), {item['repo']}\n"
            f"- Release: {item['repo']}/releases/tag/{item['tag']} ({item['released']})\n\n"
            f"| Platform | Archive | SHA-256 | Bytes |\n|---|---|---|---|\n{rows}\n\n"
            f"Changelog:\n\n{fence}\n{item.get('changelog', '')}\n{fence}\n\n"
            f"{scan}{chr(10) if scan else ''}"
            f"{MAINTAINERS}: to approve, apply the label `approved`. It is published 1 h after its release, "
            f"and only with these exact archives.\n\n"
            f"{REVIEW_MARK}{json.dumps({'sha256': b.archive_hashes(item)}, sort_keys=True)} -->\n")


REVIEW_MARK = "<!-- openrac-review "


def reviewed_hashes(body: str | None) -> dict | None:
    """The archive hashes a review issue shows, from its last line (the bot writes it; the changelog
    above it is the author's text, so only the last line counts)."""
    lines = (body or "").strip().splitlines()
    last = lines[-1] if lines else ""
    if not (last.startswith(REVIEW_MARK) and last.endswith(" -->")):
        return None
    try:
        data = json.loads(last[len(REVIEW_MARK):-4])
    except ValueError:
        return None
    sha = data.get("sha256") if isinstance(data, dict) else None
    ok = isinstance(sha, dict) and sha and all(p in b.PLATFORMS and isinstance(h, str) and b.HEX64.match(h)
                                              for p, h in sha.items())
    return sha if ok else None


def review(items: list[dict], run=run_cmd, http=None) -> int:
    http = http or b.Http()
    run(["gh", "label", "create", "mod-review", "--color", "FBCA04", "--description",
         "A mod version waits for review", "--force"], check=False)
    for item in items:
        title = review_title(item)
        found = json.loads(run(["gh", "issue", "list", "--label", "mod-review", "--state", "all", "--search",
                                f"\"{title}\" in:title", "--json", "number,title,state,body"]) or "[]")
        same = [i for i in found if i["title"] == title]
        # The archives are downloaded for the scan once: while they stay the same, the issue keeps it.
        scan = kept_scan(same[0].get("body"), item) if same else None
        body = review_body(item, scan if scan is not None else scan_section(item, http))
        if not same:
            run(["gh", "issue", "create", "--title", title, "--label", "mod-review", "--body-file", "-"], input=body)
            continue
        num, was = str(same[0]["number"]), reviewed_hashes(same[0].get("body"))
        changed = was is not None and was != b.archive_hashes(item)
        if same[0]["state"] == "OPEN":
            run(["gh", "issue", "edit", num, "--body-file", "-"], input=body)
            if changed:
                run(["gh", "issue", "edit", num, "--remove-label", "approved"], check=False)
                run(["gh", "issue", "comment", num, "--body",
                     "The release's archives changed while this issue was open. Review them again."])
        elif item.get("changed") and changed:
            # Approved, then the author replaced an archive: it is not published until reviewed again.
            # Only once per change: a maintainer who closes it again (rejected) is not asked every hour.
            run(["gh", "issue", "reopen", num])
            run(["gh", "issue", "edit", num, "--remove-label", "approved", "--body-file", "-"], input=body)
            run(["gh", "issue", "comment", num, "--body",
                 f"{MAINTAINERS}: the release's archives changed after they were approved. "
                 "Players keep the last published version until this one is reviewed again."])
    return 0


def approve(event: dict, repo: Path, http: b.Http, run=run_cmd) -> int:
    issue = event.get("issue") or {}
    labels = [l.get("name") for l in issue.get("labels", [])]
    if (event.get("label") or {}).get("name") != "approved" or "mod-review" not in labels:
        return 0
    m = re.match(rf"^Review ([a-z0-9]+(?:-[a-z0-9]+)*) ({b.SEMVER})$", issue.get("title", ""))
    if not m:
        return 0
    sender = (event.get("sender") or {}).get("login", "")
    bot = Bot(repo, http, time.time())
    num = str(issue["number"])
    if bot.permission(*REPO_SLUG.split("/"), sender) not in MAINTAIN:
        run(["gh", "issue", "comment", num, "--body", "Only maintainers can approve a version."])
        run(["gh", "issue", "edit", num, "--remove-label", "approved"], check=False)
        return 0
    mid, version = m.group(1), m.group(2)
    sha = reviewed_hashes(issue.get("body"))
    if sha is None:
        run(["gh", "issue", "comment", num, "--body",
             "This issue shows no archive hashes yet. Apply the label again after the next index build."])
        run(["gh", "issue", "edit", num, "--remove-label", "approved"], check=False)
        return 0
    path = repo / "index" / "approved.json"
    item = {"version": version, "sha256": sha}

    def write() -> bool:
        data = json.loads(path.read_text()) if path.is_file() else {}
        have = data.get(mid, [])
        if item in have:
            return False
        rest = [a for a in have if (a["version"] if isinstance(a, dict) else a) != version]
        data[mid] = sorted(rest + [item], key=lambda a: b.semver_key(a["version"] if isinstance(a, dict) else a))
        path.write_text(json.dumps(dict(sorted(data.items())), indent=2) + "\n")
        return True

    where = push_master(repo, ["index/approved.json"], f"chore(index): approve {mid} {version}",
                        f"approve/{mid}-{version}", run, write, num)
    if where == "master":
        run(["gh", "workflow", "run", "index.yml", "--ref", "master"], check=False)
        run(["gh", "issue", "close", num, "--comment",
             f"Approved by {sender}: published at the next index build, 1 h after its release at the earliest."])
    else:
        run(["gh", "issue", "comment", num, "--body", f"Approved by {sender}; merge {where} to publish it."])
    return 0


# ------------------------------------------------------------------------------------------------
# Held for review: the scan found something dangerous in a new version
# ------------------------------------------------------------------------------------------------

HELD_MARK = "<!-- openrac-held "


def held_title(item: dict) -> str:
    return f"Held: {item['id']} {item['version']}"


def held_body(item: dict, scan: str) -> str:
    found = "\n".join(f"- {md(f)}" for f in item["findings"])
    return (f"The scan of a new version found something that needs a person. The version is not published, "
            f"and the mod is hidden on the site and in the launcher until this is answered. Players who have "
            f"an earlier version keep it, with no update.\n\n"
            f"- Mod: `{item['id']}` ({md(item.get('name', ''))}), {item['repo']}\n"
            f"- Release: {item['repo']}/releases/tag/{item['tag']} ({item['released']})\n\n"
            f"Found:\n\n{found}\n\n{scan}\n"
            f"{MAINTAINERS}: label `cleared` if these findings are fine for this mod (the version is published at "
            f"the next index build, and later versions with the same findings pass), or `revoke` to pull this "
            f"version.\n\n"
            f"{HELD_MARK}{json.dumps({'findings': item['findings']})} -->\n")


def held_findings(body: str | None) -> list[str] | None:
    """The findings a held issue shows, from its last line (written by the bot)."""
    lines = (body or "").strip().splitlines()
    last = lines[-1] if lines else ""
    if not (last.startswith(HELD_MARK) and last.endswith(" -->")):
        return None
    try:
        data = json.loads(last[len(HELD_MARK):-4])
    except ValueError:
        return None
    f = data.get("findings") if isinstance(data, dict) else None
    return f if isinstance(f, list) and f and all(isinstance(x, str) for x in f) else None


def held(data: dict, run=run_cmd, http=None) -> int:
    """Opens or updates one issue per held version (label `held`). With policy review "scan", the
    open review issues of the old per-version review are closed: their versions publish by themselves."""
    http = http or b.Http()
    run(["gh", "label", "create", "held", "--color", "D93F0B", "--description",
         "The scan found something in a mod version: a maintainer clears or revokes it", "--force"], check=False)
    for item in data.get("held", []):
        title = held_title(item)
        found = json.loads(run(["gh", "issue", "list", "--label", "held", "--state", "all", "--search",
                                f"\"{title}\" in:title", "--json", "number,title,state,body"]) or "[]")
        same = [i for i in found if i["title"] == title]
        if same and held_findings(same[0].get("body")) == item["findings"]:
            continue  # already says this; a closed one was answered
        body = held_body(item, scan_section(item, http))
        if same:
            run(["gh", "issue", "edit", str(same[0]["number"]), "--body-file", "-"], input=body)
            if same[0]["state"] != "OPEN":
                run(["gh", "issue", "reopen", str(same[0]["number"])])
        else:
            run(["gh", "issue", "create", "--title", title, "--label", "held", "--body-file", "-"], input=body)
    if (data.get("policy") or {}).get("review") == "scan":
        open_reviews = json.loads(run(["gh", "issue", "list", "--label", "mod-review", "--state", "open",
                                       "--json", "number"]) or "[]")
        for i in open_reviews:
            run(["gh", "issue", "close", str(i["number"]), "--comment",
                 "Versions are no longer reviewed one by one: this one is published after 1 h and the automatic "
                 "checks. A dangerous finding of the scan opens a `held` issue instead."])
    return 0


def answer_held(event: dict, repo: Path, http: b.Http, run=run_cmd) -> int:
    """A maintainer's `cleared` or `revoke` label on a held issue."""
    issue = event.get("issue") or {}
    name = (event.get("label") or {}).get("name")
    m = re.match(rf"^Held: ([a-z0-9]+(?:-[a-z0-9]+)*) ({b.SEMVER})$", issue.get("title", ""))
    if name not in ("cleared", "revoke") or not m:
        return 0
    sender = (event.get("sender") or {}).get("login", "")
    num = str(issue["number"])
    if Bot(repo, http, time.time()).permission(*REPO_SLUG.split("/"), sender) not in MAINTAIN:
        run(["gh", "issue", "comment", num, "--body", "Only maintainers can answer a held version."])
        run(["gh", "issue", "edit", num, "--remove-label", name], check=False)
        return 0
    mid, version = m.group(1), m.group(2)
    findings = held_findings(issue.get("body"))
    if name == "cleared":
        if findings is None:
            run(["gh", "issue", "comment", num, "--body", "This issue shows no findings. Apply the label again "
                                                         "after the next index build."])
            run(["gh", "issue", "edit", num, "--remove-label", name], check=False)
            return 0
        path, rel = repo / "index" / "cleared.json", "index/cleared.json"

        def write() -> bool:
            data = json.loads(path.read_text()) if path.is_file() else {}
            have = data.get(mid, [])
            if all(f in have for f in findings):
                return False
            data[mid] = sorted(set(have) | set(findings))
            path.write_text(json.dumps(dict(sorted(data.items())), indent=2) + "\n")
            return True
        message, done = f"chore(index): clear {mid}'s scan findings", "Cleared"
    else:
        path, rel = repo / "index" / "revoked.json", "index/revoked.json"

        def write() -> bool:
            data = json.loads(path.read_text()) if path.is_file() else []
            item = {"id": mid, "versions": [version], "reason": "The scan found something a maintainer did not clear."}
            if any(r.get("id") == mid and version in r.get("versions", []) for r in data):
                return False
            data.append(item)
            path.write_text(json.dumps(sorted(data, key=lambda r: r["id"]), indent=2) + "\n")
            return True
        message, done = f"chore(index): revoke {mid} {version}", "Revoked"
    where = push_master(repo, [rel], message, f"held/{mid}-{version}", run, write, num)
    if where == "master":
        run(["gh", "workflow", "run", "index.yml", "--ref", "master"], check=False)
        run(["gh", "issue", "close", num, "--comment", f"{done} by {sender}: the next index build follows it."])
    else:
        run(["gh", "issue", "comment", num, "--body", f"{done} by {sender}; merge {where} to apply it."])
    return 0


# ------------------------------------------------------------------------------------------------
# Discussions: one per mod, numbers in index/discussions.json
# ------------------------------------------------------------------------------------------------

CATEGORY_QUERY = """query($owner: String!, $name: String!) {
  repository(owner: $owner, name: $name) {
    id hasDiscussionsEnabled
    discussionCategories(first: 50) { nodes { id name } }
    discussions(first: 100, orderBy: {field: CREATED_AT, direction: DESC}) { nodes { number title } }
  }
}"""
CREATE = """mutation($repo: ID!, $cat: ID!, $title: String!, $body: String!) {
  createDiscussion(input: {repositoryId: $repo, categoryId: $cat, title: $title, body: $body}) {
    discussion { number }
  }
}"""


def graphql(query: str, run=run_cmd, **variables) -> dict:
    args = ["gh", "api", "graphql", "-f", f"query={query}"]
    for k, v in variables.items():
        args += ["-F" if isinstance(v, int) else "-f", f"{k}={v}"]
    return json.loads(run(args))["data"]


def discussions(index: dict, repo: Path, run=run_cmd, category: str = "Mods") -> int:
    owner, name = REPO_SLUG.split("/")
    try:
        d = graphql(CATEGORY_QUERY, run, owner=owner, name=name)["repository"]
    except (subprocess.CalledProcessError, KeyError, ValueError, TypeError) as e:
        print(f"warning: discussions: cannot read the repository ({e}); skipped", file=sys.stderr)
        return 0
    if not d.get("hasDiscussionsEnabled"):
        print("warning: Discussions are off for this repository; no Discussion made", file=sys.stderr)
        return 0
    cat = next((c["id"] for c in d["discussionCategories"]["nodes"] if c["name"] == category), None)
    if cat is None:
        print(f"warning: no Discussion category {category!r}; no Discussion made", file=sys.stderr)
        return 0
    path = repo / "index" / "discussions.json"
    numbers = json.loads(path.read_text()) if path.is_file() else {}
    existing = {}
    for n in d["discussions"]["nodes"]:
        m = re.search(r"\(([a-z0-9-]+)\)$", n["title"])
        if m:
            existing.setdefault(m.group(1), n["number"])
    changed = False
    for mod in index["mods"]:
        if mod.get("discussion") or numbers.get(mod["id"]):
            continue
        number = existing.get(mod["id"])
        if number is None:
            body = (f"Questions, ideas and feedback about **{md(mod['name'])}**. Mod page: {SITE}{mod['id']}\n\n"
                    "Bugs go to the mod's own tracker, linked on its page.")
            number = graphql(CREATE, run, repo=d["id"], cat=cat, title=f"{mod['name']} ({mod['id']})",
                             body=body)["createDiscussion"]["discussion"]["number"]
        numbers[mod["id"]] = number
        changed = True
    if changed:
        def write() -> bool:
            now = json.loads(path.read_text()) if path.is_file() else {}
            path.write_text(json.dumps(dict(sorted({**now, **numbers}.items())), indent=2) + "\n")
            return True

        push_master(repo, ["index/discussions.json"], "chore(index): discussion numbers", "index/discussions",
                    run, write)
    return 0


# ------------------------------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check")
    c.add_argument("--event", type=Path, required=True)
    c.add_argument("--out", type=Path, required=True)
    c.add_argument("--offline", type=Path)
    a = sub.add_parser("apply")
    a.add_argument("--event", type=Path, required=True)
    a.add_argument("--result", type=Path, required=True)
    p = sub.add_parser("approve")
    p.add_argument("--event", type=Path, required=True)
    r = sub.add_parser("review")
    r.add_argument("--file", type=Path, required=True)
    h = sub.add_parser("held")
    h.add_argument("--file", type=Path, required=True)
    d = sub.add_parser("discussions")
    d.add_argument("--index", type=Path, required=True, action="append", help="index.json, maps.json (repeat)")
    args = ap.parse_args(argv)
    run_id = os.environ.get("GITHUB_RUN_ID", "?")
    http = b.Offline(args.offline) if getattr(args, "offline", None) else b.Http(os.environ.get("GITHUB_TOKEN"))
    if args.cmd == "check":
        event = json.loads(args.event.read_text())
        args.out.mkdir(parents=True, exist_ok=True)
        result = check(event, ROOT, http, time.time(), args.out, media.run_vips if media.have_vips() else None)
        (args.out / "result.json").write_text(json.dumps(result, indent=1, ensure_ascii=False))
        print(json.dumps({k: result.get(k) for k in ("issue", "form", "id", "ok", "skip", "error")}))
        return 0
    if args.cmd == "apply":
        event = json.loads(args.event.read_text())
        number = (event.get("issue") or {}).get("number")
        path = args.result / "result.json"
        result = json.loads(path.read_text()) if path.is_file() else {"issue": number, "error": True}
        try:
            return apply(result, args.result / "files", ROOT, run_id=run_id)
        except Exception:  # noqa: BLE001
            traceback.print_exc()
            upsert_comment(number, render({"error": True}, run=run_id))
            return 1
    if args.cmd == "approve":
        event = json.loads(args.event.read_text())
        if (event.get("label") or {}).get("name") in ("cleared", "revoke"):
            return answer_held(event, ROOT, http)
        return approve(event, ROOT, http)
    if args.cmd == "held":
        return held(json.loads(args.file.read_text()) if args.file.is_file() else {})
    if args.cmd == "review":
        return review(json.loads(args.file.read_text()) if args.file.is_file() else [])
    mods = [m for f in args.index if f.is_file() for m in json.loads(f.read_text()).get("mods", [])]
    return discussions({"mods": mods}, ROOT)


if __name__ == "__main__":
    sys.exit(main())
