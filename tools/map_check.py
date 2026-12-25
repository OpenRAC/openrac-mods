#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Checks a shared map (.openrac-map) before the index lists it.

A map is a level made in OpenRAC Editor: a zip with map.json and the maker's own bytes,
data/<n>.bin. It runs no code: the launcher rebuilds the level from the player's disc
(OpenRAC docs/port/SHARED_MAPS.md, launcher/core/src/maps.rs). This checks the file is that
and nothing else: only those members, no path out of the pack, sizes in bounds, every part
inside its data, every source named, a usable map id and the disc the release says.

An online map of Up Your Arsenal is one file for every disc, in a form of its own
(tools/online_map_file.py): its DISC is "online".

    python3 tools/map_check.py FILE.openrac-map DISC
"""
from __future__ import annotations

import io
import json
import re
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import online_map_file  # noqa: E402

FORMAT = "openrac-map"
VERSION = 2  # the map format the launcher reads (maps.rs VERSION)
ONLINE = "online"  # stands for the disc in the name of a file that fits every disc
# The discs maps.rs can rebuild a map from, and those a game server's map can be played with.
GAMES = {"rac1": ["pal", "ntsc", "pal1", "jp"], "rac3": ["pal", "ntsc"]}
SUFFIX = ".openrac-map"
MAX_DOWNLOAD = 256 * 1024 * 1024  # the largest map file listed
MAX_BYTES = 2 << 30  # what the map's members unpack to, and what it makes (maps.rs MOST_BYTES)
MAX_FILES = 20_000  # maps.rs MOST_FILES
MAX_SOURCES = 20_000
MAX_JSON = 64 * 1024 * 1024
SECTOR = 2048
HEX64 = re.compile(r"^[0-9a-f]{64}$")
MAP_ID = re.compile(r"^[a-z0-9.-]{1,64}$")  # maps.rs: the editor's planet id, name.hex
DATA = re.compile(r"^data/(0|[1-9][0-9]{0,5})\.bin$")
MATRIX = re.compile(r"^[0-9a-f]{256}$")
PARTS = {"data", "copy", "wad", "point", "normal", "slot", "index"}


class MapError(Exception):
    """The file is not a map the index can list."""


def asset_name(mid: str, version: str, disc: str) -> str:
    """The release file of one disc's map."""
    return f"{mid}-{version}-{disc}{SUFFIX}"


def file_keys(games: dict) -> list[str]:
    """The files a map for `games` has: one per disc, or one for all where game servers hand it out."""
    return [ONLINE] if "rac3" in games else [d for discs in games.values() for d in discs]


def safe_path(rel) -> bool:
    """A path inside the pack, as maps.rs safe_join takes it."""
    return (isinstance(rel, str) and 0 < len(rel) <= 255 and not rel.startswith("/") and "\\" not in rel
            and ":" not in rel and all(p not in ("", ".", "..") for p in rel.split("/")))


def is_count(x) -> bool:
    return isinstance(x, int) and not isinstance(x, bool) and 0 <= x <= MAX_BYTES


def check_parts(parts, own: int, sources: int, where: str, depth: int = 0) -> int:
    """The bytes `parts` make where that is known without the sources (the data parts); checks each
    part's shape, its data inside data/<n>.bin and its source in the list."""
    if not isinstance(parts, list) or depth > 2:
        raise MapError(f"{where}: damaged parts")
    made = 0
    for part in parts:
        if not isinstance(part, list) or not part or part[0] not in PARTS:
            raise MapError(f"{where}: a part of a kind the launcher does not know")
        kind, args = part[0], part[1:]
        if kind == "wad":
            if len(args) != 2:
                raise MapError(f"{where}: damaged wad part")
            check_parts(args[0], own, sources, where, depth + 1)
            check_parts(args[1], own, sources, where, depth + 1)
            continue
        if kind in ("point", "normal"):
            if len(args) != 4 or not isinstance(args[3], str) or not MATRIX.match(args[3]):
                raise MapError(f"{where}: damaged {kind} part")
            args = args[:3]
        sizes = {"data": 2, "copy": 3, "point": 3, "normal": 3, "slot": 3, "index": 5}
        if len(args) != sizes[kind] or not all(is_count(a) for a in args):
            raise MapError(f"{where}: damaged {kind} part")
        if kind == "data":
            at, length = args
            if at + length > own:
                raise MapError(f"{where}: a part reads past the end of its data")
            made += length
            continue
        if args[0] >= sources:
            raise MapError(f"{where}: a part names a source the map does not list")
        if kind == "index" and (args[3] not in (1, 2, 4) or args[4] not in (0, 1) or (args[4] and args[2] % 3)):
            raise MapError(f"{where}: damaged index part")
    return made


