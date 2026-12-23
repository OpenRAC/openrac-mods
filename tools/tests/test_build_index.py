# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""tools/build_index.py against recorded GitHub and Forgejo responses (fixtures/github, made by make_fixtures.py)."""
from __future__ import annotations

import datetime as dt
import email.message
import io
import json
import os
import re
import shutil
import sys
import tempfile
import unittest
import urllib.error
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
import build_index as b  # noqa: E402

FIXTURE = HERE / "fixtures" / "github"
OWN_RAW = f"{b.FORGE}/api/v1/repos/OpenRAC/openrac-mods/raw"  # this repository's files, on Forgejo
SHARED = TOOLS / "fixtures" / "index" / "index.json"
NOW = 1793440800  # 2026-10-31T10:00:00Z


class Fixture:
    """A writable copy of the fixture, so a test can break one thing."""

    def __init__(self):
        self.dir = Path(tempfile.mkdtemp()) / "github"
        shutil.copytree(FIXTURE, self.dir)
        self.repo = self.dir / "repo"
        self.routes = json.loads((self.dir / "routes.json").read_text())

    def route(self, url, data, **extra):
        name = f"extra/{len(self.routes)}.json"
        (self.dir / "extra").mkdir(exist_ok=True)
        (self.dir / name).write_text(json.dumps(data))
        self.routes[url] = {"file": name, **extra}
        (self.dir / "routes.json").write_text(json.dumps(self.routes))

    def raw(self, url, text):
        name = f"extra/{len(self.routes)}.md"
        (self.dir / "extra").mkdir(exist_ok=True)
        (self.dir / name).write_text(text)
        self.routes[url] = name
        (self.dir / "routes.json").write_text(json.dumps(self.routes))

    def edit(self, rel, change):
        path = self.repo / rel
        d = json.loads(path.read_text()) if path.exists() else {}
        change(d)
        path.write_text(json.dumps(d))

    def build(self, check=False, out=None, now=NOW):
        warnings = []
        index, errors, _ = b.build(self.repo, b.Offline(self.dir), now, out, check, log=warnings.append)
        return index, errors, warnings

    def close(self):
        shutil.rmtree(self.dir.parent)


def mod(index, mid):
    return next(m for m in index["mods"] if m["id"] == mid)


# Settings for button-swap's manifest, for the packs' values.
SETTINGS = [
    {"key": "layout", "name": "Layout", "type": "choice", "default": "normal",
     "choices": [{"value": "normal", "name": "Normal"}, {"value": "swapped", "name": "Swapped"}]},
    {"key": "hold", "name": "Hold", "type": "bool", "default": False},
    {"key": "speed", "name": "Speed", "type": "int", "default": 1, "min": 0, "max": 5},
]


