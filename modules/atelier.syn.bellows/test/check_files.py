#!/usr/bin/env python3
"""Local consistency check for the Bellows module files (not part of the common kit check)."""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def main():
    m = json.load(open(os.path.join(ROOT, "module.json"), encoding="utf-8"))
    s = json.load(open(os.path.join(ROOT, "sounds.json"), encoding="utf-8"))
    rows = [r["key"] for r in m["rows"]]
    defaults = {r["key"]: float(r["def"]) for r in m["rows"]}
    resolved = []
    for x in s["sounds"]:
        vals = [defaults[k] for k in rows]
        for k, v in x.get("knobs", {}).items():
            vals[rows.index(k)] = float(v)
        resolved.append((x["name"], vals))
    src = open(os.path.join(ROOT, "src", "bellows_sounds.c"), encoding="utf-8").read()
    pat = re.compile(r'\{ "([^"]+)", \{ ([^}]+) \} \}')
    found = []
    for mm in pat.finditer(src):
        vals = [float(x.strip().rstrip("f")) for x in mm.group(2).split(",")]
        found.append((mm.group(1), vals))
    problems = []
    if len(resolved) != len(found):
        problems.append("sounds count json %d vs C %d" % (len(resolved), len(found)))
    for (n1, v1), (n2, v2) in zip(resolved, found):
        if n1 != n2:
            problems.append("name mismatch %r vs %r" % (n1, n2))
        elif len(v1) != len(v2) or any(abs(a - b) > 1e-6 for a, b in zip(v1, v2)):
            problems.append("knob values mismatch for %s" % n1)
    for x in s["sounds"]:
        if len(x["name"]) > 24:
            problems.append("name too long: " + x["name"])
    for q in m.get("phrase", []):
        if q["at"] + q["len"] > 32:
            problems.append("phrase past 32 beats")
    for p in problems:
        print("FAIL", p)
    print("check_files: %d sounds, %d problem(s)" % (len(resolved), len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
