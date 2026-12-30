#!/usr/bin/env python3
"""Writes src/chops_rows.h (the rows' numbers and ranges) and test/rows.h (what they start at, and the sounds) from module.json and
sounds.json, so that each number stands in one place. With --check it only says whether they are up to date.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import json, pathlib, sys
here = pathlib.Path(__file__).resolve().parent.parent
rows = json.loads((here / "module.json").read_text())["rows"]
sounds = json.loads((here / "sounds.json").read_text())["sounds"]
f = lambda v: f"{float(v)!r}f"
top = "/* made by test/gen.py from module.json and sounds.json: do not edit. SPDX-License-Identifier: MIT */\n#pragma once\n"
a = top + "enum { " + ", ".join("R_" + r["key"].upper() for r in rows) + ", ROWS };\nstatic const float ROW[ROWS][2] = {   /* min, max */\n" \
    + "".join(f"  {{ {f(r['min'])}, {f(r['max'])} }},   /* {r['key']} */\n" for r in rows) + "};\n"
at = {r["key"]: i for i, r in enumerate(rows)}
def values(s):
    v = [r["def"] for r in rows]
    for k, x in s.get("knobs", {}).items(): v[at[k]] = x
    return "{ " + ", ".join(map(f, v)) + " }"
b = top + f"enum {{ SOUNDS = {len(sounds)} }};\nstatic const struct {{ const char *name; float v[{len(rows)}]; }} SOUND[SOUNDS] = {{\n" \
    + "".join(f"  {{ \"{s['name']}\", {values(s)} }},\n" for s in sounds) + "};\n"
for path, text in ((here / "src" / "chops_rows.h", a), (here / "test" / "rows.h", b)):
    if "--check" not in sys.argv: path.write_text(text)
    elif not path.exists() or path.read_text() != text: sys.exit(f"{path.name} is not up to date: python3 test/gen.py")