class Builder(unittest.TestCase):
    def setUp(self):
        self.fx = Fixture()

    def tearDown(self):
        self.fx.close()

    def test_offline_fixture(self):
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertEqual([m["id"] for m in index["mods"]],
                         ["button-swap", "camera-base", "ext-hud", "lock-strafe", "starter-pack"])
        ls = mod(index, "lock-strafe")
        self.assertEqual([v["version"] for v in ls["versions"]], ["2.0.0-beta.1", "1.1.0"])
        self.assertEqual((ls["type"], ls["path"], ls["featured"]), ("native", "lock-strafe", True))
        self.assertEqual(ls["recommends"], ["camera-base"])
        self.assertEqual(ls["suggests"], ["ext-hud"])
        self.assertLessEqual(len(ls["description"]), 300)
        self.assertEqual(ls["readme"], "# Lock-strafe\n\nStrafe as in the later games.\n")
        self.assertEqual(ls["created"], min(v["released"] for v in ls["versions"]))
        self.assertEqual(ls["updated"], "2026-10-20T12:00:00Z")
        self.assertEqual(ls["links"], {"bugs": f"{b.SOURCE}/issues",
                                       "discord": "https://discord.gg/example"})

    def test_manifest_becomes_version(self):
        index, _, _ = self.fx.build()
        v = next(v for v in mod(index, "lock-strafe")["versions"] if v["version"] == "1.1.0")
        self.assertEqual(v["api"], "1.0")
        self.assertEqual(v["requires"], [{"id": "camera-base", "version": ">=1.0.0"}])
        self.assertEqual(v["conflicts"], [{"id": "button-swap", "reason": "both take L2 and R2"}])
        self.assertEqual(v["hooks"], ["rac1.pad.process_report"])
        self.assertEqual(v["tag"], "lock-strafe-v1.1.0")
        self.assertEqual(list(v["platforms"]), ["linux-x86_64", "windows-x86_64", "macos-arm64"])
        self.assertEqual(v["files"][0], "openrac-mod.json")
        self.assertIn("lib/windows-x86_64/lock_strafe.dll", v["files"])
        self.assertEqual(v["size"], max(p["size"] for p in v["platforms"].values()))
        sums = b.parse_sums((FIXTURE / "assets/lock-strafe-v1.1.0/SHA256SUMS.bin").read_bytes())
        for p in v["platforms"].values():
            self.assertEqual(p["sha256"], sums[p["asset"]])
        bs = mod(index, "button-swap")["versions"][0]
        self.assertEqual((list(bs["platforms"]), bs["files"]), (["any"], ["openrac-mod.json", "main.luau"]))
        cb = mod(index, "camera-base")
        self.assertEqual((cb["type"], cb["versions"][0]["api"], cb["path"]), ("data", None, "camera-data"))
        ext = mod(index, "ext-hud")
        self.assertEqual((ext["versions"][0]["tag"], ext["repo"]), ("v0.2.0", "https://github.com/someone/ext-hud"))
        pack = mod(index, "starter-pack")
        self.assertEqual((pack["type"], pack["versions"][0]["tag"], pack["versions"][0]["platforms"]), ("pack", "", {}))

    def test_a_deleted_release_keeps_its_downloads(self):
        api = f"{b.FORGE}/api/v1/repos/OpenRAC/openrac-mods/releases?limit=50&page=1"
        rels = json.loads((self.fx.dir / self.fx.routes[api]).read_text())
        out = Path(tempfile.mkdtemp())
        try:
            first, _, _ = self.fx.build(out=out)
            stats = json.loads((out / "stats.json").read_text())
            self.assertEqual(stats["carried"], {})
            gone = stats["releases"]["lock-strafe-v1.1.0"]
            self.assertGreater(gone, 0)
            # CI deleted lock-strafe 1.1.0, and GitHub counted 1000 downloads before the move.
            (self.fx.dir / "stats-moved.json").write_text(json.dumps(dict(stats, carried={"lock-strafe": 1000})))
            self.fx.routes[b.MEDIA_BASE + "stats.json"] = "stats-moved.json"
            self.fx.route(api, [r for r in rels if r["tag_name"] != "lock-strafe-v1.1.0"])
            second, _, _ = self.fx.build(out=out)
            stats = json.loads((out / "stats.json").read_text())
            self.assertEqual(stats["carried"], {"lock-strafe": 1000 + gone})
            self.assertNotIn("lock-strafe-v1.1.0", stats["releases"])
            self.assertEqual(mod(second, "lock-strafe")["downloads"], mod(first, "lock-strafe")["downloads"] + 1000)
            self.assertEqual(mod(second, "button-swap")["downloads"], mod(first, "button-swap")["downloads"])
        finally:
            shutil.rmtree(out)

    def test_a_copied_release_keeps_its_first_date(self):
        prev, _, _ = self.fx.build()
        mod(prev, "lock-strafe")["versions"][0]["released"] = "2026-01-02T03:04:05Z"
        self.fx.route(b.MEDIA_BASE + "index.json", prev)
        index, _, _ = self.fx.build(now=NOW + 60)
        self.assertEqual(mod(index, "lock-strafe")["versions"][0]["released"], "2026-01-02T03:04:05Z")

    def test_an_entry_written_before_the_move_is_this_repositorys(self):
        self.fx.edit("index/starter-pack.json", lambda d: d.update(repo=b.OLD_SOURCE))
        index, errors, _ = self.fx.build()
        self.assertEqual(errors, [])
        self.assertEqual(mod(index, "starter-pack")["repo"], b.SOURCE)

    def test_ports_fall_back_to_github(self):
        stable = f"{b.FORGE}/OpenRAC/OpenRAC/releases/download/launcher-stable/latest.json"
        self.fx.routes["https://github.com/OpenRAC/OpenRAC/releases/latest/download/latest.json"] = self.fx.routes.pop(stable)
        (self.fx.dir / "routes.json").write_text(json.dumps(self.fx.routes))
        index, errors, _ = self.fx.build()
        self.assertEqual(errors, [])
        self.assertEqual(index["ports"]["stable"]["launcher"], "0.10.1")

    def test_pack_downloads_from_its_own_files(self):
        api = f"{b.FORGE}/api/v1/repos/OpenRAC/openrac-mods/releases?limit=50&page=1"
        route = self.fx.routes[api]
        rels = json.loads((self.fx.dir / (route["file"] if isinstance(route, dict) else route)).read_text())
        rels.append({"tag_name": b.INDEX_TAG, "draft": False, "prerelease": True, "assets": [
            {"name": "pack-starter-pack-1.0.0.json", "download_count": 7},
            {"name": "pack-starter-pack-0.9.0.json", "download_count": 3},
            {"name": "details-starter-pack.json", "download_count": 50}]})
        self.fx.route(api, rels)
        out = Path(tempfile.mkdtemp())
        try:
            index, _, _ = self.fx.build(out=out)
            pack = mod(index, "starter-pack")
            self.assertEqual(pack["downloads"], 10)
            name = pack["versions"][0]["file"]
            self.assertEqual(name, f"pack-starter-pack-{pack['versions'][0]['version']}.json")
            got = json.loads((out / "packs" / name).read_text())
            self.assertEqual([r["id"] for r in got["requires"]], [r["id"] for r in pack["versions"][0]["requires"]])
            self.assertNotIn("file", mod(index, "button-swap")["versions"][0])
        finally:
            shutil.rmtree(out)

    def test_prerelease_from_flag_and_suffix(self):
        index, _, _ = self.fx.build()
        ls = {v["version"]: v["prerelease"] for v in mod(index, "lock-strafe")["versions"]}
        self.assertEqual(ls, {"2.0.0-beta.1": True, "1.1.0": False})
        bs = {v["version"]: v["prerelease"] for v in mod(index, "button-swap")["versions"]}
        self.assertEqual(bs, {"1.1.0": True, "1.0.0": False})

    def test_broken_release_skips_only_that_version(self):
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertNotIn("1.2.0", [v["version"] for v in mod(index, "lock-strafe")["versions"]])
        self.assertTrue(any("lock-strafe-v1.2.0" in w and "SHA256SUMS" in w for w in warnings))

    def edit_release(self, tag, change):
        path = self.fx.dir / "api/openrac-mods/releases-1.json"
        rels = json.loads(path.read_text())
        change(next(r for r in rels if r["tag_name"] == tag))
        path.write_text(json.dumps(rels))

    def test_digest_is_enough_without_sums(self):
        tag = "lock-strafe-v1.1.0"
        kept = {}

        def drop_sums(rel):
            rel["assets"] = [a for a in rel["assets"] if a["name"] != "SHA256SUMS"]
            kept.update({a["name"]: a["digest"][7:] for a in rel["assets"]})

        self.edit_release(tag, drop_sums)
        index, errors, _ = self.fx.build()
        self.assertEqual(errors, [])
        v = next(v for v in mod(index, "lock-strafe")["versions"] if v["tag"] == tag)
        self.assertEqual(len(v["platforms"]), 3)
        for p in v["platforms"].values():
            self.assertEqual(p["sha256"], kept[p["asset"]])

    def test_digest_and_sums_must_agree(self):
        def wrong_digest(rel):
            for a in rel["assets"]:
                a["digest"] = "sha256:" + "0" * 64

        self.edit_release("lock-strafe-v1.1.0", wrong_digest)
        index, _, warnings = self.fx.build()
        self.assertNotIn("1.1.0", [v["version"] for v in mod(index, "lock-strafe")["versions"]])
        self.assertTrue(any("lock-strafe-v1.1.0" in w and "differs" in w for w in warnings))

    def test_broken_release_keeps_last_good(self):
        good, _, _ = self.fx.build()
        prev = json.loads(json.dumps(good))
        ls = mod(prev, "lock-strafe")
        old = dict(ls["versions"][1], version="1.2.0", tag="lock-strafe-v1.2.0", released="2026-10-01T12:00:00Z")
        ls["versions"].insert(1, old)
        self.fx.route(b.MEDIA_BASE + "index.json", prev)
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        versions = mod(index, "lock-strafe")["versions"]
        self.assertEqual([v["version"] for v in versions], ["2.0.0-beta.1", "1.2.0", "1.1.0"])
        self.assertEqual(versions[1], old)
        self.assertTrue(any("kept the last good one" in w for w in warnings))

    def test_external_archives_swapped_keep_first_hashes(self):
        good, _, _ = self.fx.build()
        prev = json.loads(json.dumps(good))
        plat = mod(prev, "ext-hud")["versions"][0]["platforms"]["linux-x86_64"]
        plat["sha256"] = "0" * 64
        self.fx.route(b.MEDIA_BASE + "index.json", prev)
        index, _, warnings = self.fx.build()
        self.assertEqual(mod(index, "ext-hud")["versions"][0]["platforms"]["linux-x86_64"]["sha256"], "0" * 64)
        self.assertTrue(any("changed after" in w for w in warnings))

    def test_serial_and_expires(self):
        index, _, _ = self.fx.build()
        self.assertEqual(index["serial"], NOW)
        self.assertEqual(index["generated"], "2026-10-31T10:00:00Z")
        self.assertEqual(index["expires"], "2026-11-07T10:00:00Z")
        # The serial only grows, even with a clock behind the last build.
        self.fx.route(b.MEDIA_BASE + "index.json", dict(index, serial=NOW + 50))
        later, _, _ = self.fx.build(now=NOW - 100)
        self.assertEqual(later["serial"], NOW + 51)

    def test_ports(self):
        index, _, _ = self.fx.build()
        self.assertEqual(index["ports"], {"stable": {"launcher": "0.10.1", "api": "1.10"},
                                          "dev": {"launcher": "0.11.0-dev.42", "api": "1.11"}})
        header = (FIXTURE / "ports" / "openrac_mod-dev.h").read_text()
        self.assertEqual(b.parse_api(header), "1.11")
        with self.assertRaises(ValueError):
            b.parse_api("#define SOMETHING 1\n")

    def test_downloads_and_stats(self):
        out = Path(tempfile.mkdtemp())
        try:
            index, _, _ = self.fx.build(out=out)
            ls = mod(index, "lock-strafe")
            self.assertEqual(ls["downloads7d"], ls["downloads"] - 100)
            # The broken release's archives count too.
            rels = json.loads((FIXTURE / "api/openrac-mods/releases-1.json").read_text())
            want = sum(a["download_count"] for r in rels if r["tag_name"].startswith("lock-strafe-v")
                       for a in r["assets"] if a["name"] != "SHA256SUMS")
            self.assertEqual(ls["downloads"], want)
            stats = json.loads((out / "stats.json").read_text())
            self.assertEqual(sorted(stats["days"]), ["2026-10-24", "2026-10-31"])
        finally:
            shutil.rmtree(out)

    def test_stats_window(self):
        now = dt.datetime(2026, 10, 31, tzinfo=dt.timezone.utc)
        days = {(now.date() - dt.timedelta(days=n)).isoformat(): {"a": 100 - n} for n in range(1, 40)}
        stats, growth = b.update_stats({"days": days}, {"a": 100}, now)
        self.assertEqual(len(stats["days"]), 30)
        self.assertEqual(growth, {"a": 7})
        self.assertEqual(b.update_stats(None, {"a": 5}, now)[1], {"a": 0})

    def test_id_mismatch_refused(self):
        self.fx.edit("button-swap/listing.json", lambda d: d.update(id="other-name"))
        _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("not the manifest's" in e for e in errors), errors)

    def test_external_manifest_id_mismatch_refused(self):
        bad = json.loads((FIXTURE / "raw/ext-hud/HEAD/openrac-mod.json").read_text())
        bad["id"] = "someone-else"
        self.fx.route("https://raw.githubusercontent.com/someone/ext-hud/HEAD/openrac-mod.json", bad)
        _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("manifest's id" in e for e in errors), errors)

    def test_entry_file_name_must_match_id(self):
        shutil.copy(self.fx.repo / "index/ext-hud.json", self.fx.repo / "index/renamed.json")
        _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("named renamed.json" in e for e in errors), errors)

    def test_ai_assisted_is_per_mod_and_absent_until_stated(self):
        self.fx.edit("button-swap/listing.json", lambda d: d.update(aiAssisted=True))
        index, errors, _ = self.fx.build()
        self.assertEqual(errors, [])
        self.assertIs(mod(index, "button-swap")["aiAssisted"], True)
        self.assertNotIn("aiAssisted", mod(index, "lock-strafe"))  # same repository, not stated

    def test_readme_file_is_the_page(self):
        self.fx.edit("index/ext-hud.json", lambda d: d.update(readmeFile="HUB.md"))
        self.fx.edit("lock-strafe/listing.json", lambda d: d.update(readmeFile="docs/PLAYERS.md"))
        self.fx.raw("https://raw.githubusercontent.com/someone/ext-hud/v0.2.0/HUB.md", "# Extra HUD for players\n")
        self.fx.raw(f"{OWN_RAW}/lock-strafe/docs/PLAYERS.md?ref=lock-strafe-v2.0.0-beta.1", "# Lock-strafe for players\n")
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertEqual(mod(index, "ext-hud")["readme"], "# Extra HUD for players\n")
        self.assertEqual(mod(index, "lock-strafe")["readme"], "# Lock-strafe for players\n")
        self.assertFalse(any("the page shows README.md" in w for w in warnings), warnings)
        # The record names the file the text came from, as the listing gave it (from the mod's folder).
        self.assertEqual(mod(index, "ext-hud")["readmeFile"], "HUB.md")
        self.assertEqual(mod(index, "lock-strafe")["readmeFile"], "docs/PLAYERS.md")
        self.assertEqual(mod(index, "button-swap")["readmeFile"], "README.md")
        self.assertEqual(b.validate_index(index), [])

    def test_readme_file_missing_falls_back_to_readme(self):
        self.fx.edit("index/ext-hud.json", lambda d: d.update(readmeFile="HUB.md"))
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertEqual(mod(index, "ext-hud")["readme"], "# Extra HUD\n")
        self.assertIn("ext-hud: no HUB.md at v0.2.0; the page shows README.md", warnings)
        self.assertEqual(mod(index, "ext-hud")["readmeFile"], "README.md")

    def test_readme_file_recorded_for_every_mod_but_packs(self):
        index, errors, _ = self.fx.build()
        self.assertEqual(errors, [])
        for m in index["mods"]:
            if m["type"] == "pack":
                self.assertNotIn("readmeFile", m, m["id"])  # a pack's readme is its entry's own text
            else:
                self.assertEqual(m["readmeFile"], "README.md", m["id"])

    def test_without_readme_file_only_readme_is_read(self):
        pages = [u for u in self._seen() if ".md" in u and u.startswith(("https://raw.githubusercontent.com/", OWN_RAW))]
        self.assertEqual(sorted(pages), [
            f"{OWN_RAW}/button-swap/README.md?ref=button-swap-v1.1.0",
            f"{OWN_RAW}/camera-data/README.md?ref=camera-base-v1.0.0",
            f"{OWN_RAW}/lock-strafe/README.md?ref=lock-strafe-v2.0.0-beta.1",
            "https://raw.githubusercontent.com/someone/ext-hud/v0.2.0/README.md"])

    def test_bad_readme_file_refused(self):
        for value in ("../x.md", "docs/../../x.md", "/HUB.md", "HUB.txt", "HUB", "https://x/HUB.md", "a\\b.md", "", 3):
            fx = Fixture()
            try:
                fx.edit("index/ext-hud.json", lambda d: d.update(readmeFile=value))
                _, errors, _ = fx.build(check=True)
                self.assertTrue(any("readmeFile" in e for e in errors), (value, errors))
            finally:
                fx.close()

    def test_pack_readme_file_refused(self):
        self.fx.edit("index/starter-pack.json", lambda d: d.update(readmeFile="HUB.md"))
        _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("readmeFile" in e for e in errors), errors)

    def test_bad_ids_and_lists_refused(self):
        for change, needle in ((lambda d: d.update(tags=["gameplay", "bogus"]), "tags"),
                               (lambda d: d.update(impact=["safe"]), "impact"),
                               (lambda d: d.update(aiAssisted="yes"), "aiAssisted"),
                               (lambda d: d.update(links={"web": "https://x"}), "links"),
                               (lambda d: d.update(recommends=["Bad_Id"]), "valid id"),
                               (lambda d: d.update(media={"icon": "../../etc/passwd"}), "inside"),
                               (lambda d: d.update(media={"videos": [{"youtube": "https://vimeo.com/1"}]}), "YouTube")):
            fx = Fixture()
            try:
                fx.edit("button-swap/listing.json", change)
                _, errors, _ = fx.build(check=True)
                self.assertTrue(any(needle in e for e in errors), (needle, errors))
            finally:
                fx.close()

    def test_missing_recommendation_refused(self):
        self.fx.edit("button-swap/listing.json", lambda d: d.update(recommends=["no-such-mod"]))
        _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("no-such-mod" in e for e in errors), errors)

    def test_missing_dependency_skips_version(self):
        self.fx.edit("index/starter-pack.json", lambda d: d["versions"][0]["requires"].append({"id": "no-such-mod"}))
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertNotIn("starter-pack", [m["id"] for m in index["mods"]])
        self.assertTrue(any("no-such-mod" in w for w in warnings))

    def test_conflict_with_unlisted_mod_keeps_version(self):
        def version(requires=(), conflicts=()):
            return {"version": "1.0.0", "requires": list(requires), "conflicts": list(conflicts)}
        mods = {"a": {"versions": [version(conflicts=[{"id": "b"}, {"id": "no-such-mod"}])]},
                "b": {"versions": [version()]},
                "c": {"versions": [version(requires=[{"id": "gone"}])]},
                "d": {"versions": [version(conflicts=[{"id": "c"}])]}}
        warnings = []
        b.check_dependencies(mods, warnings.append)
        self.assertEqual(sorted(mods), ["a", "b", "d"])
        # Kept: a player may still have a delisted mod installed.
        self.assertEqual(mods["a"]["versions"][0]["conflicts"], [{"id": "b"}, {"id": "no-such-mod"}])
        self.assertEqual(mods["d"]["versions"][0]["conflicts"], [{"id": "c"}])

    def test_conflict_ids_checked_for_shape_only(self):
        index, _, _ = self.fx.build()
        v = mod(index, "lock-strafe")["versions"][0]
        v["conflicts"] = [{"id": "delisted-mod"}]
        self.assertEqual(b.validate_index(index), [])
        v["conflicts"] = [{"id": "Bad Id"}]
        self.assertTrue(any("bad id" in e for e in b.validate_index(index)))

    # An author's own repo must not stop the hourly build for every other mod.

    def head(self, data):
        (self.fx.dir / "raw/ext-hud/HEAD/openrac-mod.json").write_bytes(data)

    def test_broken_head_keeps_last_listing(self):
        good, _, _ = self.fx.build()
        self.fx.route(b.MEDIA_BASE + "index.json", good)
        for data in (b"[]", b"null", b"{", b'{"id": "other"}', json.dumps(
                {"id": "ext-hud", "version": "0.2.0", "api": "1.2", "conflicts": [{"id": "Bad Id"}]}).encode()):
            self.head(data)
            index, errors, warnings = self.fx.build()
            self.assertEqual(errors, [], data)
            self.assertEqual(mod(index, "ext-hud"), mod(good, "ext-hud"), data)
            self.assertTrue(any(w.startswith("index/ext-hud.json: ") and w.endswith("kept its last listing")
                                for w in warnings), (data, warnings))
            self.assertEqual(b.validate_index(index), [])
            _, errors, _ = self.fx.build(check=True)
            self.assertTrue(any(e.startswith("index/ext-hud.json: ") for e in errors), (data, errors))

    def test_missing_author_is_the_repo_owner(self):
        good = json.loads((self.fx.dir / "raw/ext-hud/HEAD/openrac-mod.json").read_bytes())
        for author, shown in (("Maker", "Maker"), (None, "someone"), ("", "someone"), (" ", "someone")):
            self.head(json.dumps({**good, "author": author}).encode())
            index, errors, _ = self.fx.build()
            self.assertEqual(errors, [])
            self.assertEqual(mod(index, "ext-hud")["author"], shown)
        del good["author"]
        self.head(json.dumps(good).encode())
        index, _, _ = self.fx.build()
        self.assertEqual(mod(index, "ext-hud")["author"], "someone")

    def test_broken_head_of_new_mod_not_listed(self):
        self.head(b"[]")
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertNotIn("ext-hud", [m["id"] for m in index["mods"]])
        self.assertIn("index/ext-hud.json: openrac-mod.json is not an object; not listed", warnings)

    def test_release_manifest_not_an_object_skips_version(self):
        for data in (b"[]", b'"x"', b"null"):
            (self.fx.dir / "raw/ext-hud/v0.2.0/openrac-mod.json").write_bytes(data)
            index, errors, warnings = self.fx.build()
            self.assertEqual(errors, [])
            self.assertIn("ext-hud: skipped v0.2.0: v0.2.0: openrac-mod.json is not an object", warnings)

    def test_requires_itself_drops_version_not_index(self):
        path = self.fx.dir / "raw/ext-hud/v0.2.0/openrac-mod.json"
        path.write_text(json.dumps(dict(json.loads(path.read_text()), requires=[{"id": "ext-hud"}])))
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertNotIn("ext-hud", [m["id"] for m in index["mods"]])
        self.assertIn("lock-strafe", [m["id"] for m in index["mods"]])
        self.assertIn("dependency cycle: ext-hud -> ext-hud", warnings)
        _, errors, _ = self.fx.build(check=True)
        self.assertIn("dependency cycle: ext-hud -> ext-hud", errors)

    def test_cycle_between_mods_breaks_only_the_cycle(self):
        def version(v, requires=()):
            return {"version": v, "requires": [{"id": r} for r in requires], "conflicts": []}
        mods = {"a": {"versions": [version("2.0.0", ["b"]), version("1.0.0")]},
                "b": {"versions": [version("1.0.0", ["a"])]},
                "c": {"versions": [version("1.0.0", ["b"])]}}
        self.assertEqual(b.find_cycle(mods), ["a", "b", "a"])
        reported, warnings = [], []
        b.break_cycles(mods, reported.append, warnings.append)
        self.assertEqual(reported, ["dependency cycle: a -> b -> a"])
        # a keeps 1.0.0; b and c, which only had versions in or after the cycle, are gone.
        self.assertEqual({m: [v["version"] for v in x["versions"]] for m, x in mods.items()}, {"a": ["1.0.0"]})

    def test_type_follows_the_newest_release(self):
        path = self.fx.dir / "raw/ext-hud/v0.2.0/openrac-mod.json"
        path.write_text(json.dumps(dict(json.loads(path.read_text()), format=1)))  # a data mod now
        index, errors, _ = self.fx.build()
        self.assertEqual(errors, [])
        m = mod(index, "ext-hud")
        self.assertEqual((m["type"], m["versions"][0]["api"]), ("data", None))
        self.assertEqual(b.validate_index(index), [])

    def test_archive_too_large_to_scan_is_held(self):
        hold = {"cache": {}, "scans": 5}
        v = {"tag": "v1.0.0", "platforms": {"linux-x86_64": {"asset": "x.zip", "sha256": "0" * 64,
                                                             "size": b.SCAN_LIMIT + 1}}}
        got = b.version_scan({"id": "big", "repo": "https://github.com/a/big"}, v, None, hold)
        self.assertEqual(got, ([], [b.TOO_BIG]))
        self.assertEqual(hold["scans"], 5)  # nothing downloaded, nothing spent
        self.assertEqual(hold["cache"]["big@v1.0.0"]["danger"], [b.TOO_BIG])

    def test_pack_settings_checked_against_the_manifest(self):
        self.fx.edit("button-swap/openrac-mod.json", lambda d: d.update(settings=SETTINGS))

        def values(d):
            d["versions"][0]["requires"][0]["settings"] = {"anything": 1}
            d["versions"][0]["requires"][1]["settings"] = {"layout": "swapped", "hold": True, "speed": 9,
                                                           "nope": "x"}
        self.fx.edit("index/starter-pack.json", values)
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        lock, swap = mod(index, "starter-pack")["versions"][0]["requires"]
        self.assertEqual(lock, {"id": "lock-strafe", "version": ">=1.1.0"})
        self.assertEqual(swap, {"id": "button-swap", "settings": {"layout": "swapped", "hold": True}})
        for line in ("starter-pack: 1.0.0: setting lock-strafe.anything dropped: the mod has no such setting",
                     "starter-pack: 1.0.0: setting button-swap.speed dropped: 9 is not a value of this int setting",
                     "starter-pack: 1.0.0: setting button-swap.nope dropped: the mod has no such setting"):
            self.assertIn(line, warnings)
        self.assertEqual(b.validate_index(index), [])

    def test_pack_settings_malformed_refused(self):
        for values in ({"Bad-Key": 1}, {"k": [1]}, {"k": None}, {"k": "x" * 201}, [1], {"k": float("nan")}):
            fx = Fixture()
            try:
                fx.edit("index/starter-pack.json", lambda d: d["versions"][0]["requires"][1].update(settings=values))
                _, errors, _ = fx.build(check=True)
                self.assertTrue(any("starter-pack" in e and "setting" in e for e in errors), (values, errors))
            finally:
                fx.close()
        self.fx.edit("index/starter-pack.json", lambda d: d["versions"][0]["requires"].append({"id": "button-swap"}))
        _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("twice" in e for e in errors), errors)

    def test_settings_only_on_a_packs_requires(self):
        self.fx.edit("button-swap/openrac-mod.json", lambda d: d.update(settings=SETTINGS))
        self.fx.edit("index/starter-pack.json",
                     lambda d: d["versions"][0]["requires"][1].update(settings={"layout": "swapped"}))
        index, _, _ = self.fx.build()
        ix = json.loads(json.dumps(index))
        self.assertEqual(b.validate_index(ix), [])
        lock = mod(ix, "lock-strafe")
        lock["versions"][0]["requires"] = [{"id": "button-swap", "settings": {"layout": "swapped"}}]
        mod(ix, "starter-pack")["versions"][0]["requires"][1]["settings"] = {"layout": ["x"]}
        errs = b.validate_index(ix)
        self.assertTrue(any("lock-strafe" in e and "bad settings" in e for e in errs), errs)
        self.assertTrue(any("starter-pack" in e and "bad settings" in e for e in errs), errs)

    def test_cycle_refused(self):
        (self.fx.repo / "index/pack-b.json").write_text(json.dumps({
            "id": "pack-b", "repo": b.SOURCE, "path": "", "type": "pack", "name": "B", "author": "x",
            "description": "B", "versions": [{"version": "1.0.0", "released": "2026-10-30T00:00:00Z",
                                              "requires": [{"id": "starter-pack"}]}]}))
        self.fx.edit("index/starter-pack.json", lambda d: d["versions"][0]["requires"].append({"id": "pack-b"}))
        index, errors, _ = self.fx.build(check=True)
        self.assertIsNone(index)
        self.assertTrue(any("cycle" in e and "pack-b" in e and "starter-pack" in e for e in errors), errors)

    def test_id_taken_in_another_index(self):
        self.fx.route("https://example.org/rac2/index.json", {"format": 1, "mods": [{"id": "button-swap"}]})
        with mock.patch.dict(os.environ, {"MOD_INDEXES": f"{b.INDEX_URL},https://example.org/rac2/index.json"}):
            _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("button-swap" in e and "example.org" in e for e in errors), errors)

    def test_revoked_checked(self):
        (self.fx.repo / "index/revoked.json").write_text(json.dumps([{"id": "x", "versions": ["latest"], "reason": "r"}]))
        _, errors, _ = self.fx.build(check=True)
        self.assertTrue(any("revoked" in e for e in errors), errors)

    def test_index_tag_ignored(self):
        _, _, warnings = self.fx.build()
        self.assertFalse(any("index" == w.split(":")[0] for w in warnings))
        self.assertFalse(any(u.endswith("/index/openrac-mod.json") for u in self._seen()))

    def _seen(self):
        http = b.Offline(self.fx.dir)
        b.build(self.fx.repo, http, NOW, None, True, log=lambda m: None)
        return http.seen

    def test_deterministic_and_check_writes_nothing(self):
        outs = []
        for _ in range(2):
            out = Path(tempfile.mkdtemp())
            self.fx.build(out=out)
            outs.append((out / "index.json").read_bytes())
            shutil.rmtree(out)
        self.assertEqual(outs[0], outs[1])
        out = Path(tempfile.mkdtemp())
        shutil.rmtree(out)
        self.fx.build(check=True, out=out)
        self.assertFalse(out.exists())

    def test_cli_check_offline(self):
        with mock.patch("sys.stdout", new=io.StringIO()) as stdout, mock.patch("sys.stderr", new=io.StringIO()):
            code = b.main(["--check", "--offline", str(FIXTURE), "--now", str(NOW)])
        self.assertEqual(code, 0)
        self.assertIn("5 mods", stdout.getvalue())

    def test_revoked_version_is_omitted_but_mod_stays_listed(self):
        self.fx.edit("index/revoked.json", lambda d: d.append({
            "id": "lock-strafe",
            "versions": ["2.0.0-beta.1"],
            "reason": "test revoke",
        }))

        index, errors, _ = self.fx.build()

        self.assertEqual(errors, [])
        lock_strafe = mod(index, "lock-strafe")
        versions = [v["version"] for v in lock_strafe["versions"]]

        # 1.0.0 is already revoked in the fixture; 1.1.0 must remain available.
        self.assertEqual(versions, ["1.1.0"])
        self.assertNotIn("2.0.0-beta.1", versions)
        self.assertNotIn("held", lock_strafe)
        self.assertTrue(any(
            r["id"] == "lock-strafe" and "2.0.0-beta.1" in r["versions"]
            for r in index["revoked"]
        ))

