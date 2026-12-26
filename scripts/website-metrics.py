#!/usr/bin/env python3
"""Read public release activity during deployment, never in the visitor's browser."""
import argparse
from datetime import datetime, timezone
import json
import re
import subprocess
from urllib.request import urlopen
import sys

REPO = "repos/qenterra/morph"
SITE = "https://qenterra.github.io/morph/"
DISTRIBUTION = re.compile(r"morph-[0-9]+\.[0-9]+\.[0-9]+-(?:(?:plugins-)?macos-(?:arm64|x64|universal)\.pkg|windows-(?:x64|arm64)(?:-setup\.exe|\.zip))", re.I)


def integer(value):
    if type(value) is not int or value < 0:
        raise ValueError("Invalid public metric")
    return value


def api(endpoint, pages=False):
    args = ["gh", "api", "--method", "GET", "-H", "Accept: application/vnd.github+json"]
    if pages:
        args += ["--paginate", "--slurp"]
    value = json.loads(subprocess.check_output([*args, f"{REPO}{endpoint}"], timeout=90))
    if not pages:
        return value
    if not isinstance(value, list) or not all(isinstance(page, list) for page in value):
        raise ValueError("Incomplete paginated response")
    return [record for page in value for record in page]


def collect(get=api):
    stars = integer(get("")["stargazers_count"])
    downloads = 0
    for release in get("/releases?per_page=100", pages=True):
        if release["draft"] or release["prerelease"] or not release["published_at"]:
            continue
        release_id = integer(release["id"])
        for asset in get(f"/releases/{release_id}/assets?per_page=100", pages=True):
            if asset["state"] == "uploaded" and DISTRIBUTION.fullmatch(asset["name"]):
                downloads += integer(asset["download_count"])
    return downloads, stars


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--skip-unchanged", action="store_true")
    args = parser.parse_args()
    downloads, stars = collect()
    stamp = datetime.now(timezone.utc).strftime("%Y-%m-%d %H:%M UTC")
    changed = True
    if args.skip_unchanged:
        # A stale/missing public page can cause a needless deploy, never a false 0.
        try:
            with urlopen(SITE, timeout=10) as response:
                html = response.read(500_000).decode()
            changed = f'data-release-counts="{downloads}:{stars}"' not in html
        except (OSError, UnicodeError) as error:
            print(f"Previous snapshot unavailable: {error}", file=sys.stderr)
    print("changed=" + str(changed).lower())
    print("snapshot=" + json.dumps({"downloads": downloads, "stars": stars, "as_of": stamp}, separators=(",", ":")))


if __name__ == "__main__":
    main()
