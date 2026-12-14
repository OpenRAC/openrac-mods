#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""
The Czech mod's translation files (README.md, "Translating").

  po.py work  POT [--po PO] -o WORK      the dump's template (the game's text, from your own disc)
                                         with the repository's Czech in: a PO file to translate in
                                         Poedit or any PO editor
  po.py save  WORK [--po PO]             the translated WORK back into the repository's PO: keys
                                         and Czech only, never the game's text
  po.py check PO [--pot POT]             the tags each Czech text keeps (with the template: as the
                                         game's text has them), texts too long, and how much is done
  po.py build GAME PO -o CPP [--keys K...] the translated texts as the library's table, with the
                                         other discs' keys (CMake runs it)

PO defaults to po/rac1.po beside this folder. A text is keyed in msgctxt, as the developer's dump
writes it: "id:523E" (a message id of PAL v2.00) or "line:89ABCDEF" (a line with no id, by the
FNV-1a of its text). In the repository's PO msgid repeats the key, so the file holds no game text
(CONTENT.md); WORK has the game's text in msgid, for the translator, and stays on their computer.
An empty or fuzzy msgstr is not translated: the game's own text shows.

Standard library only.
"""
import argparse
import re
import sys
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_PO = ROOT / "po" / "rac1.po"

# The tags of the game's control bytes (src/common/text.h).
TAG = re.compile(r"\[(?:CROSS|CIRCLE|TRIANGLE|SQUARE|L1|L2|R1|R2|L3|R3)\]|\{[0-9A-F]{2}\}")
# Each key kind's name in texts.h.
KINDS = {"id": "k_text_id", "line": "k_text_line", "caption": "k_text_caption"}
KEY = re.compile(r"(id|line|caption):([0-9A-F]+)")
# The most bytes of a text, as the game takes it (openrac_api.text_table): UTF-8 is never shorter.
TEXT_MAX = 1023
# A Czech text this many times longer than the game's may not fit where the game shows it.
LONGER = 1.5

HEADER = (
    "# Czech translation of Ratchet & Clank for OpenRAC's czech mod (README.md).\n"
    "# Keys and Czech only: the game's text is never in this file (tools/po.py work adds it).\n"
    'msgid ""\n'
    'msgstr ""\n'
    '"Content-Type: text/plain; charset=UTF-8\\n"\n'
    '"Language: cs\\n"\n'
)


@dataclass
class Entry:
    key: str
    source: str = ""          # msgid: the game's text, or the key again
    text: str = ""            # msgstr: the Czech
    fuzzy: bool = False
    comments: List[str] = field(default_factory=list)  # the translator's "# " lines

    @property
    def translated(self) -> bool:
        return bool(self.text) and not self.fuzzy


def unquote(s: str) -> str:
    """A PO string's content, its escapes undone."""
    body = s.strip()
    if len(body) < 2 or body[0] != '"' or body[-1] != '"':
        raise ValueError(f"not a PO string: {s!r}")
    out, i, body = [], 0, body[1:-1]
    escapes = {"n": "\n", "t": "\t", '"': '"', "\\": "\\"}
    while i < len(body):
        c = body[i]
        if c == "\\" and i + 1 < len(body):
            out.append(escapes.get(body[i + 1], body[i + 1]))
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def quote(text: str) -> str:
    """`text` as a PO string; a text with newlines on lines of its own after each."""
    escaped = text.replace("\\", "\\\\").replace('"', '\\"').replace("\t", "\\t")
    if "\n" not in text:
        return '"' + escaped.replace("\n", "\\n") + '"'
    parts = escaped.split("\n")
    lines = [p + "\\n" for p in parts[:-1]] + ([parts[-1]] if parts[-1] else [])
    return '""\n' + "\n".join(f'"{l}"' for l in lines)


def read_po(path: Path) -> Dict[str, Entry]:
    """The entries of a PO file by key (its msgctxt); the header is left out."""
    entries: Dict[str, Entry] = {}
    fields: Dict[str, str] = {}
    flags: List[str] = []
    comments: List[str] = []
    last: Optional[str] = None

    def finish():
        nonlocal fields, flags, comments, last
        if "msgctxt" in fields:
            key = fields["msgctxt"]
            if key in entries:
                raise ValueError(f"{path}: {key} twice")
            entries[key] = Entry(key, fields.get("msgid", ""), fields.get("msgstr", ""),
                                 "fuzzy" in flags, comments)
        fields, flags, comments, last = {}, [], [], None

    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        try:
            if not line:
                finish()
            elif line.startswith("#,"):
                flags += [f.strip() for f in line[2:].split(",")]
            elif line.startswith("# ") or line == "#":
                comments.append(raw)
            elif line.startswith("#"):
                pass
            elif line.startswith('"'):
                if last is None:
                    raise ValueError("a string with no field")
                fields[last] += unquote(line)
            else:
                name, _, value = line.partition(" ")
                if name in fields:
                    finish()
                fields[name] = unquote(value)
                last = name
        except ValueError as e:
            raise ValueError(f"{path}:{number}: {e}") from None
    finish()
    return entries


def key_order(key: str):
    m = KEY.fullmatch(key)
    return (m.group(1), int(m.group(2), 16)) if m else ("~", key)


def write_po(path: Path, entries: Dict[str, Entry], with_source: bool, header: str) -> None:
    out = [header]
    for key in sorted(entries, key=key_order):
        e = entries[key]
        out.append("")
        out += e.comments
        if e.fuzzy:
            out.append("#, fuzzy")
        out.append(f"msgctxt {quote(key)}")
        out.append(f"msgid {quote(e.source if with_source else key)}")
        out.append(f"msgstr {quote(e.text)}")
    path.write_text("\n".join(out) + "\n", encoding="utf-8")


def tags(text: str) -> Counter:
    return Counter(TAG.findall(text))


def problems(entries: Dict[str, Entry], template: Optional[Dict[str, Entry]]) -> List[str]:
    """What is wrong with the translated entries: a bad key, a text too long, and with the
    template, a key it does not have or tags other than the game's text has."""
    found = []
    for key, e in sorted(entries.items(), key=lambda kv: key_order(kv[0])):
        if not KEY.fullmatch(key):
            found.append(f"{key}: not a key (id:HEX or line:HEX)")
            continue
        if not e.translated:
            continue
        if len(e.text.encode("utf-8")) > TEXT_MAX:
            found.append(f"{key}: longer than {TEXT_MAX} bytes")
        if template is None:
            continue
        if key not in template:
            found.append(f"{key}: not in the template (another disc's, or gone)")
            continue
        game = template[key].source
        if tags(e.text) != tags(game):
            missing = tags(game) - tags(e.text)
            extra = tags(e.text) - tags(game)
            found.append(f"{key}: tags differ from the game's text"
                         + (f"; missing {' '.join(missing.elements())}" if missing else "")
                         + (f"; extra {' '.join(extra.elements())}" if extra else ""))
    return found


def warnings(entries: Dict[str, Entry], template: Dict[str, Entry]) -> List[str]:
    """Texts much longer than the game's: they may not fit where the game shows them."""
    found = []
    for key, e in sorted(entries.items(), key=lambda kv: key_order(kv[0])):
        if e.translated and key in template and template[key].source:
            if len(e.text) > LONGER * len(template[key].source) + 8:
                found.append(f"{key}: {len(e.text)} characters for the game's "
                             f"{len(template[key].source)}: check it fits")
    return found


def cpp_string(text: str) -> str:
    """`text` as a C++ literal of its UTF-8 bytes: printable ASCII as it is, the rest octal (an
    octal escape takes at most three digits, so the next character is never read into it)."""
    out = []
    for b in text.encode("utf-8"):
        c = chr(b)
        if c in '"\\':
            out.append("\\" + c)
        elif 0x20 <= b < 0x7F:
            out.append(c)
        else:
            out.append(f"\\{b:03o}")
    return '"' + "".join(out) + '"'


def read_keys(path: Path) -> Dict[str, str]:
    """A disc's keys file (tools/keys.py): its key, and PAL v2.00's or "-"."""
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            theirs, ours = line.split("\t")
            if not KEY.fullmatch(theirs) or not (ours == "-" or KEY.fullmatch(ours)):
                raise ValueError(f"{path}: not a key line: {line!r}")
            out[theirs] = ours
    return out


def build(game: str, entries: Dict[str, Entry], keys: Dict[str, Dict[str, str]]) -> str:
    rows = []
    for key in sorted(entries, key=key_order):
        e = entries[key]
        m = KEY.fullmatch(key)
        if not e.translated or not m:
            continue
        kind = KINDS[m.group(1)]
        rows.append(f"    {{{kind}, 0x{int(m.group(2), 16):X}u, {cpp_string(e.text)}}},")
    body = "\n".join(rows) if rows else ""
    discs = []
    for disc in sorted(keys):
        krows = []
        for theirs in sorted(keys[disc], key=key_order):
            ours = keys[disc][theirs]
            t, o = KEY.fullmatch(theirs), KEY.fullmatch(ours)
            kind = KINDS[t.group(1)]
            krows.append(f"    {{{kind}, 0x{int(t.group(2), 16):X}u, "
                         f"0x{int(o.group(2), 16) if o else 0:X}u, {'false' if o else 'true'}}},")
        discs.append((disc, krows))
    disc_arrays = "".join(
        f"constexpr std::array<DiscKey, {len(krows)}> k_{game}_{disc}_keys = {{{{\n"
        + "\n".join(krows) + "\n}};\n\n" for disc, krows in discs)
    disc_cases = "".join(
        f'    if (disc == "{disc}") {{\n        return k_{game}_{disc}_keys;\n    }}\n' for disc, _ in discs)
    return (
        "// Written by czech/tools/po.py from the translation; do not edit.\n"
        '#include "texts.h"\n\n'
        "#include <array>\n#include <string_view>\n\n"
        "namespace czech {\n\n"
        "namespace {\n\n"
        f"constexpr std::array<Text, {len(rows)}> k_{game}_texts = {{{{\n{body}\n}}}};\n\n"
        + disc_arrays
        + "}  // namespace\n\n"
        f"std::span<const Text> {game}_texts() {{\n"
        f"    return k_{game}_texts;\n"
        "}\n\n"
        f"std::span<const DiscKey> {game}_disc_keys(std::string_view disc) {{\n"
        + disc_cases
        + "    return {};\n"
        "}\n\n"
        "}  // namespace czech\n"
    )


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("work")
    p.add_argument("pot", type=Path)
    p.add_argument("--po", type=Path, default=DEFAULT_PO)
    p.add_argument("-o", "--output", type=Path, required=True)
    p = sub.add_parser("save")
    p.add_argument("work", type=Path)
    p.add_argument("--po", type=Path, default=DEFAULT_PO)
    p = sub.add_parser("check")
    p.add_argument("po", type=Path, nargs="?", default=DEFAULT_PO)
    p.add_argument("--pot", type=Path)
    p = sub.add_parser("build")
    p.add_argument("game")
    p.add_argument("po", type=Path)
    p.add_argument("-o", "--output", type=Path, required=True)
    p.add_argument("--keys", type=Path, nargs="*", default=[],
                   help="other discs' keys: <game>-<disc>.keys (tools/keys.py)")
    args = parser.parse_args(argv)

    try:
        if args.command == "work":
            # The template's keys, each with the repository's Czech where it has one.
            template = read_po(args.pot)
            done = read_po(args.po) if args.po.exists() else {}
            work = {}
            for key, t in template.items():
                d = done.get(key)
                work[key] = Entry(key, t.source, d.text if d else "", d.fuzzy if d else False,
                                  d.comments if d else [])
            write_po(args.output, work, True, HEADER.replace("never in this file", "in msgid here")
                     .replace(" (tools/po.py work adds it)", ": keep this file to yourself"))
            print(f"{args.output}: {sum(e.translated for e in work.values())} of {len(work)} translated")

        elif args.command == "save":
            # The repository keeps what it had, with the translator's work over it.
            work = read_po(args.work)
            done = read_po(args.po) if args.po.exists() else {}
            for key, w in work.items():
                if w.text or key in done:
                    done[key] = Entry(key, key, w.text, w.fuzzy, w.comments)
            bad = problems(done, None)
            if bad:
                print("\n".join(bad), file=sys.stderr)
                return 1
            write_po(args.po, done, False, HEADER)
            print(f"{args.po}: {sum(e.translated for e in done.values())} translated")

        elif args.command == "check":
            entries = read_po(args.po)
            template = read_po(args.pot) if args.pot else None
            for e in entries.values():
                if e.source not in ("", e.key):
                    print(f"{e.key}: msgid holds text: the repository's PO keeps keys only "
                          "(po.py save)", file=sys.stderr)
                    return 1
            bad = problems(entries, template)
            for line in warnings(entries, template) if template else []:
                print("warning: " + line)
            done = sum(e.translated for e in entries.values())
            total = len(template) if template else len(entries)
            print(f"{done} of {total} translated ({100 * done / max(total, 1):.1f}%)")
            if bad:
                print("\n".join(bad), file=sys.stderr)
                return 1

        else:
            entries = read_po(args.po)
            bad = problems(entries, None)
            if bad:
                print("\n".join(bad), file=sys.stderr)
                return 1
            keys = {path.stem.split("-", 1)[1]: read_keys(path) for path in args.keys}
            args.output.write_text(build(args.game, entries, keys), encoding="utf-8")

    except (OSError, ValueError) as e:
        print(f"po.py: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