class Contract(unittest.TestCase):
    """The output has the shape of INDEX_FORMAT (and of the shared fixture)."""

    def test_shared_fixture_is_valid(self):
        self.assertEqual(b.validate_index(json.loads(SHARED.read_text())), [])

    def test_output_matches_contract_shape(self):
        fx = Fixture()
        try:
            index, _, _ = fx.build()
        finally:
            fx.close()
        self.assertEqual(b.validate_index(index), [])
        shared = json.loads(SHARED.read_text())
        self.assertEqual(list(index), list(shared))
        self.assertEqual(index["tags"], shared["tags"])
        mod_keys = set(shared["mods"][0])
        ver_keys = {k for sm in shared["mods"] for sv in sm["versions"] for k in sv}
        for m in index["mods"]:
            self.assertLessEqual(set(m), mod_keys | {"discussion", "held", "unreachable"}, m["id"])
            optional = {"license", "homepage"} | ({"readmeFile"} if m["type"] == "pack" else set())
            self.assertLessEqual(mod_keys - set(m), optional, m["id"])
            for v in m["versions"]:
                # scan and built: native versions only
                self.assertLessEqual(set(v), ver_keys, m["id"])
                self.assertLessEqual(ver_keys - set(v), {"scan", "built", "file"}, m["id"])
        json.dumps(index, allow_nan=False)

    def test_validate_catches_breakage(self):
        ix = json.loads(SHARED.read_text())
        ix["mods"].reverse()
        ix["mods"][0]["versions"][0]["platforms"] = {"amiga": {"asset": "x", "sha256": "z", "size": 1}}
        errs = b.validate_index(ix)
        self.assertTrue(any("sorted" in e for e in errs))
        self.assertTrue(any("platform amiga" in e for e in errs))

    def test_validate_checks_readme_file(self):
        for bad in ("../README.md", "/README.md", "HUB.txt", "", 3):
            ix = json.loads(SHARED.read_text())
            ix["mods"][0]["readmeFile"] = bad
            self.assertTrue(any("readmeFile" in e for e in b.validate_index(ix)), bad)
        ix = json.loads(SHARED.read_text())
        pack = next(m for m in ix["mods"] if m["type"] == "pack")
        pack["readmeFile"] = "README.md"
        self.assertTrue(any("readmeFile" in e for e in b.validate_index(ix)))


