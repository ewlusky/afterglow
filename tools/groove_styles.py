#!/usr/bin/env python3
# The groove's styles for app/ag_groove.h (ATELIER DRUMS, iPad build): for each style and each kind of drum, two bars
# of sixteenths, a weight 0..9 a step (9: always, 0: never; the faders decide how much of the rest plays). Prints the
# tables that ag_groove.h holds; paste them over the old ones after a change. A step list a role, so the digits are
# checked here rather than counted by hand in C.  Run: python3 tools/groove_styles.py
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
ROLES = ['KICK', 'SNARE', 'CLAP', 'HAT', 'OPEN', 'CYMBAL', 'TOM', 'PERC']
def bars(b1, b2=None):
    b2 = b1 if b2 is None else b2
    out = ['0'] * 32
    for k, v in b1.items(): out[k] = str(v)
    for k, v in b2.items(): out[16 + k] = str(v)
    return ''.join(out)
def eo(even, odd, acc=None, extra=None):
    d = {i: (even if i % 2 == 0 else odd) for i in range(16)}
    if acc: d.update({i: acc for i in (0, 4, 8, 12)})
    if extra: d.update(extra)
    return d
S = {}
S['BREAK'] = {
  'KICK': bars({0: 9, 7: 4, 10: 8, 13: 1, 15: 2}, {0: 9, 2: 6, 10: 8, 11: 4, 14: 2}),
  'SNARE': bars({4: 9, 12: 9, 7: 2, 9: 3, 14: 2, 15: 3}, {4: 9, 12: 9, 6: 2, 9: 2, 14: 3, 15: 4}),
  'CLAP': bars({4: 3, 12: 3}),
  'HAT': bars(eo(6, 2, 7, {7: 3, 15: 3}), eo(6, 2, 7, {7: 3, 15: 4})),
  'OPEN': bars({}, {14: 5}),
  'CYMBAL': bars({0: 3}, {}),
  'TOM': bars({}, {13: 2, 15: 3}),
  'PERC': bars({3: 3, 6: 2, 11: 3}, {3: 3, 8: 2, 14: 3}),
}
S['STEADY'] = {
  'KICK': bars({0: 9, 4: 9, 8: 9, 12: 9, 7: 1, 14: 2}, {0: 9, 4: 9, 8: 9, 12: 9, 10: 2, 14: 3, 15: 1}),
  'SNARE': bars({4: 4, 12: 4}, {4: 4, 12: 4, 13: 2, 14: 3, 15: 4}),
  'CLAP': bars({4: 8, 12: 8}, {4: 8, 12: 8, 15: 2}),
  'HAT': bars(eo(5, 2, 4)),
  'OPEN': bars({2: 7, 6: 7, 10: 7, 14: 7}),
  'CYMBAL': bars({0: 3}, {}),
  'TOM': bars({}, {11: 2, 13: 2, 15: 2}),
  'PERC': bars({0: 3, 3: 5, 6: 4, 8: 3, 10: 2, 11: 5, 13: 1, 14: 4}, {0: 3, 3: 5, 6: 4, 8: 3, 11: 5, 12: 2, 14: 4, 15: 1}),
}
S['FUNK'] = {
  'KICK': bars({0: 9, 3: 4, 6: 6, 10: 7, 13: 3}, {0: 9, 2: 5, 7: 5, 10: 7, 14: 4}),
  'SNARE': bars({4: 9, 12: 9, 1: 2, 7: 3, 9: 2, 11: 3, 14: 3, 15: 2}, {4: 9, 12: 9, 2: 2, 6: 3, 9: 3, 11: 2, 13: 3, 15: 4}),
  'CLAP': bars({}, {12: 3}),
  'HAT': bars(eo(6, 4, 7)),
  'OPEN': bars({14: 5}, {10: 5}),
  'CYMBAL': bars({0: 3}, {}),
  'TOM': bars({}, {14: 2, 15: 2}),
  'PERC': bars({0: 4, 6: 3, 10: 3, 13: 2}, {0: 4, 4: 2, 8: 3, 14: 3}),
}
S['HALF'] = {
  'KICK': bars({0: 9, 7: 5, 10: 7, 14: 3}, {0: 9, 3: 5, 6: 3, 11: 7, 13: 3}),
  'SNARE': bars({8: 9}, {8: 9, 14: 2, 15: 3}),
  'CLAP': bars({8: 6}),
  'HAT': bars(eo(7, 5)),
  'OPEN': bars({}, {6: 3}),
  'CYMBAL': bars({0: 3}, {}),
  'TOM': bars({}, {12: 2, 13: 2}),
  'PERC': bars({5: 2, 13: 3}, {5: 2, 9: 2}),
}
S['TRESILLO'] = {
  'KICK': bars({0: 9, 4: 9, 8: 9, 12: 9}, {0: 9, 4: 9, 8: 9, 12: 9, 14: 2}),
  'SNARE': bars({3: 8, 6: 8, 11: 8, 14: 8}, {3: 8, 6: 8, 11: 8, 14: 8, 15: 2}),
  'CLAP': bars({6: 3, 14: 3}),
  'HAT': bars(eo(6, 3)),
  'OPEN': bars({}),
  'CYMBAL': bars({0: 3}, {}),
  'TOM': bars({}, {13: 2}),
  'PERC': bars({0: 6, 6: 6, 12: 6, 2: 2, 10: 2}, {4: 6, 8: 6, 10: 2, 14: 2}),
}
RATCHET = {'HALF': [7, 15, 16 + 3, 16 + 11, 16 + 14, 16 + 15]}
order = ['BREAK', 'STEADY', 'FUNK', 'HALF', 'TRESILLO']
print('static const char *const AGG_STYLE_NAME_[] = {', ', '.join(f'"{n}"' for n in order), '};')
print('static const char GVW[AGG_STYLES][GV_ROLES][33] = {')
for n in order:
    print(f'  /* {n} */ {{')
    for r in ROLES:
        s = S[n][r]; assert len(s) == 32 and all(c in '0123456789' for c in s)
        print(f'    "{s}",   /* {r} */')
    print('  },')
print('};')
print('static const uint32_t GV_RATCHET[AGG_STYLES] = {', ', '.join('0x%08Xu' % sum(1 << b for b in RATCHET.get(n, [])) for n in order), '};')
