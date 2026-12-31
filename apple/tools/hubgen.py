#!/usr/bin/env python3
# GlowCore / GlowKit – the module hub's constants, made from the engine's own headers and one table here.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   python3 apple/tools/hubgen.py           write app/glow_hub.gen.h and apple/Kit/GlowHub.gen.swift
#   python3 apple/tools/hubgen.py --check   write nothing; fail when the files in the tree are not what this writes
#
# Why: the Swift screens carry the player's event numbers as literals (app/ag_play.h PE_*), and the hub adds its own
# events and modulation destinations (ADR-001). One table here, read by Python, emits the Swift and C forms so the
# numbers can never drift. The PE_* values are parsed from app/ag_play.h itself (native build: AG_LOOP_SLOTS and
# AG_GROOVE defined), and the GS_* table from ipad/core/glue.h is checked for the holes the hub relies on.

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
PLAY_H = ROOT / "app" / "ag_play.h"
GLUE_H = ROOT / "ipad" / "core" / "glue.h"
GLUE_C = ROOT / "ipad" / "core" / "glue.c"
OUT_C = ROOT / "app" / "glow_hub.gen.h"
OUT_SWIFT = ROOT / "apple" / "Kit" / "GlowHub.gen.swift"

NATIVE_DEFINES = {"AG_LOOP_SLOTS", "AG_GROOVE", "AG_PUNCH", "AG_QUADS"}

# The hub's own numbers (ADR-001 D3) – the single source of truth for these.
HUB_EVENTS = [
    ("PE_HUB", 224),
    ("PE_MOD", 224),        # a = AGM_* destination, b = 0..65535 (32768 = rest)
    ("PE_MOD_REST", 225),   # a = destination, 255 = all
    ("PE_WRITE", 226),      # a = track, b = slot | flags << 4 | pending index << 8
]
HUB_AGM = [
    ("AGM_MACRO", 0),       # + track | macro << 2  (0..11)
    ("AGM_LEVEL", 16),      # + track
    ("AGM_PAN", 20),        # + track
    ("AGM_FX_X", 32),       # + slot 0..6 (reserved until ag_fx_dsp.h is read)
    ("AGM_FX_Y", 40),       # + slot 0..6 (reserved)
    ("AGM_FX_Z", 48),       # + slot 0..6 -> ag_prm.fx[slot].press
    ("AGM_GV_DENS", 64),    # + group (reserved)
    ("AGM_N", 96),
]
# g_snap layout (ipad/core/glue.c g_snap): offsets from the start of the 52-float tail, after the 16 head floats,
# AG_VOICES * 8 voice floats and AG_FX_SLOTS * 2 effect floats. Checked against glue.c's #defines below.
SNAP_TAIL_EXPECTED = 52
HUB_SNAP = [
    ("voicesStart", 16),
    ("voiceStride", 8),
    ("fxStride", 2),
    ("tail", 52),
    ("peaks", 8),        # 4 track peaks at tail+8..11
    ("chHigh", 12),      # chord intervals' high bits
    ("playing", 17),     # tp_run
    ("beat", 18),        # tp_beat
    ("countIn", 20),     # tp_count
    ("bar", 21),         # tp_bar
    ("recTrack", 22),    # lp_rec
    ("closesAt", 23),    # lp_target
    ("memory", 24),      # lp_mem
    ("sayCode", 26),     # agp_st.say
    ("sayArgument", 27),
    ("sayCount", 28),
    ("loops", 29),       # AG_TRACKS * 4 floats: state, bars, layers, position
    ("loopStride", 4),
    ("notes", 45),       # lp_notes
    ("demo", 46),        # demo
    ("slotsBase", 2),    # per track past the tail: slot at, queued, then AGL_SLOTS bars
    ("slotsTail", 9),    # after the slots: switch, M, take, next, undo, redo, bpm, bpmN, was
    ("switchAt", 0),
    ("firstBars", 1),
    ("take", 2),
    ("next", 3),
    ("undo", 4),
    ("redo", 5),
    ("bpm", 6),
    ("bpmN", 7),
    ("was", 8),
    ("hubBase", 145),    # (AG_HUB native) SNAP_HUB after the tail (52), the slots (65), the punch-ins (4) and the letters (24): 145 from the tail's start
    ("hubMacro", 0),     # 12: AGM_MACRO offsets (-1..1)
    ("hubLevel", 12),    # 4: AGM_LEVEL offsets
    ("hubPan", 16),      # 4: AGM_PAN offsets
    ("hubFXZ", 20),      # 7: AGM_FX_Z offsets
    ("hubCounter", 27),  # ag_mod_n: modulation events applied
    ("hubN", 28),
]