def pkt(text: bytes) -> bytes:
    return b"%04x" % (len(text) + 4) + text


def refs_body(refs: dict) -> bytes:
    """What github.com answers git's info/refs with."""
    lines = [sha.encode() + b" " + name.encode() + b"\n" for name, sha in refs.items()]
    lines[0] = lines[0][:-1] + b"\0multi_ack side-band-64k\n"
    return pkt(b"# service=git-upload-pack\n") + b"0000" + b"".join(pkt(x) for x in lines) + b"0000"


class KeptAnswers(unittest.TestCase):
    """GitHub's API with no token: the answers are kept, and asked again within the budget."""

    API = "https://api.github.com/repos/someone/ext-hud"
    REFS = "https://github.com/someone/ext-hud.git/info/refs?service=git-upload-pack"

    def setUp(self):
        self.fx = Fixture()
        self.out = Path(tempfile.mkdtemp())

    def tearDown(self):
        self.fx.close()
        shutil.rmtree(self.out)

    def refs(self, tag_commit="1" * 40):
        (self.fx.dir / "extra").mkdir(exist_ok=True)
        (self.fx.dir / "extra" / "refs.bin").write_bytes(
            refs_body({"HEAD": "a" * 40, "refs/heads/main": "a" * 40, "refs/tags/v0.2.0": tag_commit}))
        self.fx.routes[self.REFS] = "extra/refs.bin"
        (self.fx.dir / "routes.json").write_text(json.dumps(self.fx.routes))

    def first(self):
        """A build that reads GitHub; its index and kept answers are then the published ones."""
        self.refs()
        good, errors, _ = self.fx.build(out=self.out)
        self.assertEqual(errors, [])
        cache = json.loads((self.out / b.API_CACHE).read_text())
        self.fx.route(b.MEDIA_BASE + "index.json", good)
        self.fx.route(b.MEDIA_BASE + b.API_CACHE, cache)
        return good, cache

    def no_api(self):
        for url in [u for u in self.fx.routes if u.startswith(self.API)]:
            self.fx.routes[url] = {"status": 403}
        (self.fx.dir / "routes.json").write_text(json.dumps(self.fx.routes))

    def test_refs_are_read_like_git_does(self):
        self.refs()
        gh = b.GitHub(b.Offline(self.fx.dir))
        self.assertEqual(gh.refs("someone", "ext-hud"),
                         {"HEAD": "a" * 40, "refs/heads/main": "a" * 40, "refs/tags/v0.2.0": "1" * 40})
        self.assertIsNone(gh.refs("someone", "nothing"))
        for bad in (b"", b"<html>", pkt(b"not a ref\n") + b"0000", pkt(b"1" * 40 + b" HEAD\n")[:-3], b"zzzz"):
            (self.fx.dir / "extra" / "refs.bin").write_bytes(bad)
            self.assertIsNone(gh.refs("someone", "ext-hud"), bad)

    def test_the_answers_are_kept_with_only_what_the_index_reads(self):
        _, cache = self.first()
        record = cache["someone/ext-hud"]
        self.assertEqual(set(record), {"read", "tags", "head", "commits", "info", "releases"})
        self.assertEqual(record["head"], "a" * 40)
        self.assertEqual(set(record["info"]), {"owner"})
        for rel in record["releases"]:
            self.assertLessEqual(set(rel), set(b.RELEASE_KEYS) | {"assets"})
            for a in rel["assets"]:
                self.assertLessEqual(set(a), set(b.ASSET_KEYS))

    def test_no_calls_left_the_kept_answers_build_the_same_mod(self):
        good, _ = self.first()
        self.no_api()
        with mock.patch.object(b, "API_BUDGET", 0):
            index, errors, warnings = self.fx.build(out=self.out)
        self.assertEqual(errors, [])
        self.assertEqual(mod(index, "ext-hud"), mod(good, "ext-hud"))
        self.assertFalse(any("ext-hud" in w and "limit" in w for w in warnings), warnings)

    def test_github_refuses_the_kept_answers_are_used(self):
        good, cache = self.first()
        self.no_api()
        index, errors, _ = self.fx.build(out=self.out)
        self.assertEqual(errors, [])
        self.assertEqual(mod(index, "ext-hud"), mod(good, "ext-hud"))
        again = json.loads((self.out / b.API_CACHE).read_text())
        self.assertEqual(again["someone/ext-hud"]["read"], cache["someone/ext-hud"]["read"])

    def test_no_calls_left_and_nothing_kept(self):
        good, _, _ = self.fx.build()
        with mock.patch.object(b, "API_BUDGET", 0):
            index, errors, warnings = self.fx.build()
            self.assertEqual(errors, [])
            self.assertNotIn("ext-hud", [m["id"] for m in index["mods"]])
            self.assertTrue(any("GitHub's hourly limit" in w for w in warnings), warnings)
            self.fx.route(b.MEDIA_BASE + "index.json", good)
            index, errors, warnings = self.fx.build()
            self.assertEqual(errors, [])
            self.assertEqual(mod(index, "ext-hud"), mod(good, "ext-hud"))
            self.assertTrue(any(w.endswith("kept its last listing") for w in warnings), warnings)
            _, errors, _ = self.fx.build(check=True)
            self.assertEqual(errors, [])

    def test_a_run_right_after_another_spends_only_what_github_has_left(self):
        good, cache = self.first()
        states = {"HEAD": "a" * 40}
        for left, fresh in ((60, 2), (b.API_RESERVE + 2, 1), (b.API_RESERVE + 1, 0), (0, 0)):
            self.fx.route("https://api.github.com/rate_limit", {"resources": {"core": {"remaining": left}}})
            gh = b.GitHub(b.Offline(self.fx.dir))
            gh.refs = lambda o, r: states
            gh.plan([("a", "new"), ("b", "new")], {}, b.API_BUDGET, NOW)
            self.assertEqual(sum(m == "fresh" for m in gh.modes.values()), fresh, left)
        for bad in ({}, {"resources": {"core": {"remaining": "many"}}}, []):
            self.fx.route("https://api.github.com/rate_limit", bad)
            self.assertIsNone(b.GitHub(b.Offline(self.fx.dir)).calls_left(), bad)
        # The limit is used up: the build reads nothing new, lists the same mod and fails nothing.
        self.fx.route("https://api.github.com/rate_limit", {"resources": {"core": {"remaining": 0}}})
        self.no_api()
        index, errors, _ = self.fx.build(out=self.out)
        self.assertEqual(errors, [])
        self.assertEqual(mod(index, "ext-hud"), mod(good, "ext-hud"))

    def test_the_limit_ends_in_the_middle_of_a_build(self):
        # Nothing kept, and GitHub refuses: the mod waits for a later build, the build does not fail.
        good, _, _ = self.fx.build()
        self.no_api()
        index, errors, warnings = self.fx.build()
        self.assertEqual(errors, [])
        self.assertNotIn("ext-hud", [m["id"] for m in index["mods"]])
        self.assertTrue(any("hourly limit is used up" in w for w in warnings), warnings)
        _, errors, _ = self.fx.build(check=True)
        self.assertEqual(errors, [])
        self.fx.route(b.MEDIA_BASE + "index.json", good)
        index, errors, _ = self.fx.build()
        self.assertEqual(errors, [])
        self.assertEqual(mod(index, "ext-hud"), mod(good, "ext-hud"))

    def test_a_kept_answer_that_this_tool_did_not_write_is_dropped(self):
        _, cache = self.first()
        record = cache["someone/ext-hud"]
        record["releases"][0]["assets"][0]["browser_download_url"] = "https://example.com/x.zip"
        self.assertFalse(b.valid_record(record))
        for bad in (None, [], {}, {"read": "1", "releases": [], "info": None},
                    {"read": 1, "releases": {}, "info": {"owner": {}}}, {"read": 1, "releases": [], "info": {"owner": 3}}):
            self.assertFalse(b.valid_record(bad), bad)
        self.assertTrue(b.valid_record({"read": 1, "releases": [], "info": None}))

    def test_a_gone_repo_is_remembered_and_costs_one_call(self):
        self.refs()
        self.fx.routes[self.API] = {"status": 404}
        (self.fx.dir / "routes.json").write_text(json.dumps(self.fx.routes))
        index, errors, warnings = self.fx.build(out=self.out)
        self.assertEqual(errors, [])
        self.assertTrue(any("is not found" in w for w in warnings), warnings)
        cache = json.loads((self.out / b.API_CACHE).read_text())
        self.assertIsNone(cache["someone/ext-hud"]["info"])
        self.assertTrue(b.valid_record(cache["someone/ext-hud"]))
        gh = b.GitHub(b.Offline(self.fx.dir))
        gh.refs = lambda o, r: None
        gh.plan([("someone", "ext-hud"), ("a", "new")], cache, 2, NOW)
        self.assertEqual(gh.modes, {"a/new": "fresh", "someone/ext-hud": "kept"})
        gh.plan([("someone", "ext-hud")], cache, 1, NOW)
        self.assertEqual(gh.modes["someone/ext-hud"], "fresh")
        _, errors, _ = self.fx.build(check=True)
        self.assertEqual(errors, [])

    def test_changed_tags_are_read_first(self):
        http = b.Offline(self.fx.dir)
        kept = {"read": 5, "releases": [], "info": {"owner": {"login": "x", "id": 1}}, "head": "a" * 40}
        states = {"a/same": {"HEAD": "a" * 40, "refs/tags/v1.0.0": "1" * 40},
                  "b/moved": {"HEAD": "a" * 40, "refs/tags/v1.0.0": "2" * 40},
                  "c/unread": None, "d/new": {"HEAD": "a" * 40}}
        cache = {k: {**kept, "tags": b.ref_state({"refs/tags/v1.0.0": "1" * 40})[0]} for k in ("a/same", "b/moved", "c/unread")}
        cache["a/same"]["read"] = 1  # the longest unread, still after the changed ones
        for budget, fresh in ((0, []), (2, ["d/new"]), (6, ["b/moved", "c/unread", "d/new"]),
                              (8, ["a/same", "b/moved", "c/unread", "d/new"])):
            gh = b.GitHub(http)
            gh.refs = lambda o, r: states[f"{o}/{r}"]
            gh.plan([tuple(k.split("/")) for k in states], cache, budget, NOW)
            self.assertEqual(sorted(k for k, m in gh.modes.items() if m == "fresh"), fresh, budget)
            self.assertEqual(gh.modes["d/new"], "fresh" if budget else "skip")
            self.assertEqual(gh.modes["a/same"], "fresh" if budget >= 8 else "kept")

    def test_a_moved_branch_asks_again_for_a_mod_listed_by_commit(self):
        gh = b.GitHub(b.Offline(self.fx.dir))
        state = {"HEAD": "b" * 40}
        gh.refs = lambda o, r: state
        who = {"owner": {"login": "x", "id": 1}}
        old = {"read": 9, "releases": [], "info": who, "head": "a" * 40, "tags": b.ref_state(state)[0],
               "commits": {"mod": {"sha": "a" * 40, "commit": {"committer": {"date": "2026-01-01T00:00:00Z"}}}}}
        new = {"read": 1, "releases": [], "info": who, "head": "c" * 40, "tags": b.ref_state(state)[0]}
        gh.plan([("x", "script"), ("y", "other")], {"x/script": old, "y/other": new}, 3, NOW)
        self.assertEqual(gh.modes, {"x/script": "fresh", "y/other": "kept"})


