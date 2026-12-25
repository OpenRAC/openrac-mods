#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Reads an online map of Up Your Arsenal (.openrac-map) before the index lists it.

The file holds numbers and pictures only (OpenRAC docs/port/MULTIPLAYER_MAPS.md). This is the
strict reader of OpenRAC Editor (openrac/tools/online_map_file.py) without numpy: keep the two
alike. Everything the file alone can show is checked; the game checks the rest against its disc.

    python3 tools/online_map_file.py FILE.openrac-map
"""
from __future__ import annotations

import math
import struct
import sys
from array import array
from dataclasses import dataclass, field

MAGIC = b"ORACMAP1"
SUFFIX = ".openrac-map"
HEAD = struct.Struct("<8sIHH32s32sI12x")
BLOCK = struct.Struct("<4s3I")
MOST_FILE = 32 << 20
MOST_BLOCKS = 16
BASE_MAPS = range(40, 50)
NAME_LONGEST, MAKER_LONGEST = 20, 31
MOST_OBJECTS = 1351
# Bytes: the game's space for the gameplay file, and the most a map adds to its base map's.
MOST_GAMEPLAY, MOST_ADDED = 3407872, 524288
FEWEST_SPAWNS, MOST_SPAWNS = 8, 64
MOST_INSTANCES = 4096
MOST_PICTURES, MOST_MATERIALS, MOST_DRAWS, MOST_PIECES = 64, 512, 8192, 4096
MOST_POINTS = MOST_TRIANGLES = 1_000_000
PICTURE_SIZES = (8, 16, 32, 64, 128, 256, 512)
MENU_PICTURES = {"PHOT": (256, 128), "PLAN": (256, 256)}
# The kinds of areas, in the format's order.
KINDS = ("cuboid", "sphere", "cylinder", "pill")
NO_AREA = 0xFFFF
# A point number with this bit is a corner of the base ground; a material's picture with
# OWN_PICTURE is one of the file's own.
BASE_CORNER = 0x80000000
OWN_PICTURE = 0x8000
# The steps of the collision block.
OWN, COPY, ZERO = 0, 1, 2
LONGEST_STEP = (1 << 30) - 1
# One of these makes a map; PHOT and PLAN alone do not.
CONTENT = ("OBJS", "AREA", "SPWN", "SETT", "COLL", "TERR", "TIES", "SHRB")
TAGS = (*CONTENT, *MENU_PICTURES)

OBJECT = struct.Struct("<2Hh2x7f3i3Bx4x")
AREA = struct.Struct("<BxH12f")
INSTANCE = struct.Struct("<H2x12f")
SETTINGS = struct.Struct("<3Bx3Bx5f")
GROUND = struct.Struct("<32s2H4I")
POINT = struct.Struct("<5f4B")


class MapFileError(ValueError):
    """What is wrong with a map file."""


@dataclass
class MapFile:
    """What the index needs of a map: its base map, its names and its menu pictures
    {tag: (width, height, 256 RGBA colours, a byte for each pixel)}."""
    base: int
    name: str
    maker: str
    parts: list[str]
    pictures: dict[str, tuple[int, int, bytes, bytes]] = field(default_factory=dict)


def name_ok(text: str, longest: int) -> bool:
    """Whether TEXT can stand in the file: space to ~, no space at its ends, LONGEST at most."""
    return len(text) <= longest and text == text.strip(" ") and all(" " <= c <= "~" for c in text)


class Reader:
    """Reads one block from its start to its end; every read checks the room left."""

    def __init__(self, tag: str, data: bytes) -> None:
        self.tag, self.data, self.at = tag, data, 0

    def need(self, true: object, what: str) -> None:
        if not true:
            raise MapFileError(f"{self.tag}: {what}")

    def take(self, size: int) -> bytes:
        self.need(size <= len(self.data) - self.at, "ends too early")
        self.at += size
        return self.data[self.at - size:self.at]

    def unpack(self, layout: struct.Struct | str) -> tuple:
        """The next values in LAYOUT; its floats must be finite."""
        layout = struct.Struct(layout) if isinstance(layout, str) else layout
        raw = self.take(layout.size)
        values = layout.unpack(raw)
        self.need(all(math.isfinite(v) for v in values if isinstance(v, float)), "a number that is not finite")
        # Packed again, the bytes marked zero are zero.
        self.need(layout.pack(*values) == raw, "bytes that must be zero are not")
        return values

    def zeros(self, to: int) -> None:
        """The zeros up to a multiple of TO."""
        self.need(not any(self.take(-self.at % to)), "bytes that must be zero are not")

    def numbers(self, kind: str, count: int) -> array:
        """COUNT numbers of KIND, "H" or "I"."""
        out = array(kind)
        out.frombytes(self.take({"H": 2, "I": 4}[kind] * count))
        if sys.byteorder == "big":
            out.byteswap()
        return out

    def end(self) -> None:
        self.need(self.at == len(self.data), "bytes after its end")


def rising(numbers, below: int) -> bool:
    """Whether NUMBERS rise, each once, all under BELOW."""
    return all(a < b for a, b in zip(numbers, numbers[1:])) and (not numbers or numbers[-1] < below)


def read_changes(r: Reader, layout: struct.Struct, most: int) -> tuple[int, list[tuple]]:
    """The counts, the removed numbers, and the changed and added records."""
    count, removed, changed, added = r.unpack("<4H")
    gone = r.numbers("H", removed).tolist()
    r.zeros(4)
    r.need(rising(gone, count), "the removed numbers do not rise or name nothing")
    r.need(count - removed + added <= most, f"more than {most}")
    records = [r.unpack(layout) for _ in range(changed + added)]
    numbers = [v[0] for v in records[:changed]]
    r.need(rising(numbers, count) and not set(numbers) & set(gone),
           "the changed numbers do not rise, or name nothing or a removed one")
    r.need(all(v[0] < count for v in records[changed:]), "a copy of nothing")
    return count, records


def read_objects(r: Reader) -> None:
    count, records = read_changes(r, OBJECT, MOST_OBJECTS)
    for v in records:
        r.need(v[1] < count, "settings of an object the base map does not have")
        r.need(v[9] > 0 and v[2] >= -1, "a scale or a group out of range")


def read_areas(r: Reader) -> None:
    changed, added = r.unpack("<2H")
    areas = [r.unpack(AREA) for _ in range(changed + added)]
    r.need(all(v[0] < len(KINDS) for v in areas), "an unknown kind of area")
    keys = [v[:2] for v in areas[:changed]]
    r.need(all(a < b for a, b in zip(keys, keys[1:])), "the changed areas do not rise")


def read_spawns(r: Reader) -> None:
    count, = r.unpack("<H")
    r.need(FEWEST_SPAWNS <= count <= MOST_SPAWNS, f"{count} spawn points")
    r.need(len(set(r.numbers("H", count))) == count, "a spawn point twice")


def read_collision(r: Reader) -> None:
    r.take(32)
    size, count = r.unpack("<2I")
    made = 0
    for _ in range(count):
        word, = r.unpack("<I")
        kind, length = word >> 30, word & LONGEST_STEP
        r.need(kind <= ZERO and length > 0, "an unknown or an empty step")
        made += length
        if kind == OWN:
            r.take(length)
            r.zeros(4)
        elif kind == COPY:
            r.unpack("<I")
    r.need(made == size, "the steps do not make the size it says")


def read_ground(r: Reader) -> None:
    _, pictures, materials, points, draws, runs, triangles = r.unpack(GROUND)
    r.need(pictures <= MOST_PICTURES and materials <= MOST_MATERIALS and points <= MOST_POINTS
           and draws <= MOST_DRAWS and triangles <= MOST_TRIANGLES, "more than the game takes")
    for _ in range(pictures):
        width, height = r.unpack("<2H")
        r.need(width in PICTURE_SIZES and height in PICTURE_SIZES, f"a picture of {width} x {height}")
        r.take(width * height * 4)
    for _ in range(materials):
        picture, across, down = r.unpack("<H2B")
        r.need(picture < OWN_PICTURE or picture - OWN_PICTURE < pictures, "a material without its picture")
        r.need(across <= 1 and down <= 1, "an unknown wrap")
    r.need(all(math.isfinite(x) for v in POINT.iter_unpack(r.take(POINT.size * points)) for x in v[:5]),
           "a number that is not finite")
    heads = [r.unpack("<2H2I") for _ in range(draws)]
    r.need(all(a[0] <= b[0] for a, b in zip(heads, heads[1:])) and all(h[0] < MOST_PIECES for h in heads),
           "the pieces do not rise")
    r.need(all(h[1] < materials for h in heads), "a draw without its material")
    r.need(sum(h[2] for h in heads) == runs and sum(h[3] for h in heads) == triangles,
           "the draws do not add up to the runs and triangles")
    r.need(all(r.numbers("I", runs * 2)[1::2]), "an empty run")
    r.need(all(c >= BASE_CORNER or c < points for c in r.numbers("I", triangles * 3)), "a point that is not there")


def read_name(raw: bytes, shortest: int, longest: int) -> str:
    """A name of the head: its characters, then zeros."""
    text = raw.rstrip(b"\0").decode("latin-1")
    if not name_ok(text, longest) or len(text) < shortest:
        raise MapFileError("the name can't be shown")
    return text


def read_blocks(data: bytes, count: int) -> dict[str, bytes]:
    """The blocks by their tag, each where the one before it ends."""
    if not 1 <= count <= MOST_BLOCKS or HEAD.size + BLOCK.size * count > len(data):
        raise MapFileError("a wrong number of blocks")
    out, end = {}, HEAD.size + BLOCK.size * count
    for i in range(count):
        raw, at, size, zero = BLOCK.unpack_from(data, HEAD.size + BLOCK.size * i)
        tag = raw.decode("latin-1")
        if tag not in TAGS:
            raise MapFileError("the map holds a part this check does not know")
        start = end + -end % 16
        if tag in out or zero or at != start or size > len(data) - at or any(data[end:at]):
            raise MapFileError(f"{tag}: the block is not where it belongs")
        out[tag], end = data[at:at + size], at + size
    if end != len(data):
        raise MapFileError("bytes after the last block")
    return out


READERS = {"OBJS": read_objects, "AREA": read_areas, "SPWN": read_spawns, "COLL": read_collision,
           "TERR": read_ground, "SETT": lambda r: r.unpack(SETTINGS),
           "TIES": lambda r: read_changes(r, INSTANCE, MOST_INSTANCES),
           "SHRB": lambda r: read_changes(r, INSTANCE, MOST_INSTANCES)}


def read(data: bytes) -> MapFile:
    """The map in DATA. One wrong number refuses it."""
    if len(data) < HEAD.size or len(data) > MOST_FILE:
        raise MapFileError("not a map file's size")
    magic, size, base, zero, name, maker, count = HEAD.unpack_from(data)
    if magic != MAGIC or size != len(data) or base not in BASE_MAPS or zero or any(data[84:96]):
        raise MapFileError("not an online map from OpenRAC Editor's Share Map")
    blocks = read_blocks(data, count)
    if not set(blocks) & set(CONTENT):
        raise MapFileError("the map changes nothing")
    out = MapFile(base, read_name(name, 1, NAME_LONGEST), read_name(maker, 0, MAKER_LONGEST), list(blocks))
    for tag, block in blocks.items():
        r = Reader(tag, block)
        if tag in MENU_PICTURES:
            width, height = MENU_PICTURES[tag]
            out.pictures[tag] = (width, height, r.take(1024), r.take(width * height))
        else:
            READERS[tag](r)
        r.end()
    return out


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[-1].strip(), file=sys.stderr)
        return 2
    try:
        with open(argv[1], "rb") as f:
            m = read(f.read(MOST_FILE + 1))
    except (MapFileError, OSError) as e:
        print(f"{argv[1]}: {e}", file=sys.stderr)
        return 1
    print(f"{argv[1]}: ok, {m.name} by {m.maker or 'nobody'}, on map {m.base}: {' '.join(m.parts)}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