def swift_name(c_name):
    """PE_LINK_LOST -> linkLost; AGM_FX_Z -> fxZ; AGM_N -> n."""
    parts = c_name.split("_")[1:]
    if not parts:
        return c_name.lower()
    head = parts[0].lower()
    return head + "".join(p[:1].upper() + p[1:].lower() for p in parts[1:])


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return text


def active_enum_text(raw, defines):
    """The text of an enum block with #ifdef/#else/#endif resolved for the given defines."""
    out, stack, active = [], [], True
    for line in raw.splitlines():
        st = line.strip()
        m = re.match(r"#\s*(ifdef|ifndef)\s+(\w+)", st)
        if m:
            parent, cond = active, (m.group(2) in defines)
            if m.group(1) == "ifndef":
                cond = not cond
            stack.append([parent, cond, False])
            active = parent and cond
        elif re.match(r"#\s*else\b", st):
            parent, cond, _ = stack[-1]
            stack[-1][2] = True
            active = parent and (not cond)
        elif re.match(r"#\s*endif\b", st):
            parent, _, _ = stack.pop()
            active = parent
        elif active:
            out.append(line)
    return "\n".join(out)


def enum_values(raw, defines):
    text = strip_comments(active_enum_text(raw, defines))
    vals, nxt = {}, 0
    for item in text.split(","):
        item = " ".join(item.split()).strip(" {};")
        if not item:
            continue
        if "=" in item:
            name, expr = [x.strip() for x in item.split("=", 1)]
            expr = expr.strip(" {};")
            if re.fullmatch(r"-?\d+", expr):
                v = int(expr)
            elif expr in vals:
                v = vals[expr]
            elif re.fullmatch(r"\w+ - 1", expr) and expr[:-4] in vals:
                v = vals[expr[:-4]] - 1
            else:
                raise SystemExit("hubgen: cannot read enum value %r = %r" % (name, expr))
        else:
            name, v = item, nxt
        if not re.fullmatch(r"[A-Za-z_]\w*", name):
            raise SystemExit("hubgen: odd enum item %r" % item)
        vals[name] = v
        nxt = v + 1
    return vals


def read_pe():
    raw = PLAY_H.read_text(encoding="utf-8")
    start = raw.find("PE_KEY = 1")
    if start < 0:
        raise SystemExit("hubgen: app/ag_play.h has no PE_KEY enum")
    open_ = raw.rfind("enum", 0, start)
    open_ = raw.find("{", open_)
    end = raw.find("void agp_post", start)
    vals = enum_values(raw[open_ + 1:end], NATIVE_DEFINES)
    expected = {"PE_KEY": 1, "PE_SELECT": 3, "PE_LINK_LOST": 4, "PE_SUSTAIN": 6, "PE_TRACK_OFF": 7, "PE_DEMO": 8,
                "PE_FX": 9, "PE_REC": 10, "PE_UNDO": 11, "PE_CLEAR": 12, "PE_CLEAR_ALL": 13, "PE_TRANSPORT": 14,
                "PE_BTN_REC": 15, "PE_BTN_PLAY": 16, "PE_PANIC": 17, "PE_GROOVE": 22, "PE_FILL": 23, "PE_QUEUE": 24,
                "PE_QUEUE_SET": 25, "PE_KEEP": 26, "PE_CLEAR_SLOT": 27, "PE_STEP": 28, "PE_STAY": 29, "PE_PUNCH": 30, "PE_LOOPS": 34, "PE_LAST": 34}
    for name, want in expected.items():
        if vals.get(name) != want:
            raise SystemExit("hubgen: app/ag_play.h %s = %r, expected %r (numbers moved: ADR-001)" % (name, vals.get(name), want))
    return vals


def read_gs():
    raw = GLUE_H.read_text(encoding="utf-8")
    start = raw.find("GS_SOUND = 1")
    open_ = raw.rfind("enum", 0, start)
    open_ = raw.find("{", open_)
    end = raw.find("};", start)
    vals = enum_values(raw[open_ + 1:end], set())
    expected = {"GS_FX_LATCH": 54, "GS_FX_MASK": 55, "GS_GV_TRACK": 80, "GS_GV_LANES": 85, "GS_N_GROOVE_STYLES": 92,
                "GS_PE_LAST": 93}
    for name, want in expected.items():
        if vals.get(name) != want:
            raise SystemExit("hubgen: ipad/core/glue.h %s = %r, expected %r" % (name, vals.get(name), want))
    return vals