class Retry(unittest.TestCase):
    def http_error(self, code, headers):
        msg = email.message.Message()
        for k, v in headers.items():
            msg[k] = v
        return urllib.error.HTTPError("https://api.github.com/x", code, "x", msg, io.BytesIO(b""))

    def test_retry_after_and_reset(self):
        sleeps = []
        http = b.Http(sleep=sleeps.append, rand=lambda: 0.5, clock=lambda: 1000.0)
        answers = [self.http_error(429, {"Retry-After": "3"}),
                   self.http_error(403, {"X-RateLimit-Remaining": "0", "X-RateLimit-Reset": "1010"}),
                   self.http_error(503, {}),
                   b.Response(200, {}, b"{}")]

        def fake(url, headers, limit):
            a = answers.pop(0)
            if isinstance(a, Exception):
                raise a
            return a
        http._open = fake
        self.assertEqual(http.get("https://api.github.com/x").status, 200)
        self.assertEqual(sleeps, [3.0, 11.0, 0.5 * 4])  # full jitter: rand * 2**attempt

    def test_plain_403_and_404_not_retried(self):
        http = b.Http(sleep=lambda s: self.fail("slept"))
        for code in (403, 404):
            http._open = lambda url, h, l, c=code: (_ for _ in ()).throw(self.http_error(c, {}))
            self.assertEqual(http.get("https://api.github.com/x").status, code)

    def test_token_only_to_api_and_not_redirected(self):
        seen = []

        class R:
            status, headers = 200, {}

            def read(self, n):
                return b""

            def __enter__(self):
                return self

            def __exit__(self, *a):
                return False

        def urlopen(req, timeout):
            seen.append(req)
            return R()
        http = b.Http(token="secret")
        with mock.patch("urllib.request.urlopen", urlopen):
            http.get("https://api.github.com/repos/a/b")
            http.get("https://github.com/a/b/releases/download/t/x.zip")
        self.assertEqual(seen[0].unredirected_hdrs.get("Authorization"), "Bearer secret")
        self.assertNotIn("Authorization", seen[0].headers)
        self.assertNotIn("Authorization", seen[1].unredirected_hdrs)


