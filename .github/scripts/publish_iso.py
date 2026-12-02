#!/usr/bin/env python3
"""Attach the freshly built ISO to the rolling 'latest' release.

Run from CI on every push to main (GH_TOKEN = the workflow's GITHUB_TOKEN,
ISO_NAME = the ISO file name in the working directory). Creates the
release if it does not exist, deletes any previous asset with the same
name, and uploads the new one. Tagged version releases are untouched.
"""
import json
import os
import sys
import urllib.request

API = "https://api.github.com"
UPLOADS = "https://uploads.github.com"
TAG = "latest"


def req(url, token, method="GET", data=None, content_type=None):
    r = urllib.request.Request(url, method=method)
    r.add_header("Authorization", f"token {token}")
    r.add_header("User-Agent", "JarOS-CI")
    if data is not None:
        r.add_header("Content-Type",
                     content_type or "application/octet-stream")
    try:
        with urllib.request.urlopen(r, data=data, timeout=120) as resp:
            body = resp.read()
            return resp.status, body
    except urllib.error.HTTPError as e:
        return e.code, e.read()


def main():
    token = os.environ["GH_TOKEN"]
    repo = os.environ["GITHUB_REPOSITORY"]
    iso_name = os.environ["ISO_NAME"]
    iso_path = os.path.join(os.environ.get("GITHUB_WORKSPACE", "."), iso_name)

    if not os.path.exists(iso_path):
        print(f"error: {iso_path} not found", file=sys.stderr)
        return 1

    # 1. find (or create) the rolling release
    status, body = req(f"{API}/repos/{repo}/releases/tags/{TAG}", token)
    release_id = None
    if status == 200:
        release_id = json.loads(body)["id"]
        print(f"rolling release exists: id {release_id}")
    elif status == 404:
        payload = json.dumps({
            "tag_name": TAG,
            "target_commitish": os.environ.get("GITHUB_SHA", "main"),
            "name": "Latest build (main)",
            "body": ("Rolling release: the ISO built from the most recent "
                     "push to main. For versioned releases see the tags."),
            "prerelease": True,
        }).encode()
        status, body = req(f"{API}/repos/{repo}/releases", token,
                           method="POST", data=payload,
                           content_type="application/json")
        if status not in (200, 201):
            print(f"error: create release -> {status}: {body!r}",
                  file=sys.stderr)
            return 1
        release_id = json.loads(body)["id"]
        print(f"created rolling release: id {release_id}")
    else:
        print(f"error: find release -> HTTP {status}", file=sys.stderr)
        return 1

    sha = os.environ.get("GITHUB_SHA")
    if sha:
        status, _ = req(f"{API}/repos/{repo}/git/refs/tags/{TAG}", token,
                        method="PATCH", data=json.dumps({
                            "sha": sha, "force": True,
                        }).encode(), content_type="application/json")
        if status != 200:
            print(f"error: update rolling tag -> HTTP {status}", file=sys.stderr)
            return 1

    # 2. delete any previous asset with the same name
    status, body = req(f"{API}/repos/{repo}/releases/{release_id}/assets",
                       token)
    if status != 200:
        print(f"error: list assets -> HTTP {status}", file=sys.stderr)
        return 1
    for asset in json.loads(body):
        if asset["name"] == iso_name:
            del_status, _ = req(asset["url"], token, method="DELETE")
            if del_status != 204:
                print(f"error: delete asset -> HTTP {del_status}", file=sys.stderr)
                return 1
            print(f"deleted old asset {iso_name}: {del_status}")

    # 3. upload the new ISO
    with open(iso_path, "rb") as f:
        iso_data = f.read()
    status, body = req(
        f"{UPLOADS}/repos/{repo}/releases/{release_id}/assets"
        f"?name={iso_name}", token, method="POST", data=iso_data)
    if status not in (200, 201):
        print(f"error: upload asset -> {status}: {body!r}", file=sys.stderr)
        return 1
    url = json.loads(body)["browser_download_url"]
    print(f"published {iso_name} ({len(iso_data)} bytes) -> {url}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
