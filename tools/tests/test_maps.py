# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Shared maps in the index: tools/map_check.py and the map path of tools/build_index.py."""
from __future__ import annotations

import hashlib
import io
import json
import shutil
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
import build_index as b  # noqa: E402
import map_check  # noqa: E402
from test_build_index import NOW, Fixture  # noqa: E402
from test_online_map_file import map_file  # noqa: E402

SHA = "ab" * 32
REPO = "https://github.com/maker/museum"
API = "https://api.github.com/repos/maker/museum"
RAW = "https://raw.githubusercontent.com/maker/museum"
DL = REPO + "/releases/download"


def map_doc(mid="museum.0a1b2c3d", disc="pal", **change) -> dict:
    doc = {"format": "openrac-map", "version": 2, "id": mid, "name": "Museum", "author": "Maker",
           "game": "rac1", "disc": disc,
           "sources": [{"port": "level_11/terrain.glb", "sha256": SHA}, {"disc": [100, 4], "sha256": SHA},
                       {"wad": 1, "at": 16, "sha256": SHA}],
           "files": [{"path": "openrac-mod.json", "sha256": SHA, "size": 4, "parts": [["data", 0, 4]]},
                     {"path": "level_11/core_pal.bin", "sha256": SHA, "size": 8,
                      "parts": [["copy", 0, 0, 4], ["wad", [["copy", 2, 0, 16]], [["data", 0, 2]]],
                                ["point", 0, 0, 1, "0" * 256], ["index", 0, 0, 3, 2, 1], ["slot", 1, 0, 2]]}]}
    doc.update(change)
    return doc


def map_zip(doc=None, members=None, json_bytes=None) -> bytes:
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("map.json", json_bytes if json_bytes is not None else json.dumps(doc or map_doc()))
        for name, data in (members if members is not None else {"data/0.bin": b"{}\n.", "data/1.bin": b"xy"}).items():
            z.writestr(name, data)
    return out.getvalue()


