# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""scenes.py's keys and texts: as the port keys a subtitle line, as the dump writes its text."""
import struct
import unittest

import scenes


class ScenesTest(unittest.TestCase):
    def test_key_is_the_ports(self):
        # The port's own test hashes "Hello" (port/tests/mod_visuals_test.cpp).
        self.assertEqual(scenes.line_key(b"Hello"), "line:F55C314B")

    def test_text_as_the_dump_writes_it(self):
        self.assertEqual(scenes.from_game(b"Press \x10 now\xad \x84 \x0c!"), "Press [CROSS] now{AD} á {0C}!")

    def test_a_chunks_lines(self):
        # A chunk with its list at 0x400: two lines (the second with no first language) and the end.
        chunk = bytearray(0x400)
        struct.pack_into("<i", chunk, 4, 0x400)
        chunk += struct.pack("<hh6H", 0, 10, 0x30, 0x36, 0, 0, 0, 0)
        chunk += struct.pack("<hh6H", 11, 20, 0, 0x36, 0, 0, 0, 0)
        chunk += struct.pack("<hh6H", -1, 0, 0, 0, 0, 0, 0, 0)
        chunk += b"Hello\0Ahoj\0"
        self.assertEqual(scenes.subtitles(bytes(chunk)), [b"Hello"])
        self.assertEqual(scenes.subtitles(bytes(8)), [])


if __name__ == "__main__":
    unittest.main()
