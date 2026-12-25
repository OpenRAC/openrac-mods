# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""tools/mod_release.py: the rules a release is checked by."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import mod_release as r  # noqa: E402
from test_online_map_file import map_file  # noqa: E402

MOD = {"id": "difficulty", "folder": "difficulty-mod", "version": "1.5.3", "type": "native"}


class Rules(unittest.TestCase):
    def test_a_newer_version_is_released(self):
        got = r.check(MOD, "a" * 40, {"difficulty-v1.5.2": "b" * 40}, False)
        self.assertEqual(got["tag"], "difficulty-v1.5.3")

    def test_an_older_version_needs_allow_older(self):
        have = {"difficulty-v1.6.0": "b" * 40}
        with self.assertRaises(r.ReleaseError):
            r.check(MOD, "a" * 40, have, False)
        self.assertEqual(r.check(MOD, "a" * 40, have, True)["tag"], "difficulty-v1.5.3")

    def test_a_tag_on_another_commit_stops_it(self):
        with self.assertRaises(r.ReleaseError):
            r.check(MOD, "a" * 40, {"difficulty-v1.5.3": "b" * 40}, False)

    def test_a_tag_on_this_commit_is_finished(self):
        self.assertEqual(r.check(MOD, "a" * 40, {"difficulty-v1.5.3": "a" * 40}, False)["sha"], "a" * 40)

    def test_another_mods_tags_do_not_count(self):
        self.assertTrue(r.check(MOD, "a" * 40, {"difficulty-mod-v9.0.0": "b" * 40}, False))

    def test_a_pre_release_sorts_before_its_release(self):
        self.assertLess(r.semver_key("1.5.3-rc.1"), r.semver_key("1.5.3"))
        self.assertLess(r.semver_key("1.5.3"), r.semver_key("1.5.10"))

    def test_the_jobs_that_stage_its_files(self):
        self.assertEqual(r.systems(MOD), ["linux_x86_64", "android_arm64", "windows_x86_64", "macos"])
        self.assertEqual(r.systems({**MOD, "type": "script"}), ["scripts"])
        self.assertEqual(r.systems({**MOD, "id": "archipelago"})[-1], "apworld")

    def test_a_pushed_tag_releases_nothing(self):
        with mock.patch.object(r, "tags", lambda: {}):
            got = r.plan({"CI_PIPELINE_EVENT": "tag", "CI_COMMIT_TAG": "difficulty-v9.9.9", "CI_COMMIT_SHA": "a" * 40})
        self.assertEqual(got["releases"], [])

    def test_a_bad_version_stops_it(self):
        with self.assertRaises(r.ReleaseError):
            r.check({**MOD, "version": "1.5"}, "a" * 40, {}, False)

    def test_the_files_of_a_release(self):
        native = r.expected(MOD, "1.5.3")
        self.assertIn("difficulty-1.5.3-android-arm64.zip", native)
        self.assertEqual(native[0], "difficulty-1.5.3.zip")
        self.assertEqual(r.expected({**MOD, "type": "script"}, "1.5.3"), ["difficulty-1.5.3.zip", "SHA256SUMS"])
        planet = {**MOD, "type": "map", "games": {"rac1": ["pal", "ntsc"]}}
        self.assertEqual(r.expected(planet, "1.0.0"), ["difficulty-1.0.0-pal.openrac-map", "difficulty-1.0.0-ntsc.openrac-map",
                                                       "SHA256SUMS"])
        planet["games"] = {"rac3": ["pal", "ntsc"]}
        self.assertEqual(r.expected(planet, "1.0.0"), ["difficulty-1.0.0-online.openrac-map", "SHA256SUMS"])
        self.assertEqual(r.systems(planet), ["scripts"])
        self.assertIn("rac1.apworld", r.expected({**MOD, "id": "archipelago"}, "2.5.15"))

    def test_a_planet_is_checked_and_packed(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            planet = {**MOD, "folder": "arena", "version": "1.0.0", "type": "map", "games": {"rac3": ["pal"]}}
            name = "difficulty-1.0.0-online.openrac-map"
            (root / "arena").mkdir()
            with mock.patch.object(r, "ROOT", root):
                for data in (None, b"hello"):
                    if data:
                        (root / "arena" / name).write_bytes(data)
                    with self.assertRaises(r.ReleaseError):
                        r.pack_map(planet, root / "dist")
                (root / "arena" / name).write_bytes(map_file())
                r.pack_map(planet, root / "dist")
            self.assertEqual((root / "dist" / name).read_bytes(), map_file())


if __name__ == "__main__":
    unittest.main()
