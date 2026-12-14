#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""
The game's texts from your own disc, into a template to translate (README.md, "Translating").

  texts.py ISO --extractor DIR -o POT    adds every help message and every scene's subtitle of the
                                         disc to POT (made if missing; the texts in it are kept)

DIR is OpenRAC's extractor folder. A help message is keyed by its id, a subtitle by the FNV-1a of
its English (tools/game_disc.py). The keys are PAL v2.00's: run it on that disc's image (another
disc's texts are reached through po/rac1-<disc>.keys, tools/keys.py).

Standard library and the extractor only.
"""
import argparse
import sys
from pathlib import Path
from typing import Dict, List, Optional

import game_disc
import po


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("iso", type=Path)
    parser.add_argument("--extractor", type=Path, required=True)
    parser.add_argument("-o", "--output", type=Path, required=True)
    args = parser.parse_args(argv)

    texts = game_disc.read(args.iso, args.extractor)
    template: Dict[str, po.Entry] = po.read_po(args.output) if args.output.exists() else {}
    added = 0

    for message, (level, text) in texts.help.items():
        key = game_disc.id_key(message)
        if key not in template:
            where = "every level" if level < 0 else f"level {level}"
            template[key] = po.Entry(key, game_disc.from_game(text), comments=[f"# {where}"])
            added += 1

    for (level, scene), lines in texts.lines.items():
        for text in lines:
            key = game_disc.line_key(text)
            if key not in template:
                template[key] = po.Entry(key, game_disc.from_game(text),
                                         comments=[f"# level {level}, scene {scene}"])
                added += 1

    po.write_po(args.output, template, True, po.HEADER)
    print(f"{args.output}: {added} texts added, {len(template)} in all")
    return 0


if __name__ == "__main__":
    sys.exit(main())
