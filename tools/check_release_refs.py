#!/usr/bin/env python3
"""Check that the firmware version and every reference to this repo match a release tag.

    tools/check_release_refs.py 1.0.0 [--root DIR]

Scans packages/e1001.yaml, example/e1001.yaml and README.md (if present) for
"reterminal-e1001-esphome-firmware...@<ref>" and `firmware_version:`. Exit 0 when at least one ref
exists and all equal the tag; exit 1 otherwise, listing the offenders.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

FILES = ("packages/e1001.yaml", "example/e1001.yaml", "README.md")
REF = re.compile(r"reterminal-e1001-esphome-firmware[^@\s]*@([A-Za-z0-9._-]+)")
VERSION = re.compile(r"^\s*firmware_version:\s*[\"']?([^\"'\s]+)")


def find_refs(root: Path) -> list[tuple[str, int, str]]:
    refs = []
    for name in FILES:
        path = root / name
        if not path.exists():
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for match in REF.finditer(line):
                refs.append((name, number, match.group(1)))
            if match := VERSION.match(line):
                refs.append((name, number, match.group(1)))
    return refs


def check(tag: str, root: Path) -> int:
    refs = find_refs(root)
    if not refs:
        print("no release references found", file=sys.stderr)
        return 1
    wrong = [(name, number, ref) for name, number, ref in refs if ref != tag]
    for name, number, ref in wrong:
        print(f"{name}:{number}: {ref} (expected {tag})", file=sys.stderr)
    return 1 if wrong else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("tag")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    args = parser.parse_args(argv)
    return check(args.tag, args.root)


if __name__ == "__main__":
    raise SystemExit(main())
