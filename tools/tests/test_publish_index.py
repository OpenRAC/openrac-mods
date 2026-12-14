# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""publish_index.py: the minisign key from the secret, however it was pasted."""

import base64
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import publish_index as p  # noqa: E402
except ImportError:  # py-minisign is only in the index environment
    p = None

FILE = "untrusted comment: minisign encrypted secret key\nRWRTY0Iy" + "A" * 200 + "\n"


@unittest.skipIf(p is None, "py-minisign is not installed")
class KeyFileTest(unittest.TestCase):
    def test_every_way_it_is_pasted(self):
        for text in (FILE, FILE.replace("\n", "\r\n"), FILE.replace("\n", "\\n"), FILE.replace("\n", " "),
                     base64.b64encode(FILE.encode()).decode(), FILE.split("\n")[1]):
            got = p.key_file(text).decode()
            self.assertEqual(got.splitlines()[1], FILE.split("\n")[1])
            self.assertTrue(got.startswith("untrusted comment:"))
            self.assertEqual(len(got.splitlines()), 2)

    def test_not_a_key(self):
        with self.assertRaises(SystemExit):
            p.key_file("a\nb\nc")


if __name__ == "__main__":
    unittest.main()
