# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""forge_release.py: which releases stay, and what a draft must hold before it is published."""

import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import forge_release as f  # noqa: E402

SHA = "a" * 40


def release(rid, tag, draft=False, assets=()):
    return {"id": rid, "tag_name": tag, "draft": draft,
            "assets": [{"id": i, "name": name, "size": size} for i, (name, size) in enumerate(assets)]}


class PruneTest(unittest.TestCase):
    def test_the_two_newest_stay(self):
        found = [release(1, "demo-v1.0.0"), release(2, "demo-v1.10.0"), release(3, "demo-v1.2.0"),
                 release(4, "demo-v1.10.0-beta.1"), release(5, "demo-v2.0.0", draft=True),
                 release(6, "demo-two-v9.0.0"), release(7, "index")]
        self.assertEqual([r["tag_name"] for r in f.versions_of("demo", found)],
                         ["demo-v1.10.0", "demo-v1.10.0-beta.1", "demo-v1.2.0", "demo-v1.0.0"])
        deleted = []

        def call(method, path, **_):
            rid = int(path.rsplit("/", 1)[1])
            if method == "DELETE":
                deleted.append(rid)
            return next(r for r in found if r["id"] == rid)

        with mock.patch.object(f, "releases", lambda: found), mock.patch.object(f, "call", call), \
                mock.patch("builtins.print"):
            f.prune(SimpleNamespace(mod="demo"))
        self.assertEqual(deleted, [3, 1])


class StagingTest(unittest.TestCase):
    def check(self, assets, lists, systems=("linux", "macos"), whole=True):
        draft = release(1, "demo-v1.0.0", draft=True, assets=assets)
        with mock.patch.object(f, "drafts", lambda tag: [draft]), mock.patch.object(f, "lists", lambda r: lists), \
                mock.patch.object(f, "assets_of", lambda r: r["assets"]):
            return f.check_staging("demo-v1.0.0", SHA, list(systems), whole)

    def listed(self, system, files, sha=SHA):
        return {"tag": "demo-v1.0.0", "system": system, "sha": sha,
                "files": {name: {"size": size, "sha256": "0" * 64} for name, size in files}}

    def test_ready(self):
        lists = {"linux": self.listed("linux", [("a.zip", 3)]), "macos": self.listed("macos", [("b.zip", 4)])}
        assets = [("a.zip", 3), ("b.zip", 4), ("stage-linux.json", 9), ("stage-macos.json", 9)]
        _, expected, have = self.check(assets, lists)
        self.assertEqual((sorted(expected), sorted(have)), (["a.zip", "b.zip"], ["a.zip", "b.zip"]))

    def test_what_stops_it(self):
        good = {"linux": self.listed("linux", [("a.zip", 3)]), "macos": self.listed("macos", [("b.zip", 4)])}
        cases = [
            ([("a.zip", 3)], {"linux": good["linux"]}, "no files from macos"),
            ([("a.zip", 3), ("b.zip", 4)], {**good, "macos": self.listed("macos", [("b.zip", 4)], "b" * 40)}, "macos was built from"),
            ([("a.zip", 3), ("b.zip", 2)], good, "b.zip is not whole"),
            ([("a.zip", 3)], good, "b.zip is missing"),
            ([("a.zip", 3), ("b.zip", 4), ("c.zip", 1)], good, "c.zip is not from this commit's builds"),
            ([("a.zip", 3), ("b.zip", 4), ("stage-windows.json", 1)], good, "a system this release does not build"),
        ]
        for assets, lists, why in cases:
            with self.assertRaisesRegex(f.ForgeError, why):
                self.check(assets, lists)

    def test_a_part_of_the_systems_may_be_fetched(self):
        lists = {"linux": self.listed("linux", [("a.zip", 3)]), "release": self.listed("release", [("SHA256SUMS", 1)])}
        _, expected, _ = self.check([("a.zip", 3), ("SHA256SUMS", 1)], lists, systems=("linux",), whole=False)
        self.assertEqual(list(expected), ["a.zip"])


if __name__ == "__main__":
    unittest.main()
