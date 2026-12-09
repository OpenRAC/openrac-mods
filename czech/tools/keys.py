#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""
Another disc's keys for the translation's PAL v2.00 keys (README.md, "Discs and games").

  keys.py PAL_ISO ISO --disc NAME --extractor DIR -o KEYS   KEYS: po/rac1-<NAME>.keys

The translation is keyed by PAL v2.00's message ids and subtitle lines. Another disc numbers many
messages differently (from about 0x512A, PAL v2.00's ids are shifted) and words a few lines
differently. KEYS lists each of that disc's keys whose text has another PAL v2.00 key, with that
key, and "-" for a key that PAL v2.00 has for another text and this disc has no match for. A
message is matched by its English text; a subtitle line worded otherwise, by its place among its
scene's lines (a line split or joined on one disc has no match, and stays English there). Keys
only: no game text (CONTENT.md). The build reads KEYS (tools/po.py build).

Standard library and the extractor only.
"""
import argparse
import difflib
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

import game_disc


def message_keys(pal: Dict[int, Tuple[int, bytes]], other: Dict[int, Tuple[int, bytes]]) -> Dict[str, str]:
    by_text: Dict[bytes, List[int]] = {}
    for message, (_level, text) in pal.items():
        by_text.setdefault(text, []).append(message)
    out = {}
    for message, (_level, text) in other.items():
        same = by_text.get(text, [])
        if message in same:
            continue
        if same:
            # The nearest of PAL v2.00's ids with this text.
            out[game_disc.id_key(message)] = game_disc.id_key(min(same, key=lambda m: abs(m - message)))
        elif message in pal:
            out[game_disc.id_key(message)] = "-"
    return out


def line_keys(pal: Dict[Tuple[int, int], List[bytes]],
              other: Dict[Tuple[int, int], List[bytes]]) -> Dict[str, str]:
    known = {game_disc.line_key(t) for lines in pal.values() for t in lines}
    out = {}
    for scene, lines in other.items():
        theirs = pal.get(scene, [])
        # The scene's lines lined up with PAL v2.00's: a line worded otherwise takes the line in its
        # place (a line added or dropped leaves the rest in place).
        match = difflib.SequenceMatcher(a=theirs, b=lines, autojunk=False)
        for op, a0, a1, b0, b1 in match.get_opcodes():
            if op != "replace":
                continue
            for i in range(min(a1 - a0, b1 - b0)):
                key = game_disc.line_key(lines[b0 + i])
                if key not in known:
                    out[key] = game_disc.line_key(theirs[a0 + i])
    return out


def write_keys(path: Path, disc: str, keys: Dict[str, str]) -> None:
    def order(k: str):
        kind, value = k.split(":")
        return kind, int(value, 16)
    out = [f"# rac1 {disc}: this disc's keys whose texts have other keys on PAL v2.00 (tools/keys.py),",
           "# \"-\" for none. Keys only."]
    out += [f"{k}\t{keys[k]}" for k in sorted(keys, key=order)]
    path.write_text("\n".join(out) + "\n", encoding="utf-8")


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("pal", type=Path)
    parser.add_argument("iso", type=Path)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--extractor", type=Path, required=True)
    parser.add_argument("-o", "--output", type=Path, required=True)
    args = parser.parse_args(argv)

    pal = game_disc.read(args.pal, args.extractor)
    other = game_disc.read(args.iso, args.extractor)
    keys = message_keys(pal.help, other.help)
    keys.update(line_keys(pal.lines, other.lines))
    write_keys(args.output, args.disc, keys)
    lines = sum(1 for k in keys if k.startswith("line:"))
    print(f"{args.output}: {len(keys) - lines} message ids, {lines} subtitle lines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