def check_sources(sources) -> None:
    if not isinstance(sources, list) or len(sources) > MAX_SOURCES:
        raise MapError("map.json: sources must be a list")
    for i, s in enumerate(sources):
        where = f"map.json: source {i}"
        if not isinstance(s, dict) or not HEX64.match(str(s.get("sha256"))):
            raise MapError(f"{where} has no sha256")
        kinds = [k for k in ("port", "disc", "wad") if k in s]
        if len(kinds) != 1:
            raise MapError(f"{where} must be one of port, disc or wad")
        if kinds == ["port"] and not safe_path(s["port"]):
            raise MapError(f"{where} names a file outside the levels")
        if kinds == ["disc"]:
            r = s["disc"]
            if not (isinstance(r, list) and len(r) == 2 and all(is_count(x) for x in r) and r[1] * SECTOR <= MAX_BYTES):
                raise MapError(f"{where} names disc sectors oddly")
        if kinds == ["wad"] and not (is_count(s["wad"]) and s["wad"] < i and is_count(s.get("at", 0))):
            raise MapError(f"{where} must name an earlier source")


def check(data: bytes, disc: str) -> dict:
    """map.json of a map file, once it is safe to list for `disc`; an online map has only its name.
    Raises MapError."""
    if disc == ONLINE:
        try:
            return {"name": online_map_file.read(data).name}
        except online_map_file.MapFileError as e:
            raise MapError(str(e)) from None
    if len(data) > MAX_DOWNLOAD:
        raise MapError(f"the map is over {MAX_DOWNLOAD >> 20} MiB")
    try:
        z = zipfile.ZipFile(io.BytesIO(data))
        infos = z.infolist()
    except (zipfile.BadZipFile, ValueError, OSError) as e:
        raise MapError(f"not a zip ({e})") from None
    names, total, own = set(), 0, {}
    for info in infos:
        name = info.filename
        if name in names:
            raise MapError(f"{name} is in the map twice")
        names.add(name)
        if info.flag_bits & 0x1:
            raise MapError(f"{name} is encrypted")
        if info.is_dir():
            if name != "data/":
                raise MapError(f"the map has a folder {name}; it holds only map.json and data/<n>.bin")
            continue
        m = DATA.match(name)
        if name != "map.json" and not m:
            raise MapError(f"the map has {name}; it holds only map.json and data/<n>.bin")
        total += info.file_size
        if m:
            own[int(m.group(1))] = info.file_size
    if total > MAX_BYTES:
        raise MapError("the map unpacks to over 2 GiB")
    if "map.json" not in names:
        raise MapError("no map.json: not an OpenRAC map")
    if z.getinfo("map.json").file_size > MAX_JSON:
        raise MapError("map.json is too large")
    try:
        doc = json.loads(z.read("map.json"))
    except (ValueError, zipfile.BadZipFile, RuntimeError, OSError) as e:
        raise MapError(f"map.json cannot be read ({e})") from None
    if not isinstance(doc, dict) or doc.get("format") != FORMAT:
        raise MapError("map.json is not an OpenRAC map")
    if doc.get("version") != VERSION:
        raise MapError(f"map.json is map version {doc.get('version')!r}; the launcher reads {VERSION}: "
                       "export it again with the current OpenRAC Editor")
    if not isinstance(doc.get("id"), str) or not MAP_ID.match(doc["id"]) or not doc["id"].strip(".-"):
        raise MapError("map.json has no usable id: export it again with OpenRAC Editor")
    if doc.get("game") != "rac1":
        raise MapError(f"map.json is for {doc.get('game')!r}, not rac1")
    if doc.get("disc") != disc:
        raise MapError(f"map.json is for the {doc.get('disc')!r} disc, but the file is named for {disc!r}")
    for key in ("name", "author"):
        if not isinstance(doc.get(key, ""), str):
            raise MapError(f"map.json: {key} must be text")
    sources = doc.get("sources", [])
    check_sources(sources)
    files = doc.get("files")
    if not isinstance(files, list) or not files or len(files) > MAX_FILES:
        raise MapError(f"map.json must list 1 to {MAX_FILES} files")
    paths, made = set(), 0
    for i, f in enumerate(files):
        where = f"map.json: file {i}"
        if not isinstance(f, dict) or not safe_path(f.get("path")):
            raise MapError(f"{where} names a place outside the pack")
        if f["path"] in paths:
            raise MapError(f"{where}: {f['path']} is listed twice")
        paths.add(f["path"])
        if not HEX64.match(str(f.get("sha256"))):
            raise MapError(f"{where} has no sha256")
        made += check_parts(f.get("parts"), own.get(i, 0), len(sources), where)
    if "openrac-mod.json" not in paths:
        raise MapError("map.json makes no openrac-mod.json: export it again with OpenRAC Editor")
    extra = sorted(n for n in own if n >= len(files))
    if extra:
        raise MapError(f"data/{extra[0]}.bin belongs to no file")
    if made > MAX_BYTES:
        raise MapError("the map makes over 2 GiB")
    return doc


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print(__doc__.strip().splitlines()[-1].strip(), file=sys.stderr)
        return 2
    try:
        with open(argv[1], "rb") as f:
            doc = check(f.read(MAX_DOWNLOAD + 1), argv[2])
    except (MapError, OSError) as e:
        print(f"{argv[1]}: {e}", file=sys.stderr)
        return 1
    print(f"{argv[1]}: ok, map {doc.get('id', 'online')} ({doc.get('name') or 'no name'})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
