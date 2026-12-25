# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""tools/online_map_file.py: the strict reader of an online map's file."""
from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import online_map_file as f  # noqa: E402

PHOTO = bytes(range(256)) * 4 + bytes(256 * 128)


def map_file(name="Frozen Arena", maker="Kate", base=41, blocks=None) -> bytes:
    """A map file with BLOCKS [(tag, bytes)]: by default its spawn points and a menu photo."""
    if blocks is None:
        blocks = [("SPWN", struct.pack("<9H", 8, *range(8))), ("PHOT", PHOTO)]
    at, table, content = f.HEAD.size + f.BLOCK.size * len(blocks), b"", b""
    for tag, data in blocks:
        content += bytes(-(at + len(content)) % 16)
        table += f.BLOCK.pack(tag.encode(), at + len(content), len(data), 0)
        content += data
    return f.HEAD.pack(f.MAGIC, at + len(content), base, 0, name.encode(), maker.encode(), len(blocks)) + table + content


class File(unittest.TestCase):
    def refused(self, data: bytes, text: str) -> None:
        with self.assertRaises(f.MapFileError) as e:
            f.read(data)
        self.assertIn(text, str(e.exception))

    def test_good_map(self):
        m = f.read(map_file())
        self.assertEqual((m.name, m.maker, m.base, m.parts), ("Frozen Arena", "Kate", 41, ["SPWN", "PHOT"]))

    def test_every_cut_is_refused(self):
        data = map_file()
        for size in (0, 50, 111, 140, 170, len(data) - 1):
            with self.assertRaises(f.MapFileError):
                f.read(data[:size])

    def test_wrong_numbers(self):
        spawns = lambda *n: [("SPWN", struct.pack(f"<{len(n) + 1}H", len(n), *n))]  # noqa: E731
        self.refused(map_file(base=39), "not an online map")
        self.refused(map_file(name=" x"), "name")
        self.refused(map_file(blocks=[("PHOT", PHOTO)]), "changes nothing")
        self.refused(map_file(blocks=[("EVIL", b"x")]), "does not know")
        self.refused(map_file(blocks=spawns(1, 2, 3)), "3 spawn points")
        self.refused(map_file(blocks=spawns(*[1] * 8)), "twice")
        self.refused(map_file(blocks=[("SPWN", struct.pack("<9H", 8, *range(8)) + b"\0\0")]), "after its end")
        self.refused(map_file(blocks=[("AREA", struct.pack("<2H", 1, 0) + f.AREA.pack(0, 1, *[float("nan")] * 12))]),
                     "not finite")
        self.refused(map_file(blocks=[("COLL", bytes(32) + struct.pack("<3I", 8, 1, (1 << 30) | 4) + bytes(4))]),
                     "do not make the size")


if __name__ == "__main__":
    unittest.main()
