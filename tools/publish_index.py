#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Sign the built index and publish it on the `index` pre-release on GitHub (.crow/index.yaml).

    publish_index.py OUT

OUT is build_index.py's folder, with media.py's pictures. Checks index.json, community.json and
maps.json, signs each with minisign (the key in MINISIGN_KEY, its password in MINISIGN_PASSWORD)
and checks the signatures against index/minisign.pub. Then uploads, to the release `index`:
pictures and packs once each (named by hash), the details and the bot's files, and index.json
with its signature last. A file the release has already, byte for byte (GitHub's sha256 digest),
is not uploaded again. A file is swapped in under its name only once it is uploaded whole. The
live index.json is read back and checked. An index whose serial is not above the live one is not
published: a newer run did it already. Needs py-minisign (pixi's index environment) and the
GitHub App (github_release.py).
"""

from __future__ import annotations

import base64
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

import minisign

sys.path.insert(0, str(Path(__file__).resolve().parent))
import github_release as gh  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
TAG = "index"
LIVE = f"https://github.com/{gh.REPO}/releases/download/{TAG}/"
READ_BACK = (0, 5, 10, 20, 30, 60)  # seconds to wait before each read of the live index
COMMENTS = {"index.json": "OpenRAC mod index, serial {}",
            "community.json": "OpenRAC community mod index, serial {}",
            "maps.json": "OpenRAC map index, serial {}"}


def validate(out: Path) -> None:
    tool = [sys.executable, str(ROOT / "tools" / "build_index.py"), "--validate"]
    subprocess.run([*tool, str(out / "index.json")], check=True)
    with_ = ["--with", str(out / "index.json")]
    if (out / "community.json").is_file():
        subprocess.run([*tool, str(out / "community.json"), *with_], check=True)
        with_ += ["--with", str(out / "community.json")]
    subprocess.run([*tool, str(out / "maps.json"), "--maps", *with_], check=True)


def key_file(text: str) -> bytes:
    """The minisign secret key file from the secret's text. A secret pasted into a one-line field
    can come with its line break as "\\n" or a space, as the key line alone, or as the whole file
    in base64."""
    text = text.replace("\\n", "\n").replace("\r", "").strip()
    if "untrusted comment:" not in text and len(text) > 200:
        try:
            decoded = base64.b64decode("".join(text.split()), validate=True).decode().strip()
            if decoded.startswith("untrusted comment:"):
                text = decoded
        except ValueError:
            pass
    lines = [line.strip() for line in text.split("\n") if line.strip()]
    if len(lines) == 1:
        # The comment and the key on one line: the key is its last word.
        head, _, last = lines[0].rpartition(" ")
        lines = [head, last] if head.startswith("untrusted comment:") else ["untrusted comment: minisign secret key", last]
    if len(lines) != 2 or not lines[0].startswith("untrusted comment:"):
        raise SystemExit("mod_index_minisign_key is not a minisign secret key file (two lines: a comment and the key)")
    return ("\n".join(lines) + "\n").encode()


def sign(out: Path, names: list[str]) -> None:
    key = minisign.SecretKey.from_bytes(key_file(os.environ["MINISIGN_KEY"]))
    key.decrypt(os.environ.get("MINISIGN_PASSWORD", ""))
    public = minisign.PublicKey.from_file(ROOT / "index" / "minisign.pub")
    with key:
        for name in names:
            data = (out / name).read_bytes()
            serial = json.loads(data)["serial"]
            signature = key.sign(data, trusted_comment=COMMENTS[name].format(serial))
            (out / f"{name}.minisig").write_bytes(bytes(signature))
            try:
                public.verify(data, minisign.Signature.from_file(out / f"{name}.minisig"))
            except minisign.VerifyError:
                raise SystemExit("mod_index_minisign_key is not the key of index/minisign.pub "
                                 "(the launcher checks the index with that one)") from None
            print(f"signed {name}, serial {serial}")


def assets(release: dict, auth: str) -> list[dict]:
    """Every file of RELEASE (the release itself lists only some of them on a big release)."""
    found, page = [], 1
    while True:
        batch = gh.call("GET", f"repos/{gh.REPO}/releases/{release['id']}/assets?per_page=100&page={page}", auth)
        found += batch or []
        if len(batch or []) < 100:
            return found
        page += 1


def live(name: str) -> bytes | None:
    try:
        with urllib.request.urlopen(LIVE + name, timeout=60) as answer:
            return answer.read()
    except urllib.error.HTTPError as error:
        if error.code == 404:
            return None
        raise


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    out = Path(argv[1])
    validate(out)
    serial = json.loads((out / "index.json").read_text(encoding="utf-8"))["serial"]
    now = live("index.json")
    if now is not None and json.loads(now)["serial"] >= serial:
        print(f"the live index has serial {json.loads(now)['serial']}, not below {serial}: nothing to publish")
        return 0
    names = ["index.json", "maps.json"] + (["community.json"] if (out / "community.json").is_file() else [])
    sign(out, names)
    auth = gh.token()
    release = gh.find(TAG, auth)
    if release is None or release["draft"]:
        print(f"GitHub has no published release {TAG}: make it once by hand (a pre-release on the tag "
              f"{TAG}, which Forgejo must have too, or the push mirror deletes it)", file=sys.stderr)
        return 1
    release["assets"] = assets(release, auth)
    have = {asset["name"] for asset in release["assets"]}

    def put(path: Path) -> None:
        digest = "sha256:" + hashlib.sha256(path.read_bytes()).hexdigest()
        if any(a["name"] == path.name and a.get("digest") == digest for a in release["assets"]):
            return
        new = gh.put(release, path, auth)
        # What gh.put deleted and added, without reading the whole release again.
        release["assets"] = [a for a in release["assets"] if a["name"] not in (path.name, f"{path.name}.part")]
        release["assets"].append(new)

    # Pictures and a pack's own files are named by their hash: each is uploaded once.
    for folder in ("media", "packs"):
        for path in sorted((out / folder).glob("*")) if (out / folder).is_dir() else []:
            if path.is_file() and path.name not in have:
                put(path)
    # The details (index.json names them by hash) and the bot's files, then the lists, index.json last.
    for path in sorted((out / "details").glob("*.json")) if (out / "details").is_dir() else []:
        put(path)
    for name in ("held.json", "picks.json", "community.json", "community.json.minisig", "maps.json",
                 "maps.json.minisig", "stats.json", "media-cache.json", "index.json", "index.json.minisig"):
        if (out / name).is_file():
            put(out / name)
    # Read back what players get. GitHub's download links can serve the old file for a moment.
    with tempfile.TemporaryDirectory() as temporary:
        back = Path(temporary)
        for wait in READ_BACK:
            time.sleep(wait)
            for name in ("index.json", "index.json.minisig"):
                (back / name).write_bytes(live(name) or b"")
            if all((back / n).read_bytes() == (out / n).read_bytes() for n in ("index.json", "index.json.minisig")):
                break
        else:
            print("the live index.json is not the one uploaded (a cache, or another run): check it", file=sys.stderr)
            return 1
        minisign.PublicKey.from_file(ROOT / "index" / "minisign.pub").verify(
            (back / "index.json").read_bytes(), minisign.Signature.from_file(back / "index.json.minisig"))
    print(f"published the index, serial {serial}: {LIVE}index.json")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
