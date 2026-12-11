#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""The parity map: every legacy WinForms handler wiring (docs/port/UI-INVENTORY.md) linked to the new UI element that
performs it (app/parity-map.json). The owner asked that nothing from the original is lost; this makes it checkable.

Keys are "<Form>::<Handler>@<Control>.<Event>" ("@direct" for handlers the code calls directly). Values:
    {"status": "pending"}                                    not ported yet
    {"status": "ported", "element": "<objectName>", "test": "<test>"}  the element in the new UI and the test covering it
    {"status": "dropped", "adr": "ADR-nnn"}                  only with a decision record (the owner wants none)

Usage:  python3 tools/port/parity_map.py --check     exit 1 naming each problem
        python3 tools/port/parity_map.py --init      write a map with every key pending (keeps existing entries)
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
INVENTORY = ROOT / "docs" / "port" / "UI-INVENTORY.md"
MAP = ROOT / "app" / "parity-map.json"
STATUSES = {"pending", "ported", "dropped"}

_FORM = re.compile(r"^## (\S+) \(\d+ handlers?\)")
_ROW = re.compile(r"^\| `([^`]+)` \| ([^|]+?) \|")


def inventory_keys(path: Path = INVENTORY) -> list[str]:
    keys: list[str] = []
    form = None
    for line in path.read_text(encoding="utf-8").splitlines():
        if m := _FORM.match(line):
            form = m.group(1)
        elif form and (m := _ROW.match(line)):
            handler, wiring = m.group(1), m.group(2).strip()
            target = "direct" if wiring == "(called directly)" else wiring
            keys.append(f"{form}::{handler}@{target}")
    return keys


def initial_map(keys: list[str], existing: dict | None = None) -> dict:
    existing = existing or {}
    return {k: existing.get(k, {"status": "pending"}) for k in keys}


def problems(mapping: dict, keys: list[str]) -> list[str]:
    out: list[str] = []
    wanted = set(keys)
    for k in keys:
        if k not in mapping:
            out.append(f"missing: {k}")
    for k, v in mapping.items():
        if k not in wanted:
            out.append(f"unknown: {k}")
            continue
        status = v.get("status") if isinstance(v, dict) else None
        if status not in STATUSES:
            out.append(f"bad status {status!r}: {k}")
        elif status == "ported":
            if not v.get("element"):
                out.append(f"ported without element: {k}")
            if not v.get("test"):
                out.append(f"ported without test: {k}")
        elif status == "dropped" and not str(v.get("adr", "")).startswith("ADR-"):
            out.append(f"dropped without an ADR: {k}")
    return out


def main() -> int:
    parser = argparse.ArgumentParser()
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--check", action="store_true")
    group.add_argument("--init", action="store_true")
    args = parser.parse_args()
    keys = inventory_keys()
    existing = json.loads(MAP.read_text(encoding="utf-8")) if MAP.exists() else {}
    if args.init:
        MAP.write_text(json.dumps(initial_map(keys, existing), indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"{len(keys)} entries in {MAP.relative_to(ROOT)}")
        return 0
    found = problems(existing, keys)
    for p in found:
        print(p)
    ported = sum(1 for v in existing.values() if isinstance(v, dict) and v.get("status") == "ported")
    print(f"parity map: {len(keys)} wirings, {ported} ported, {len(found)} problem(s)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
