#!/usr/bin/env python3
"""docs/cards/judge/littlefoot_traps.py FILE.littlefoot...: finds the places where a LittleFoot program does not mean what the
same line means in C (cards/littlefoot.md; ROLI's compiler, proven by littlefoot.sh). Exit 1 if any is found.
  shift   a shift takes the whole rest of the expression as its right side:  x >> 8 & 255  is  x >> (8 & 255)
  mixed   && || & | ^ have one precedence, left to right:                     a || b && c   is  (a || b) && c
          (found only where C would bind the later one first; a && b || c is the same in both)
  guard   && and || run both sides:                                           i < n && a[i] reads a[i] all the same"""
import re, sys
TOK = re.compile(r'<<=|>>=|<<|>>|&&|\|\||==|!=|<=|>=|\+\+|--|[-+*/%]=|[A-Za-z_]\w*|\d[\w.]*|\S')
LOGIC = {'||': 0, '&&': 1, '|': 2, '^': 3, '&': 4}         # how tightly C binds them
AFTER = set(LOGIC) | {'==', '!=', '<', '<=', '>', '>=', '?'}
found = 0
for name in sys.argv[1:]:
    src = open(name, encoding='utf-8', errors='replace').read()
    blank = lambda m: re.sub(r'[^\n]', ' ', m.group(0))
    src = re.sub(r"/\*.*?\*/|//[^\n]*|'(?:\\.|[^'])*'|\"[^\"\n]*\"", blank, src, flags=re.S)
    src = re.sub(r'^\s*#[^\n]*', blank, src, flags=re.M)
    level = [[None, set(), False]]                         # per bracket: a shift seen, the logic operators, names tested
    line = 1; at = 0; prev = ''
    for m in TOK.finditer(src):
        line += src.count('\n', at, m.start()); at = m.start(); t = m.group(0); top = level[-1]
        def say(kind, text):
            global found
            found += 1; print('%s:%d: %s: %s' % (name, line, kind, text))
        if t in '([{': level.append([None, set(), top[2] if t == '[' else False])
        elif t in ')]}':
            if len(level) > 1: level.pop()
        elif t in (';', ',', ':', '='): level[-1] = [None, set(), False]
        else:
            if top[0] and t in AFTER: say('shift', '%s after %s without brackets' % (t, top[0])); top[0] = None
            if t in ('<<', '>>'): top[0] = t
            if t in LOGIC and not (t == '&' and prev in ('(', ',', '=')):
                if any(LOGIC[t] > LOGIC[o] for o in top[1]): say('mixed', '%s beside %s without brackets' % (t, ' '.join(sorted(top[1]))))
                top[1].add(t)
        prev = t
    text = src.split('\n')
    for i, l in enumerate(text, 1):
        for g in re.finditer(r'(\w+)\s*(?:<|<=|>=|>|!=)\s*[\w.]+\s*(?:&&|\|\|)[^;{]*?\[\s*\1\b', l):
            found += 1; print('%s:%d: guard: %s is tested and used as an index in one expression' % (name, i, g.group(1)))
print('%s: %d places in %d files' % ('FAIL' if found else 'PASS', found, len(sys.argv) - 1))
sys.exit(1 if found else 0)
