#!/usr/bin/env python3
"""Has Sunshine published a security advisory or a release that DuoShine doesn't have yet?

Compares SUNSHINE.json with what Sunshine publishes. For .github/workflows/sunshine.yml, which runs it every day.
Ends with 1 if an advisory is open. With `--issue` it also opens an issue for it, once, so that the maintainer gets a mail.
A newer release alone is only mentioned: Sunshine makes many, and what matters in them is announced as an advisory.
"""
import json
import os
import pathlib
import re
import subprocess
import sys

here = pathlib.Path(__file__).resolve().parents[2]
ours = json.loads((here / "SUNSHINE.json").read_text())


def github(path: str, *more: str):
    return json.loads(subprocess.run(["gh", "api", path, *more], check=True, capture_output=True, text=True).stdout)


def numbers(version: str) -> tuple:
    return tuple(int(n) for n in re.findall(r"\d+", version)[:3])


def closed_in(advisory: dict) -> list:
    """The versions Sunshine says are repaired, as in ">= 2026.516.143833" or "2026.914.233613"."""
    return [numbers(v["patched_versions"]) for v in advisory.get("vulnerabilities") or [] if numbers(v.get("patched_versions") or "")]


mine, still_open = numbers(ours["release"]), []
print(f"DuoShine contains Sunshine {ours['release']}, and {len(ours['fixes'])} later security fixes.\n")
advisories = github("repos/LizardByte/Sunshine/security-advisories?per_page=100")
for a in sorted(advisories, key=lambda a: a["published_at"], reverse=True):
    versions = closed_in(a)
    if a["ghsa_id"] in ours["fixes"]:
        state = "brought over"
    elif versions and max(versions) <= mine:
        state = "in the version DuoShine contains"
    else:
        state = "NOT CLOSED"
        still_open.append(a)
    print(f"{a['published_at'][:10]}  {a['ghsa_id']}  {(a.get('severity') or '?'):8}  {state:33}  {a['summary']}")
if not advisories:
    sys.exit("Sunshine's list of advisories came back empty, which it never was. Something is wrong with this check.")

newest = github("repos/LizardByte/Sunshine/releases/latest")
if numbers(newest["tag_name"]) > mine:
    print(f"\n::notice::Sunshine's newest release is {newest['tag_name']}, from {newest['published_at'][:10]}. DuoShine contains {ours['release']} and the security fixes above.")

if still_open and "--issue" in sys.argv:
    repository = os.environ["GITHUB_REPOSITORY"]
    known = " ".join(i["title"] for i in github(f"repos/{repository}/issues?state=all&per_page=100&creator=github-actions[bot]"))
    for a in still_open:
        if a["ghsa_id"] not in known:
            github(f"repos/{repository}/issues", "-f", f"title=Sunshine has a security fix that DuoShine lacks: {a['ghsa_id']}", "-f",
                   f"body={a['html_url']}\n\nSunshine calls it {a.get('severity')}. DuoShine contains {ours['release']}. To close this, bring the fix over (docs/development.md says how), and note it in SUNSHINE.json.")
for a in still_open:
    print(f"::error::DuoShine lacks Sunshine's fix for {a['ghsa_id']}: {a['html_url']}")
sys.exit(1 if still_open else 0)