class Check(unittest.TestCase):
    def test_good_map(self):
        self.assertEqual(map_check.check(map_zip(), "pal")["name"], "Museum")

    def refused(self, data, text, disc="pal"):
        with self.assertRaises(map_check.MapError) as e:
            map_check.check(data, disc)
        self.assertIn(text, str(e.exception))

    def test_not_a_zip_or_not_a_map(self):
        self.refused(b"hello", "not a zip")
        self.refused(map_zip(members={}, json_bytes=b"[1]"), "not an OpenRAC map")
        self.refused(map_zip(json_bytes=b"{"), "cannot be read")
        out = io.BytesIO()
        with zipfile.ZipFile(out, "w") as z:
            z.writestr("data/0.bin", b"x")
        self.refused(out.getvalue(), "no map.json")

    def test_only_map_json_and_data(self):
        for name in ("lib/evil.dll", "../escape.bin", "data/x.bin", "data/01.bin", "data/sub/0.bin", "map.json.bak"):
            self.refused(map_zip(members={name: b"x"}), "holds only map.json")
        self.refused(map_zip(members={"data/0.bin": b"{}\n.", "data/1.bin": b"xy", "data/5.bin": b"x"}),
                     "data/5.bin belongs to no file")

    def test_versions_ids_and_discs(self):
        self.refused(map_zip(map_doc(version=1)), "export it again")
        self.refused(map_zip(map_doc(version=3)), "export it again")
        for bad in ("", "A.b", "a/b", "..", "x" * 65, 5):
            self.refused(map_zip(map_doc(mid=bad)), "no usable id")
        self.assertEqual(map_check.check(map_zip(map_doc(mid="my-museum.1a2b3c4d")), "pal")["id"], "my-museum.1a2b3c4d")
        self.refused(map_zip(), "named for 'ntsc'", disc="ntsc")
        self.refused(map_zip(map_doc(game="rac2")), "not rac1")

    def test_paths_stay_in_the_pack(self):
        for path in ("/etc/passwd", "../x", "a/../../x", "C:/x", "a\\b", "", "a//b", "./a"):
            doc = map_doc()
            doc["files"][1]["path"] = path
            self.refused(map_zip(doc), "outside the pack")
        doc = map_doc()
        doc["sources"][0]["port"] = "../../secret"
        self.refused(map_zip(doc), "outside the levels")

    def test_parts_checked(self):
        cases = [
            (["data", 0, 99], "past the end"),
            (["copy", 9, 0, 4], "does not list"),
            (["copy", 0, -1, 4], "damaged copy"),
            (["copy", 0, True, 4], "damaged copy"),
            (["point", 0, 0, 1, "zz"], "damaged point"),
            (["index", 0, 0, 4, 2, 1], "damaged index"),
            (["index", 0, 0, 3, 3, 0], "damaged index"),
            (["run", "rm -rf /"], "does not know"),
            ("data", "does not know"),
        ]
        for part, text in cases:
            doc = map_doc()
            doc["files"][1]["parts"] = [part]
            self.refused(map_zip(doc), text)
        doc = map_doc()
        doc["files"][1]["parts"] = [["wad", [["wad", [["wad", [["wad", [], []]], []]], []]], []]]
        self.refused(map_zip(doc), "damaged parts")

    def test_sources_checked(self):
        for source, text in (({"port": "a"}, "no sha256"), ({"sha256": SHA}, "one of"),
                             ({"port": "a", "disc": [1, 1], "sha256": SHA}, "one of"),
                             ({"wad": 5, "sha256": SHA}, "earlier source"),
                             ({"disc": [1, 1 << 40], "sha256": SHA}, "sectors oddly")):
            doc = map_doc()
            doc["sources"][2] = source
            self.refused(map_zip(doc), text)

    def test_files_checked(self):
        doc = map_doc()
        doc["files"][1]["path"] = "openrac-mod.json"
        self.refused(map_zip(doc), "listed twice")
        doc = map_doc()
        doc["files"] = doc["files"][1:]
        self.refused(map_zip(doc, members={"data/0.bin": b"xy"}), "no openrac-mod.json")
        self.refused(map_zip(map_doc(files=[])), "1 to")

    def test_encrypted_member_refused(self):
        data = bytearray(map_zip())
        i = data.find(b"PK\x01\x02")
        data[i + 8] |= 1  # the central directory's flag: encrypted
        self.refused(bytes(data), "encrypted")


