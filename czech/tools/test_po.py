# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""tools/po.py: the translator's round trip (work, save) keeps the game's text out of the
repository's PO, check finds what is wrong, and build writes only the translated texts."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import po  # noqa: E402

# A template as the developer's dump writes it: made-up texts, not the game's.
TEMPLATE = (
    'msgid ""\nmsgstr ""\n"Content-Type: text/plain; charset=UTF-8\\n"\n\n'
    'msgctxt "id:523E"\nmsgid "Press [CROSS] to jump"\nmsgstr ""\n\n'
    'msgctxt "id:526E"\nmsgid "Talk to {0C}Al{08}"\nmsgstr ""\n\n'
    'msgctxt "line:89ABCDEF"\nmsgid "First line\\nSecond \\"quoted\\""\nmsgstr ""\n'
)


class RoundTrip(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())
        self.pot = self.dir / "rac1-pal.pot"
        self.pot.write_text(TEMPLATE, encoding="utf-8")
        self.repo = self.dir / "rac1.po"
        self.work = self.dir / "work.po"

    def translate(self, key, text, fuzzy=False):
        entries = po.read_po(self.work)
        entries[key].text = text
        entries[key].fuzzy = fuzzy
        po.write_po(self.work, entries, True, po.HEADER)

    def test_work_save_keeps_game_text_out(self):
        self.assertEqual(po.main(["work", str(self.pot), "--po", str(self.repo), "-o", str(self.work)]), 0)
        work = po.read_po(self.work)
        self.assertEqual(work["id:523E"].source, "Press [CROSS] to jump")
        self.assertEqual(work["line:89ABCDEF"].source, 'First line\nSecond "quoted"')

        self.translate("id:523E", "Stiskni [CROSS] pro skok")
        self.translate("line:89ABCDEF", "První řádek\nDruhý „v uvozovkách“", fuzzy=True)
        self.assertEqual(po.main(["save", str(self.work), "--po", str(self.repo)]), 0)

        text = self.repo.read_text(encoding="utf-8")
        self.assertNotIn("Press", text)
        self.assertNotIn("First line", text)
        repo = po.read_po(self.repo)
        self.assertEqual(repo["id:523E"].source, "id:523E")
        self.assertEqual(repo["id:523E"].text, "Stiskni [CROSS] pro skok")
        self.assertTrue(repo["line:89ABCDEF"].fuzzy)
        self.assertNotIn("id:526E", repo)

        # Working again from the repository keeps the Czech and the flag.
        self.work.unlink()
        po.main(["work", str(self.pot), "--po", str(self.repo), "-o", str(self.work)])
        work = po.read_po(self.work)
        self.assertEqual(work["id:523E"].text, "Stiskni [CROSS] pro skok")
        self.assertTrue(work["line:89ABCDEF"].fuzzy)
        self.assertEqual(po.main(["check", str(self.repo), "--pot", str(self.pot)]), 0)

    def test_check_finds_tags_and_game_text(self):
        po.main(["work", str(self.pot), "--po", str(self.repo), "-o", str(self.work)])
        self.translate("id:526E", "Mluv s Alem")
        po.main(["save", str(self.work), "--po", str(self.repo)])
        bad = po.problems(po.read_po(self.repo), po.read_po(self.pot))
        self.assertEqual(len(bad), 1)
        self.assertIn("missing {0C} {08}", bad[0])
        self.assertEqual(po.main(["check", str(self.repo), "--pot", str(self.pot)]), 1)
        # The work file (game text in msgid) is refused as the repository's.
        self.assertEqual(po.main(["check", str(self.work)]), 1)

    def test_build_has_only_translated(self):
        entries = {
            "id:523E": po.Entry("id:523E", "id:523E", "Skok \"ř\"\n"),
            "id:526E": po.Entry("id:526E", "id:526E", "Ne", fuzzy=True),
            "line:89ABCDEF": po.Entry("line:89ABCDEF", "line:89ABCDEF", ""),
        }
        cpp = po.build("rac1", entries, {"pal1": {"id:10": "id:11", "id:20": "-"}})
        self.assertIn("std::array<Text, 1> k_rac1_texts", cpp)
        self.assertIn('{k_text_id, 0x523Eu, "Skok \\"\\305\\231\\"\\012"}', cpp)
        self.assertNotIn("Ne", cpp)
        self.assertIn("std::array<DiscKey, 2> k_rac1_pal1_keys", cpp)
        self.assertIn("{k_text_id, 0x10u, 0x11u, false}", cpp)
        self.assertIn("{k_text_id, 0x20u, 0x0u, true}", cpp)
        self.assertIn('if (disc == "pal1")', cpp)

    def test_quote_round_trip(self):
        for text in ["", "a", 'a "b" \\ c', "one\ntwo\n", "tab\there"]:
            lines = po.quote(text).split("\n")
            self.assertEqual("".join(po.unquote(l) for l in lines), text)


if __name__ == "__main__":
    unittest.main()
