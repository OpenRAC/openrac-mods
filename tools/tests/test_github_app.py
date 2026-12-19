# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""github_app.py: the App's key and id as secrets come."""

import base64
import json
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import github_app as g  # noqa: E402


class AppKeyTest(unittest.TestCase):
    def test_a_key_pasted_on_one_line_still_signs(self):
        key = subprocess.run(["openssl", "genrsa", "2048"], capture_output=True, text=True, check=True).stdout
        for text in (key, key.replace("\n", "\r\n"), key.replace("\n", "\\n"), key.replace("\n", " "),
                     base64.b64encode(key.encode()).decode()):
            self.assertEqual(g.app_jwt("1", text).count("."), 2)
        with self.assertRaisesRegex(g.GitHubError, "no BEGIN line"):
            g.app_jwt("1", "not a key")

    def test_the_app_id_goes_as_a_number(self):
        key = subprocess.run(["openssl", "genrsa", "2048"], capture_output=True, text=True, check=True).stdout
        for app_id, want in (("123456", 123456), ("123456\n", 123456), ('"123456"', 123456), ("Iv23abc", "Iv23abc")):
            body = g.app_jwt(app_id, key).split(".")[1]
            self.assertEqual(json.loads(base64.urlsafe_b64decode(body + "==="))["iss"], want)


if __name__ == "__main__":
    unittest.main()