class Schema(unittest.TestCase):
    """index/schema.json agrees with the builder; every listing in the repo follows it."""

    @classmethod
    def setUpClass(cls):
        cls.schema = json.loads((ROOT / "index" / "schema.json").read_text())

    def check(self, value, s, path="$"):
        """A small JSON Schema subset: enough for index/schema.json."""
        if "$ref" in s:
            return self.check(value, self.schema["$defs"][s["$ref"].split("/")[-1]], path)
        if "oneOf" in s:
            ok = [sub for sub in s["oneOf"] if not self.check(value, sub, path)]
            return [] if len(ok) == 1 else [f"{path}: matches {len(ok)} of oneOf"]
        errs = []
        t = s.get("type")
        types = {"object": dict, "array": list, "string": str, "boolean": bool, "null": type(None),
                 "number": (int, float)}
        wanted = t if isinstance(t, list) else [t] if t else []
        is_a = [k for k in wanted if isinstance(value, types[k]) and not (k == "number" and isinstance(value, bool))]
        if wanted and not is_a:
            return [f"{path}: not {t}"]
        if "enum" in s and value not in s["enum"]:
            errs.append(f"{path}: {value!r} not in enum")
        if isinstance(value, str):
            if len(value) > s.get("maxLength", 1 << 30) or len(value) < s.get("minLength", 0):
                errs.append(f"{path}: length")
            if "pattern" in s and not re.search(s["pattern"], value):
                errs.append(f"{path}: pattern")
        if isinstance(value, list):
            if len(value) > s.get("maxItems", 1 << 30) or len(value) < s.get("minItems", 0):
                errs.append(f"{path}: items count")
            if s.get("uniqueItems") and len(set(map(json.dumps, value))) != len(value):
                errs.append(f"{path}: not unique")
            for i, x in enumerate(value):
                errs += self.check(x, s.get("items", {}), f"{path}[{i}]")
        if isinstance(value, dict):
            props = s.get("properties", {})
            for k in s.get("required", []):
                if k not in value:
                    errs.append(f"{path}: needs {k}")
            for k, v in value.items():
                if k in props:
                    errs += self.check(v, props[k], f"{path}.{k}")
                elif s.get("additionalProperties") is False:
                    errs.append(f"{path}: unknown {k}")
                elif isinstance(s.get("additionalProperties"), dict):
                    errs += self.check(v, s["additionalProperties"], f"{path}.{k}")
        return errs

    def test_enums_match_builder(self):
        listing = self.schema["$defs"]["listing"]["properties"]
        self.assertEqual(listing["tags"]["items"]["enum"], b.TAGS)
        self.assertEqual(listing["impact"]["items"]["enum"], b.IMPACT)
        self.assertEqual(sorted(listing["links"]["properties"]), sorted(b.LINK_KEYS))

    def test_repo_listings_follow_schema(self):
        files = sorted(ROOT.glob("*/listing.json")) + sorted(
            f for f in (ROOT / "index").glob("*.json") if f.name not in b.INDEX_FILES)
        files += sorted((FIXTURE / "repo").glob("*/listing.json")) + sorted(
            f for f in (FIXTURE / "repo" / "index").glob("*.json") if f.name not in b.INDEX_FILES)
        self.assertGreaterEqual(len(files), 11)
        for f in files:
            self.assertEqual(self.check(json.loads(f.read_text()), self.schema), [], f)

    def test_schema_refuses_what_builder_refuses(self):
        bad = {"tags": ["bogus"]}
        self.assertTrue(self.check(bad, self.schema))
        with self.assertRaises(b.EntryError):
            b.check_listing(bad, "x")

    def test_schema_and_builder_agree_on_readme_file(self):
        for value in ("HUB.md", "docs/PLAYERS.md"):
            self.assertEqual(self.check({"readmeFile": value}, self.schema), [], value)
            b.check_listing({"readmeFile": value}, "x")
        for value in ("../x.md", "docs/../../x.md", "/HUB.md", "HUB.txt", "https://x/HUB.md", "a\\b.md", ""):
            self.assertTrue(self.check({"readmeFile": value}, self.schema), value)
            with self.assertRaises(b.EntryError):
                b.check_listing({"readmeFile": value}, "x")

    def test_pack_settings_follow_schema(self):
        entry = json.loads((FIXTURE / "repo" / "index" / "starter-pack.json").read_text())
        entry["versions"][0]["requires"][1]["settings"] = {"layout": "swapped", "hold": True, "speed": 2.5}
        self.assertEqual(self.check(entry, self.schema), [])
        entry["versions"][0]["requires"][1]["settings"] = {"layout": ["swapped"]}
        self.assertTrue(self.check(entry, self.schema))

    def test_repo_entries_load(self):
        entries, errors = b.load_entries(ROOT)
        self.assertEqual(errors, [])
        self.assertGreaterEqual(len(entries), 11)
        self.assertIsInstance(b.load_revoked(ROOT), list)


