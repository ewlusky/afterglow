#!/usr/bin/env python3
"""Local consistency check for the Utility Gain module files (not part of the common kit check)."""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def main():
    m = json.load(open(os.path.join(ROOT, "module.json"), encoding="utf-8"))
    s = json.load(open(os.path.join(ROOT, "sounds.json"), encoding="utf-8"))
    problems = []
    rows = {r["key"]: r for r in m["rows"]}
    names = set()
    for x in s["sounds"]:
        if not isinstance(x.get("name"), str) or not x["name"] or x["name"] in names:
            problems.append("bad or duplicate sound name: %r" % x.get("name"))
        names.add(x.get("name"))
        for k, v in x.get("knobs", {}).items():
            if k not in rows:
                problems.append("%s: no row %s" % (x["name"], k))
            elif not (rows[k]["min"] <= v <= rows[k]["max"]):
                problems.append("%s: %s=%r outside range" % (x["name"], k, v))
            elif rows[k]["unit"] in ("bool", "enum") and v != int(v):
                problems.append("%s: %s=%r must be whole" % (x["name"], k, v))
    for p in problems:
        print("FAIL", p)
    print("check_files: %d sounds, %d problem(s)" % (len(s["sounds"]), len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
