# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""tools/game_disc.py and tools/keys.py without a disc: the keys and texts as the port and the dump
have them, a chunk's subtitles, and another disc's keys matched to PAL v2.00's."""
import struct
import unittest

import game_disc
import keys


class GameDiscTest(unittest.TestCase):
    def test_line_key_is_the_ports(self):
        # The port's own test hashes "Hello" (port/tests/mod_visuals_test.cpp).
        self.assertEqual(game_disc.line_key(b"Hello"), "line:F55C314B")

    def test_text_as_the_dump_writes_it(self):
        self.assertEqual(game_disc.from_game(b"Press \x10 now\xad \x84 \x0c!"), "Press [CROSS] now{AD} \u00e1 {0C}!")

    def test_a_chunks_subtitles(self):
        chunk = bytearray(0x400)
        struct.pack_into("<i", chunk, 4, 0x400)
        chunk += struct.pack("<hh6H", 0, 10, 0x30, 0x36, 0, 0, 0, 0)
        chunk += struct.pack("<hh6H", 11, 20, 0, 0x36, 0, 0, 0, 0)
        chunk += struct.pack("<hh6H", -1, 0, 0, 0, 0, 0, 0, 0)
        chunk += b"Hello\0Ahoj\0"
        self.assertEqual(game_disc._subtitles(bytes(chunk)), [(0, b"Hello")])
        self.assertEqual(game_disc._subtitles(bytes(8)), [])


class KeysTest(unittest.TestCase):
    def test_messages_by_text(self):
        pal = {0x11: (-1, b"a"), 0x12: (-1, b"b"), 0x20: (-1, b"c"), 0x30: (-1, b"d")}
        other = {0x10: (-1, b"a"), 0x11: (-1, b"b"), 0x20: (-1, b"e"), 0x30: (-1, b"d")}
        self.assertEqual(keys.message_keys(pal, other),
                         {"id:0010": "id:0011", "id:0011": "id:0012", "id:0020": "-"})

    def test_lines_by_place(self):
        pal = {(0, 1): [b"one", b"two", b"three"]}
        other = {(0, 1): [b"one", b"Two!", b"three"]}
        self.assertEqual(keys.line_keys(pal, other),
                         {game_disc.line_key(b"Two!"): game_disc.line_key(b"two")})


if __name__ == "__main__":
    unittest.main()