class Workflow(unittest.TestCase):
    """The Crow workflows (.crow/*.yaml), read as text: no YAML parser in the standard library."""

    SECRETS = {"forgejo_repo_token", "github_app_id", "github_app_key",
               "mod_index_minisign_key", "mod_index_minisign_password"}

    def workflows(self):
        return {p.name: p.read_text() for p in sorted((ROOT / ".crow").glob("*.yaml"))}

    def test_images_are_pinned(self):
        for name, text in self.workflows().items():
            for image in re.findall(r"^\s+image: (\S+)$", text, re.M):
                self.assertTrue("@sha256:" in image or image in ("${IMAGE}", "bash"), (name, image))
            for image in re.findall(r"^\s+IMAGE: (\S+)$", text, re.M):
                self.assertTrue("@sha256:" in image or image == "bash", (name, image))

    def test_merge_queue_steps_have_no_write_secret(self):
        # A batch runs code that is not merged yet: no secret may reach it.
        for name, text in self.workflows().items():
            head, _, steps = text.partition("\nsteps:\n")
            batch_workflow = "branch: queue/master" in head
            for block in re.split(r"\n  - name: ", steps)[1:]:
                secrets = set(re.findall(r"from_secret: (\S+)", block))
                self.assertLessEqual(secrets, self.SECRETS, (name, block.split()[0]))
                if secrets and batch_workflow:
                    self.assertIn("when:", block, (name, block.split()[0]))
                    self.assertNotIn("queue/master", block, (name, block.split()[0]))

    def test_no_empty_key(self):
        # Crow refuses a key with nothing under it ("Expected object, got null").
        for name, text in self.workflows().items():
            lines = text.splitlines() + [""]
            for i, line in enumerate(lines[:-1]):
                if re.fullmatch(r"\s*[A-Za-z_]+:", line):
                    here = len(line) - len(line.lstrip())
                    after = next((x for x in lines[i + 1:] if x.strip() and not x.lstrip().startswith("#")), "")
                    self.assertGreater(len(after) - len(after.lstrip()) + (2 if after.lstrip().startswith("- ") else 0), here,
                                       (name, i + 1, line))

    def test_every_job_exists(self):
        script = (ROOT / ".crow" / "scripts" / "ci.sh").read_text()
        for name, text in self.workflows().items():
            for job in re.findall(r"ci\.sh ([a-z-]+)", text):
                self.assertIn(f"    {job}) ", script, (name, job))


if __name__ == "__main__":
    unittest.main()
