#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 qewave and contributors
"""Golden digests of the 52 legacy palettes, parsed from the header text (independently of any C++ compiler).

Writes tests/core/data/palette_sha256.txt: one line per palette in legacy index order,
"<index> <name> <sha256 of R,G,B as little-endian uint16, 3*16384 values>". The C++ test
tests/core/test_palettes.cpp recomputes the digests from libircam_core and must match.

Also checks that RMH_Application_ColorBarAndPalette.cpp maps _ColorPaletteIndex_<N> to RMH_CustomPalette_<N>
for every palette, which is the mapping core/src/palettes.cpp assumes.

    python3 tests/port/palette_digests.py           # rewrite the golden file
    python3 tests/port/palette_digests.py --check   # exit 1 if it is out of date or the mapping differs
"""
import hashlib
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "src" / "RMH_CustomColorPalette_Resources.h"
MAPPING = ROOT / "src" / "RMH_Application_ColorBarAndPalette.cpp"
OUT = ROOT / "tests" / "core" / "data" / "palette_sha256.txt"


def parse():
    text = HEADER.read_text(encoding="utf-8-sig")
    index = {m.group(1): int(m.group(2)) for m in re.finditer(r"#define\s+_ColorPaletteIndex_(\w+)\s+(\d+)", text)}
    names_block = re.search(r"ColorPaletteNames\s*=\s*\{(.*?)\};", text, re.S).group(1)
    names = re.findall(r'"([^"]+)"', names_block)
    tables = {}
    for m in re.finditer(r"RMH_CustomPalette_(\w+)\s*\[3\]\s*\[16384\]\s*=\s*\{", text):
        end = text.index("};", m.end())
        values = [int(v) for v in re.findall(r"\d+", text[m.end():end])]
        if len(values) != 3 * 16384:
            raise SystemExit(f"{m.group(1)}: {len(values)} values, expected {3 * 16384}")
        tables[m.group(1)] = values
    return index, names, tables


def mapping_problems(index):
    text = MAPPING.read_text(encoding="utf-8-sig")
    problems = []
    for name in index:
        m = re.search(r"case\s+_ColorPaletteIndex_" + name + r"\s*:(.*?)break;", text, re.S)
        if not m:
            problems.append(f"no case for _ColorPaletteIndex_{name}")
            continue
        targets = set(re.findall(r"RMH_CustomPalette_(\w+)", m.group(1)))
        if targets != {name}:
            problems.append(f"_ColorPaletteIndex_{name} maps to {sorted(targets)}")
    return problems


def build():
    index, names, tables = parse()
    if len(names) != 52 or len(index) != 52 or len(tables) != 52:
        raise SystemExit(f"expected 52 palettes: names {len(names)}, macros {len(index)}, tables {len(tables)}")
    lines = []
    for i, name in enumerate(names):
        if index.get(name) != i:
            raise SystemExit(f"ColorPaletteNames[{i}] = {name} but _ColorPaletteIndex_{name} = {index.get(name)}")
        digest = hashlib.sha256(struct.pack(f"<{3 * 16384}H", *tables[name])).hexdigest()
        lines.append(f"{i} {name} {digest}")
    return "\n".join(lines) + "\n", mapping_problems(index)


def main():
    text, problems = build()
    for p in problems:
        print("MAPPING:", p)
    if "--check" in sys.argv:
        stale = not OUT.exists() or OUT.read_text() != text
        if stale:
            print(f"{OUT.relative_to(ROOT)} is out of date")
        return 1 if stale or problems else 0
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(text)
    print(f"wrote {OUT.relative_to(ROOT)}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