class Index(unittest.TestCase):
    """A map listed from another repository, built against recorded responses."""

    def setUp(self):
        self.fx = Fixture()
        self.manifest = {"id": "museum", "name": "Museum", "author": "Maker", "version": "1.0.0", "type": "map",
                         "description": "A museum planet.", "games": {"rac1": ["pal", "ntsc"]}}
        self.files = {"pal": map_zip(map_doc(disc="pal")), "ntsc": map_zip(map_doc(disc="ntsc"))}
        (self.fx.repo / "index" / "museum.json").write_text(json.dumps({"id": "museum", "repo": REPO, "path": ""}))
        self.fx.route(API, {"owner": {"login": "maker", "id": 7}})
        self.publish()

    def tearDown(self):
        self.fx.close()

    def put(self, url, data: bytes):
        self.n = getattr(self, "n", 0) + 1
        name = f"extra/map-{self.n}.bin"
        (self.fx.dir / "extra").mkdir(exist_ok=True)
        (self.fx.dir / name).write_bytes(data)
        self.fx.routes[url] = name
        (self.fx.dir / "routes.json").write_text(json.dumps(self.fx.routes))

    def publish(self, digests=None, extra_assets=()):
        tag = "museum-v1.0.0"
        assets = []
        for disc, data in self.files.items():
            name = map_check.asset_name("museum", "1.0.0", disc)
            url = f"{DL}/{tag}/{name}"
            self.put(url, data)
            digest = (digests or {}).get(disc, hashlib.sha256(data).hexdigest())
            assets.append({"name": name, "browser_download_url": url, "size": len(data),
                           "digest": f"sha256:{digest}" if digest else None, "download_count": 3})
        assets += list(extra_assets)
        self.fx.route(f"{API}/releases?per_page=100&page=1", [
            {"tag_name": tag, "draft": False, "prerelease": False, "published_at": "2026-10-30T10:00:00Z",
             "body": "First", "assets": assets}])
        for ref in ("HEAD", tag):
            self.put(f"{RAW}/{ref}/openrac-mod.json", json.dumps(self.manifest).encode())
        self.put(f"{RAW}/{tag}/README.md", b"# Museum\n")

    def build(self, out=None):
        warnings: list = []
        listed: set = set()
        index, errors, _ = b.build(self.fx.repo, b.Offline(self.fx.dir), NOW, out, False, log=warnings.append,
                                   listed=listed)
        return index, errors, warnings, listed

    def test_map_goes_to_maps_json_only(self):
        out = Path(tempfile.mkdtemp())
        try:
            index, errors, warnings, listed = self.build(out)
            self.assertEqual(errors, [])
            self.assertNotIn("museum", [m["id"] for m in index["mods"]])
            self.assertIn("museum", listed)
            maps = json.loads((out / "maps.json").read_text())
            self.assertEqual(b.validate_index(maps, {m["id"] for m in index["mods"]}, maps=True), [])
            m = maps["mods"][0]
            self.assertEqual((m["id"], m["type"], m["games"]), ("museum", "map", {"rac1": ["pal", "ntsc"]}))
            v = m["versions"][0]
            self.assertEqual((v["api"], v["platforms"], v["requires"]), (None, {}, []))
            self.assertEqual(v["maps"]["pal"], {"asset": "museum-1.0.0-pal.openrac-map",
                                                "sha256": hashlib.sha256(self.files["pal"]).hexdigest(),
                                                "size": len(self.files["pal"]), "mapId": "museum.0a1b2c3d"})
            self.assertEqual(b.validate_index(index), [])
        finally:
            shutil.rmtree(out)

    def test_empty_maps_json_is_written(self):
        (self.fx.repo / "index" / "museum.json").unlink()
        out = Path(tempfile.mkdtemp())
        try:
            self.build(out)
            maps = json.loads((out / "maps.json").read_text())
            self.assertEqual((maps["mods"], maps["format"]), ([], 1))
        finally:
            shutil.rmtree(out)

    def test_disc_without_file_is_left_out(self):
        del self.files["ntsc"]
        self.publish()
        _, _, _, listed = self.build()
        out = Path(tempfile.mkdtemp())
        try:
            self.build(out)
            v = json.loads((out / "maps.json").read_text())["mods"][0]["versions"][0]
            self.assertEqual((sorted(v["maps"]), v["games"]), (["pal"], {"rac1": ["pal"]}))
        finally:
            shutil.rmtree(out)

    def assert_skipped(self, text):
        _, errors, warnings, listed = self.build()
        self.assertEqual(errors, [])
        self.assertNotIn("museum", listed)
        self.assertTrue(any("museum" in w and text in w for w in warnings), warnings)

    def test_hash_is_required(self):
        self.publish(digests={"pal": "", "ntsc": ""})
        self.assert_skipped("no digest")

    def test_file_must_match_its_hash(self):
        self.publish(digests={"pal": "0" * 64})
        self.assert_skipped("not the file its hash names")

    def test_bad_map_file_skips_the_version(self):
        self.files["ntsc"] = map_zip(map_doc(disc="ntsc"), members={"evil.dll": b"MZ"})
        self.publish()
        self.assert_skipped("holds only map.json")

    def test_map_for_the_wrong_disc(self):
        self.files["ntsc"] = map_zip(map_doc(disc="pal"))
        self.publish()
        self.assert_skipped("named for 'ntsc'")

    def test_discs_must_be_one_map(self):
        self.files["ntsc"] = map_zip(map_doc(mid="other.00000000", disc="ntsc"))
        self.publish()
        self.assert_skipped("different maps")

    def online(self) -> dict:
        """The record of the listed online planet."""
        out = Path(tempfile.mkdtemp())
        try:
            _, errors, warnings, _ = self.build(out)
            maps = json.loads((out / "maps.json").read_text())
        finally:
            shutil.rmtree(out)
        self.assertEqual(errors, [])
        self.assertEqual(b.validate_index(maps, maps=True), [])
        self.assertEqual(len(maps["mods"]), 1, warnings)
        return maps["mods"][0]

    def test_online_map_is_one_file_for_every_disc(self):
        self.manifest["games"] = {"rac3": ["pal", "ntsc"]}
        self.files = {"online": map_file()}
        self.publish()
        m = self.online()
        self.assertEqual((m["repo"], m["games"]), (REPO, {"rac3": ["pal", "ntsc"]}))
        self.assertEqual(m["versions"][0]["maps"], {"online": {
            "asset": "museum-1.0.0-online.openrac-map", "sha256": hashlib.sha256(map_file()).hexdigest(),
            "size": len(map_file()), "mapId": "museum"}})

    def test_bad_online_map(self):
        self.manifest["games"] = {"rac3": ["pal", "ntsc"]}
        self.files = {"online": map_zip()}
        self.publish()
        self.assert_skipped("not an online map")

    def test_planet_of_this_repository(self):
        (self.fx.repo / "index" / "museum.json").unlink()
        self.manifest["games"] = {"rac3": ["pal", "ntsc"]}
        folder = self.fx.repo / "museum"
        folder.mkdir()
        (folder / "openrac-mod.json").write_text(json.dumps(self.manifest))
        listed = self.fx.repo / "openrac-mods.json"
        if listed.is_file():
            listed.write_text(json.dumps({"mods": [*json.loads(listed.read_text())["mods"], "museum"]}))
        tag, name = "museum-v1.0.0", "museum-1.0.0-online.openrac-map"
        url = f"{b.SOURCE}/releases/download/{tag}/{name}"
        self.put(url, map_file())
        sums = f"{b.SOURCE}/releases/download/{tag}/SHA256SUMS"
        self.put(sums, f"{hashlib.sha256(map_file()).hexdigest()}  {name}\n".encode())
        forge = f"{b.FORGE}/api/v1/repos/OpenRAC/openrac-mods"
        releases = f"{forge}/releases?limit=50&page=1"
        self.fx.route(releases, json.loads((self.fx.dir / self.fx.routes[releases]).read_text()) + [
            {"tag_name": tag, "draft": False, "prerelease": False, "published_at": "2026-10-30T10:00:00Z", "body": "First",
             "assets": [{"name": name, "browser_download_url": url, "size": len(map_file())},
                        {"name": "SHA256SUMS", "browser_download_url": sums, "size": 100}]}])
        self.put(f"{forge}/raw/museum/openrac-mod.json?ref={tag}", json.dumps(self.manifest).encode())
        m = self.online()
        self.assertEqual((m["repo"], m["path"], list(m["versions"][0]["maps"])), (b.SOURCE, "museum", ["online"]))

    def test_map_id_has_one_owner(self):
        (self.fx.repo / "index" / "copycat.json").write_text(json.dumps(
            {"id": "copycat", "repo": "https://github.com/maker/copycat", "path": ""}))
        api, raw, dl = (API.replace("museum", "copycat"), RAW.replace("museum", "copycat"),
                        DL.replace("museum", "copycat"))
        self.fx.route(api, {"owner": {"login": "maker", "id": 7}})
        name = map_check.asset_name("copycat", "1.0.0", "pal")
        self.put(f"{dl}/copycat-v1.0.0/{name}", self.files["pal"])
        self.fx.route(f"{api}/releases?per_page=100&page=1", [
            {"tag_name": "copycat-v1.0.0", "draft": False, "published_at": "2026-10-30T11:00:00Z", "assets": [
                {"name": name, "browser_download_url": f"{dl}/copycat-v1.0.0/{name}", "size": len(self.files["pal"]),
                 "digest": "sha256:" + hashlib.sha256(self.files["pal"]).hexdigest()}]}])
        manifest = dict(self.manifest, id="copycat", games={"rac1": ["pal"]})
        for ref in ("HEAD", "copycat-v1.0.0"):
            self.put(f"{raw}/{ref}/openrac-mod.json", json.dumps(manifest).encode())
        _, errors, warnings, listed = self.build()
        self.assertEqual(errors, [])
        self.assertIn("museum", listed)
        self.assertNotIn("copycat", listed)
        self.assertTrue(any("copycat: skipped 1.0.0: map museum.0a1b2c3d is museum's" in w for w in warnings), warnings)

    def test_no_map_file(self):
        self.files = {}
        self.publish()
        self.assert_skipped("no museum-1.0.0-<disc>.openrac-map")

    def test_manifest_rules(self):
        for change, text in (({"games": {"rac2": ["pal"]}}, "maps are for rac1, rac3 only"),
                             ({"games": {"rac1": ["us"]}}, "a map's discs"),
                             ({"games": {"rac1": ["pal"], "rac3": ["pal"]}}, "for one game"),
                             ({"requires": [{"id": "lock-strafe"}]}, "needs no other mods"),
                             ({"hooks": ["rac1.pad.process_report"]}, "needs no other mods")):
            self.manifest = dict(self.manifest, **change)
            self.publish()
            _, errors, warnings, listed = self.build()
            self.assertNotIn("museum", listed, change)
            self.assertTrue(any(text in x for x in errors + warnings), (change, errors, warnings))
            self.manifest = {k: v for k, v in self.manifest.items() if k not in change}
            self.manifest["games"] = {"rac1": ["pal", "ntsc"]}

    def test_checked_once(self):
        _, _, _, _ = self.build()
        out = Path(tempfile.mkdtemp())
        try:
            self.build(out)
            self.fx.route(b.MEDIA_BASE + "maps.json", json.loads((out / "maps.json").read_text()))
        finally:
            shutil.rmtree(out)
        http = b.Offline(self.fx.dir)
        b.build(self.fx.repo, http, NOW, None, True, log=lambda _: None)
        self.assertFalse(any(u.endswith(".openrac-map") for u in http.seen), "a listed map is not downloaded again")

    def test_swapped_file_keeps_the_first(self):
        out = Path(tempfile.mkdtemp())
        try:
            self.build(out)
            prev = json.loads((out / "maps.json").read_text())
        finally:
            shutil.rmtree(out)
        self.fx.route(b.MEDIA_BASE + "maps.json", prev)
        self.files["pal"] = map_zip(map_doc(disc="pal", name="Changed"))
        self.publish()
        out = Path(tempfile.mkdtemp())
        try:
            _, _, warnings, _ = self.build(out)
            now = json.loads((out / "maps.json").read_text())
            self.assertEqual(now["mods"][0]["versions"], prev["mods"][0]["versions"])
            self.assertTrue(any("changed after" in w for w in warnings))
        finally:
            shutil.rmtree(out)

    def test_validate_keeps_maps_apart(self):
        out = Path(tempfile.mkdtemp())
        try:
            index, _, _, _ = self.build(out)
            maps = json.loads((out / "maps.json").read_text())
        finally:
            shutil.rmtree(out)
        mixed = dict(index, mods=sorted(index["mods"] + maps["mods"], key=lambda m: m["id"]))
        self.assertTrue(any("maps go in maps.json" in e for e in b.validate_index(mixed)))
        self.assertTrue(any("maps go in maps.json" in e for e in b.validate_index(index, maps=True)))
        broken = json.loads(json.dumps(maps))
        broken["mods"][0]["versions"][0]["maps"]["pal"]["asset"] = "evil.zip"
        self.assertTrue(any("map file pal" in e for e in b.validate_index(broken, maps=True)))
        broken = json.loads(json.dumps(maps))
        broken["mods"][0]["versions"][0]["platforms"] = {"any": {"asset": "x", "sha256": SHA, "size": 1}}
        self.assertTrue(any("no archives" in e for e in b.validate_index(broken, maps=True)))


if __name__ == "__main__":
    unittest.main()
