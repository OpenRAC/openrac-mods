#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""
OpenRAC's GitHub App, for the mods' GitHub Discussions (forge_gh.py, forge_issues.py): its token
lasts one job. Release files and the index are on Forgejo (forge_release.py).

The App comes from GITHUB_APP_ID and GITHUB_APP_KEY (its private key, PEM); the repository from
GITHUB_APP_REPO, else OpenRAC/openrac-mods. Needs openssl to sign the App's token. Standard
library only. Network failures are tried again (ci_retry.py).
"""

import base64
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ci_retry  # noqa: E402

API = os.environ.get("GITHUB_API_URL") or "https://api.github.com"
REPO = os.environ.get("GITHUB_APP_REPO") or "OpenRAC/openrac-mods"


class GitHubError(Exception):
    pass


def b64(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


def pem_key(key: str) -> str:
    """The App's key as a PEM file wants it. A secret pasted into a one-line field can come with
    its line breaks as "\\n" or as spaces, or as the whole file in base64."""
    key = key.replace("\\n", "\n").replace("\r", "").strip()
    if "-----BEGIN" not in key:
        try:
            key = base64.b64decode("".join(key.split()), validate=True).decode().strip()
        except ValueError:
            raise GitHubError("github_app_key is not a PEM private key (no BEGIN line)") from None
    match = re.fullmatch(r"(-----BEGIN [A-Z ]+-----)\s*(.*?)\s*(-----END [A-Z ]+-----)", key, re.DOTALL)
    if match is None:
        raise GitHubError("github_app_key is not a PEM private key (no END line after the BEGIN line)")
    body = "".join(match.group(2).split())
    lines = [body[i:i + 64] for i in range(0, len(body), 64)]
    return "\n".join([match.group(1), *lines, match.group(3)]) + "\n"


def app_jwt(app_id: str, key: str) -> str:
    """The App's own token (RS256), signed by openssl: the standard library has no RSA."""
    now = int(time.time())
    head = b64(json.dumps({"alg": "RS256", "typ": "JWT"}).encode())
    # GitHub takes the App ID as a number (a string fails "must be an Integer"), or the Client ID.
    app_id = app_id.strip().strip("'\"").strip()
    issuer = int(app_id) if app_id.isdigit() else app_id
    body = b64(json.dumps({"iat": now - 60, "exp": now + 540, "iss": issuer}).encode())
    with tempfile.NamedTemporaryFile("w", suffix=".pem", delete=False) as f:
        f.write(pem_key(key))
        pem = f.name
    try:
        signed = subprocess.run(["openssl", "dgst", "-sha256", "-sign", pem],
                                input=f"{head}.{body}".encode(), capture_output=True, check=False)
    finally:
        os.unlink(pem)
    if signed.returncode != 0:
        # openssl's own words (they never hold the key): which part of the key it could not read.
        raise GitHubError(f"openssl could not sign with github_app_key: {signed.stderr.decode(errors='replace').strip()[:500]}")
    return f"{head}.{body}.{b64(signed.stdout)}"


def call(method, url, token, body=None, data=None, headers=None, ok_missing=False):
    headers = {"Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json",
               "X-GitHub-Api-Version": "2022-11-28", **(headers or {})}
    if body is not None:
        data = json.dumps(body).encode()
        headers["Content-Type"] = "application/json"
    if not url.startswith(("https://", "http://")):
        url = f"{API}/{url}"
    def attempt():
        if hasattr(data, "seek"):
            data.seek(0)  # a file sent again from its start
        with urllib.request.urlopen(urllib.request.Request(url, data=data, method=method, headers=headers),
                                    timeout=1800) as answer:
            return answer.read()

    try:
        text = ci_retry.call(f"{method} {url.split('?')[0]}", attempt, idempotent=method != "POST")
    except urllib.error.HTTPError as error:
        if error.code == 404 and ok_missing:
            return None
        raise GitHubError(f"{method} {url}: HTTP {error.code} {error.read().decode(errors='replace')[:300]}") from None
    return json.loads(text) if text.strip() else None


def token() -> str:
    app_id = os.environ.get("GITHUB_APP_ID")
    key = os.environ.get("GITHUB_APP_KEY")
    if not app_id or not key:
        raise GitHubError("GITHUB_APP_ID and GITHUB_APP_KEY are needed (the secrets github_app_id and github_app_key)")
    jwt = app_jwt(app_id, key)
    installation = call("GET", f"repos/{REPO}/installation", jwt, ok_missing=True)
    if installation is None:
        # Which App the secrets are and where it is installed: what to fix on GitHub.
        app = call("GET", "app", jwt)
        where = [i["account"]["login"] + (" (all repositories)" if i.get("repository_selection") == "all" else " (selected repositories)")
                 for i in call("GET", "app/installations", jwt)]
        raise GitHubError(f"the App {app['slug']} (id {app['id']}) is not installed on {REPO}; "
                          f"it is installed on: {', '.join(where) or 'nothing'}")
    return call("POST", f"app/installations/{installation['id']}/access_tokens", jwt)["token"]
