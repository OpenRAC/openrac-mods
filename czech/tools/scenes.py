#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""
Every scene's subtitles from a Ratchet & Clank disc, into the dump's template (README.md,
"Translating"): the lines the dump writes only as their scenes play.

  scenes.py ISO --extractor DIR -o POT   adds each subtitle line of the disc's scenes to POT (made
                                         if missing; the texts already in it are kept)

DIR is OpenRAC's extractor folder (its disc.py and formats.py read the disc). Each level names 30
scenes; each scene streams in chunks, each a WAD-compressed record whose word at +4, from 0x400,
is the offset of its subtitles (update_world_object_animation sets render_sequence +0x4C there):
16-byte lines, a start and an end time, then each language's text as a 16-bit offset from the list
(0: none); a negative start ends it. A chunk repeats the lines of its time, so a line is kept once.
A line is keyed as the port keys the line showing: "line:" and the FNV-1a of the first language's
bytes, as the game has them (OPENRAC_GAME_TEXT_LINE).

Standard library and the extractor only.
"""
import argparse
import importlib
import sys
from pathlib import Path
from struct import unpack_from
from typing import Dict, Iterator, List, Optional, Tuple

import po

# A level header's scenes: 30, each its 6 sound sectors and then up to 68 chunks' sectors, from
# the header's word 15 after +0x148.
SCENES = 30
SCENE_SECTORS = 74
SCENE_SOUNDS = 6
SCENE_TABLE = 0x148 + 15 * 4
SECTOR = 2048
# A chunk's word at +4: the subtitles' offset when it is at least this (below: no list).
SUBTITLES_FROM = 0x400
LINE = 16

# The game's bytes as the dump writes them (src/common/text.cpp, from_game).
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


def line_key(game: bytes) -> str:
    h = 2166136261
    for byte in game:
        h = ((h ^ byte) * 16777619) & 0xFFFFFFFF
    return f"line:{h:08X}"


def subtitles(chunk: bytes) -> List[bytes]:
    """The first language's text of each line of a chunk's subtitles (none: empty)."""
    if len(chunk) < 8:
        return []
    (start_of_list,) = unpack_from("<i", chunk, 4)
    if start_of_list < SUBTITLES_FROM or start_of_list >= len(chunk):
        return []
    texts, at = [], start_of_list
    while True:
        start, _end, first = unpack_from("<hhH", chunk, at)
        if start < 0:
            return texts
        if first:
            text = start_of_list + first
            texts.append(chunk[text:chunk.index(b"\0", text)])
        at += LINE


def scene_lines(iso: Path, extractor: Path) -> Iterator[Tuple[int, int, bytes]]:
    """(level, scene, first language's text) of every subtitle line on the disc, each once."""
    sys.path.insert(0, str(extractor))
    disc = importlib.import_module("disc")
    formats = importlib.import_module("formats")
    d = disc.Disc(iso)
    v = d.version
    toc = d.read(v.toc_lba * SECTOR, v.toc_size)
    seen = set()
    for level in range(disc.LEVEL_COUNT):
        (lba, _) = unpack_from("<II", toc, v.level_table + level * 8)
        header = d.read(lba * SECTOR, disc.LEVEL_HEADER_SIZE)
        for scene in range(SCENES):
            for item in range(SCENE_SOUNDS, SCENE_SECTORS):
                (sector,) = unpack_from("<I", header, SCENE_TABLE + (scene * SCENE_SECTORS + item) * 4)
                # No chunk, or a scene's end (an empty sector).
                if not sector or d.read(sector * SECTOR, 3) != b"WAD":
                    continue
                (size,) = unpack_from("<I", d.read(sector * SECTOR + 3, 4), 0)
                for text in subtitles(formats.wad(d.read(sector * SECTOR, size))):
                    if text and text not in seen:
                        seen.add(text)
                        yield level, scene, text


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("iso", type=Path)
    parser.add_argument("--extractor", type=Path, required=True)
    parser.add_argument("-o", "--output", type=Path, required=True)
    args = parser.parse_args(argv)

    if not (args.extractor / "disc.py").is_file():
        print(f"error: {args.extractor} is not OpenRAC's extractor folder (no disc.py)", file=sys.stderr)
        return 1
    template: Dict[str, po.Entry] = po.read_po(args.output) if args.output.exists() else {}
    added = 0
    for level, scene, text in scene_lines(args.iso, args.extractor):
        key = line_key(text)
        if key not in template:
            template[key] = po.Entry(key, from_game(text), comments=[f"# level {level}, scene {scene}"])
            added += 1
    po.write_po(args.output, template, True, po.HEADER)
    print(f"{args.output}: {added} subtitle lines added, {len(template)} texts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