def read_snap_defines():
    raw = GLUE_C.read_text(encoding="utf-8")
    m = re.search(r"#define\s+SNAP_TAIL\s+(\d+)", raw)
    m2 = re.search(r"#define\s+SNAP_V\s+(\d+)", raw)
    m3 = re.search(r"#define\s+SNAP_HUB\s+(\d+)", raw)
    if not m or not m2 or not m3:
        raise SystemExit("hubgen: ipad/core/glue.c has no SNAP_TAIL / SNAP_V / SNAP_HUB")
    if int(m3.group(1)) != 28:
        raise SystemExit("hubgen: glue.c SNAP_HUB=%s, expected 28" % m3.group(1))
    if int(m.group(1)) != SNAP_TAIL_EXPECTED or int(m2.group(1)) != 8:
        raise SystemExit("hubgen: glue.c SNAP_TAIL=%s SNAP_V=%s, expected %d and 8" % (m.group(1), m2.group(1), SNAP_TAIL_EXPECTED))


def swift_text(pe):
    out = []
    out.append("// GlowKit – MADE by apple/tools/hubgen.py from app/ag_play.h and the hub tables: do not edit.")
    out.append("// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).")
    out.append("")
    out.append("/// The player's events (app/ag_play.h PE_*, the native build), and the hub's own past them (ADR-001 D3).")
    out.append("public enum HubPE {")
    for name, v in pe.items():
        if name.endswith("_"):          # (only there to count from)
            continue
        out.append("  public static let %s: Int = %d" % (swift_name(name), v))
    for name, v in HUB_EVENTS:
        out.append("  public static let %s: Int = %d" % (swift_name(name), v))
    out.append("}")
    out.append("")
    out.append("/// Hub modulation destinations (app/ag_engine.h AGM_* under AG_HUB): the key's base plus the track / slot / group.")
    out.append("public enum HubAGM {")
    for name, v in HUB_AGM:
        out.append("  public static let %s: Int = %d" % (swift_name(name), v))
    out.append("}")
    out.append("")
    out.append("/// The picture g_snap (ipad/core/glue.c): offsets from the start of its 52-float tail (after the head, voices, FX).")
    out.append("public enum HubSnap {")
    for name, v in HUB_SNAP:
        out.append("  public static let %s: Int = %d" % (name, v))
    out.append("}")
    out.append("")
    return "\n".join(out)


def c_text(pe):
    out = []
    out.append("/* GlowCore – MADE by apple/tools/hubgen.py from the hub tables: do not edit (python3 apple/tools/hubgen.py).")
    out.append(" * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).")
    out.append(" *")
    out.append(" * The module hub's numbers (ADR-001 D3). Included under AG_HUB; PE_* here are past PE_LAST's tail and")
    out.append(" * AGM_* are the destinations PE_MOD's a names. */")
    out.append("#ifndef GLOW_HUB_GEN_H")
    out.append("#define GLOW_HUB_GEN_H")
    out.append("")
    for name, v in HUB_EVENTS:
        out.append("#define %s %d" % (name, v))
    out.append("")
    out.append("enum {")
    for name, v in HUB_AGM[:-1]:
        out.append("  %s = %d," % (name, v))
    out.append("  %s = %d" % HUB_AGM[-1])
    out.append("};")
    out.append("")
    out.append("#endif")
    out.append("")
    return "\n".join(out)


def main(argv):
    pe = read_pe()
    read_gs()
    read_snap_defines()
    files = {OUT_C: c_text(pe), OUT_SWIFT: swift_text(pe)}
    check = "--check" in argv
    bad = 0
    for path, want in files.items():
        cur = path.read_text(encoding="utf-8") if path.exists() else None
        if check:
            if cur != want:
                print("hubgen: %s is not what the sources make" % path.relative_to(ROOT))
                bad += 1
        elif cur != want:
            path.write_text(want, encoding="utf-8", newline="\n")
            print("hubgen: wrote %s" % path.relative_to(ROOT))
    if check and not bad:
        print("hubgen: app/glow_hub.gen.h and apple/Kit/GlowHub.gen.swift are what the sources make (%d PE names)" % len(pe))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
