#!/usr/bin/env python3
"""Validate the release identity before building or publishing any artifacts."""
import argparse
import tomllib
import os
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SEMVER = re.compile(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?(?:\+([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?")

def metadata(tag):
    version = (ROOT / "VERSION").read_text().strip()
    match = SEMVER.fullmatch(version)
    if not match or any(p.isdigit() and len(p) > 1 and p[0] == "0" for p in (match[4] or "").split(".")):
        raise ValueError("VERSION must be valid SemVer")
    if tag != "v" + version:
        raise ValueError("Tag must equal v + VERSION")
    rpm = ".".join(match.group(1, 2, 3))
    if match[4]:
        rpm += "~" + match[4]
    if match[5]:
        rpm += "+" + match[5]
    return {"version": version, "rpm_version": rpm, "prerelease": str(bool(match[4])).lower()}

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag")
    args = parser.parse_args()
    result = metadata(args.tag)
    spec = ROOT / "packaging/rpm/drivesync-nautilus.spec"
    spec_version = re.search(r"^Version:\s*(\S+)$", spec.read_text(), re.MULTILINE)
    if not spec_version or spec_version[1] != result["rpm_version"]:
        raise ValueError("RPM spec Version must match VERSION")
    if tomllib.loads((ROOT / "Cargo.toml").read_text())["package"]["version"] != result["version"]:
        raise ValueError("Cargo version must match VERSION")
    output = "".join(f"{key}={value}\n" for key, value in result.items())
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a") as stream:
            stream.write(output)
    print(output, end="")
