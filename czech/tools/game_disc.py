# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""
The game's English texts read from a Ratchet & Clank disc image, for tools/texts.py and
tools/keys.py: the help messages (each id's text) and every scene's subtitle lines. OpenRAC's
extractor (its disc.py and formats.py) reads the disc; give its folder.

The help messages: the disc's help file (the table of contents' entry at +0x1528, as the game loads
it) and each level's own copy (its gameplay data, WAD-compressed) start with 8 words, the offsets of
the 8 language groups; group 0 is English on PAL v2.00, PAL v1.00 and NTSC. A group is a count, a
word, then per message 16 bytes: its text's offset from the group, its id, two words.

The subtitles: each level names 30 scenes, each its 6 sound sectors and then up to 68 chunks'
sectors, from the level header's word 15 after +0x148. A chunk is a WAD-compressed record whose word
at +4, from 0x400, is the offset of its subtitles (update_world_object_animation sets render_sequence
+0x4C there): 16-byte lines, a start and an end time, then each language's text as a 16-bit offset
from the list (0: none); a negative start ends it. A chunk repeats the lines of its time.

Standard library and the extractor only.
"""
import importlib
import sys
from dataclasses import dataclass
from pathlib import Path
from struct import unpack_from
from typing import Dict, List, Tuple

SECTOR = 2048

# The help file's place in the table of contents, and where a level's data has the groups.
HELP_FILE = 0x1528
LEVEL_GROUPS = 0x10
ENGLISH = 0
HELP_ENTRY = 16
HELP_ENTRIES = 8

# A level's scenes: 30, each its 6 sound sectors and then up to 68 chunks'.
SCENES = 30
SCENE_SECTORS = 74
SCENE_SOUNDS = 6
SCENE_TABLE = 0x148 + 15 * 4
# A chunk's word at +4: the subtitles' offset when it is at least this (below: no list).
SUBTITLES_FROM = 0x400
LINE = 16

# The game's bytes as the mod's dump writes them (src/common/text.cpp, from_game).
BUTTONS = ["CROSS", "CIRCLE", "TRIANGLE", "SQUARE", "L1", "R1", "L2", "R2", "L3", "R3"]
FIRST_BUTTON = 0x10
DISC_LETTERS = (
    "Á À Â Ä á à â ä É È Ê Ë é è ê ë Í Ì Î Ï í ì î ï Ó Ò Ô Ö ó ò ô ö "
    "Ú Ù Û Ü ú ù û ü Ñ ñ Ç ç ß _ ¡ ¿"
).split()
FIRST_LETTER = 0x80


def from_game(game: bytes) -> str:
    out = []
    for byte in game:
        letter = byte - FIRST_LETTER
        if FIRST_BUTTON <= byte < FIRST_BUTTON + len(BUTTONS):
            out.append(f"[{BUTTONS[byte - FIRST_BUTTON]}]")
        elif 0 <= letter < len(DISC_LETTERS) and DISC_LETTERS[letter] != "_":
            out.append(DISC_LETTERS[letter])
        elif byte < 0x20 or byte >= 0x7F:
            out.append(f"{{{byte:02X}}}")
        else:
            out.append(chr(byte))
    return "".join(out)


def id_key(message: int) -> str:
    return f"id:{message & 0xFFFFFFFF:04X}"


def line_key(game: bytes) -> str:
    """A subtitle's key, as the port keys the line showing: the FNV-1a of its first language."""
    h = 2166136261
    for byte in game:
        h = ((h ^ byte) * 16777619) & 0xFFFFFFFF
    return f"line:{h:08X}"


@dataclass
class Texts:
    help: Dict[int, Tuple[int, bytes]]               # id: (level, -1 the help file; its text)
    lines: Dict[Tuple[int, int], List[bytes]]        # (level, scene): its lines in time order


def _zstring(buf: bytes, at: int) -> bytes:
    return buf[at:buf.index(b"\0", at)]


def _help_group(buf: bytes, groups: int) -> List[Tuple[int, bytes]]:
    (base,) = unpack_from("<I", buf, groups + ENGLISH * 4)
    (count,) = unpack_from("<I", buf, base)
    out = []
    for i in range(count):
        offset, message = unpack_from("<Ii", buf, base + HELP_ENTRIES + i * HELP_ENTRY)
        if not offset or base + offset >= len(buf):
            continue
        text = _zstring(buf, base + offset)
        # A table's filler: no letter or digit at all.
        if any(chr(b).isalnum() for b in text if b < 0x80):
            out.append((message, text))
    return out


def _subtitles(chunk: bytes) -> List[Tuple[int, bytes]]:
    if len(chunk) < 8:
        return []
    (start_of_list,) = unpack_from("<i", chunk, 4)
    if start_of_list < SUBTITLES_FROM or start_of_list >= len(chunk):
        return []
    out, at = [], start_of_list
    while True:
        start, _end, first = unpack_from("<hhH", chunk, at)
        if start < 0:
            return out
        if first:
            out.append((start, _zstring(chunk, start_of_list + first)))
        at += LINE


def read(iso: Path, extractor: Path) -> Texts:
    if not (extractor / "disc.py").is_file():
        raise SystemExit(f"error: {extractor} is not OpenRAC's extractor folder (no disc.py)")
    sys.path.insert(0, str(extractor))
    disc = importlib.import_module("disc")
    formats = importlib.import_module("formats")
    d = disc.Disc(iso)
    v = d.version
    toc = d.read(v.toc_lba * SECTOR, v.toc_size)

    texts = Texts({}, {})
    start, sectors = unpack_from("<II", toc, HELP_FILE)
    for message, text in _help_group(d.read(start * SECTOR, sectors * SECTOR), 0):
        texts.help.setdefault(message, (-1, text))

    for level in range(disc.LEVEL_COUNT):
        r = d.level_header(toc, level)["ranges"][v.gameplay]
        data = d.read(r["lba"] * SECTOR, r["sectors"] * SECTOR)
        if data[:3] == b"WAD":
            data = formats.wad(data)
        for message, text in _help_group(data, LEVEL_GROUPS):
            texts.help.setdefault(message, (level, text))

        (lba, _) = unpack_from("<II", toc, v.level_table + level * 8)
        header = d.read(lba * SECTOR, disc.LEVEL_HEADER_SIZE)
        for scene in range(SCENES):
            seen = {}
            for item in range(SCENE_SOUNDS, SCENE_SECTORS):
                (sector,) = unpack_from("<I", header, SCENE_TABLE + (scene * SCENE_SECTORS + item) * 4)
                # No chunk, or a scene's end (an empty sector).
                if not sector or d.read(sector * SECTOR, 3) != b"WAD":
                    continue
                (size,) = unpack_from("<I", d.read(sector * SECTOR + 3, 4), 0)
                for time, text in _subtitles(formats.wad(d.read(sector * SECTOR, size))):
                    seen.setdefault((time, text), None)
            lines = [text for _time, text in sorted(seen) if text]
            if lines:
                texts.lines[(level, scene)] = lines
    return texts
