#!/usr/bin/env python3
"""Fail when a pinned Python requirement is missing or has another version."""

from __future__ import annotations

import argparse
from importlib import metadata
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
REQUIREMENT = re.compile(r"^([A-Za-z0-9_.-]+)==([^\s;]+)$")


def check(path: Path) -> list[str]:
    errors: list[str] = []
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        match = REQUIREMENT.fullmatch(line)
        if not match:
            errors.append(f"{path}:{number}: expected name==version, got {raw!r}")
            continue
        name, expected = match.groups()
        try:
            installed = metadata.version(name)
        except metadata.PackageNotFoundError:
            errors.append(f"{name}: missing (required {expected})")
            continue
        if installed != expected:
            errors.append(f"{name}: installed {installed}, required {expected}")
        else:
            print(f"{name}=={installed}")
    return errors


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--requirements",
        type=Path,
        action="append",
        help="Requirements file; repeat for several files (default: analysis and PortMaster)",
    )
    args = parser.parse_args(argv)
    paths = args.requirements or [
        ROOT / "tools" / "requirements-analysis.txt",
        ROOT / "tools" / "requirements-portmaster.txt",
    ]
    errors: list[str] = []
    for path in paths:
        try:
            errors.extend(check(path))
        except OSError as error:
            errors.append(str(error))
    for error in errors:
        print(f"error: {error}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
