#!/usr/bin/env python3
"""Covers for packs of one's own that are on the phone already: one small zip, so that no pack has to be copied again.

    python3 covers.py <folder of pictures> [<where to>/Covers.zip]

The folder holds one picture a pack, called by the pack's id ("low-end.jpg"): a JPEG of 1024 x 1024, 400 KB at most. A covers.json
beside them, {"low-end": {"colours": ["#112233", "#AABBCC"]}}, says which two colours go with a picture; without it a pack keeps its
own. In the app the zip is added like a pack. What is in it goes before a pack's own cover, and the next of the same name takes its
place.

SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import json, os, re, sys, time, zipfile

SIDE, MOST = 1024, 400 * 1024

def size(b):
    """a JPEG's width and height; None: it is none"""
    if b[:2] != b'\xff\xd8': return None
    at = 2
    while at + 9 < len(b):
        if b[at] != 0xff: return None
        kind = b[at + 1]
        if kind == 0xff: at += 1; continue                                     # (filling before a marker)
        if kind in (0x01, *range(0xd0, 0xd8)): at += 2; continue               # (markers with nothing after them)
        if 0xc0 <= kind <= 0xcf and kind not in (0xc4, 0xc8, 0xcc): return int.from_bytes(b[at + 7:at + 9], 'big'), int.from_bytes(b[at + 5:at + 7], 'big')
        at += 2 + int.from_bytes(b[at + 2:at + 4], 'big')
    return None

def gather(folder):
    """({pack id: bytes}, [what is wrong])"""
    good, wrong = {}, []
    for n in sorted(os.listdir(folder)):
        i, end = os.path.splitext(n)
        if end.lower() not in ('.jpg', '.jpeg', '.png', '.webp', '.heic'): continue
        b = open(os.path.join(folder, n), 'rb').read(); how = size(b)
        if not re.fullmatch('[a-z0-9-]{1,40}', i): wrong.append('%s: a picture is called by its pack\'s id (small letters, digits and -)' % n)
        elif how is None: wrong.append('%s: no JPEG' % n)
        elif how != (SIDE, SIDE) or len(b) > MOST: wrong.append('%s: %d x %d and %d KB; it should be %d x %d, %d KB at most' % (n, *how, len(b) // 1024, SIDE, SIDE, MOST // 1024))
        elif i in good: wrong.append('%s: there is another for %s' % (n, i))
        else: good[i] = b
    return good, wrong

def colours(folder):
    """{pack id: two colours} out of covers.json, where there is one"""
    at = os.path.join(folder, 'covers.json')
    if not os.path.exists(at): return {}
    say = json.load(open(at, encoding='utf-8')); two = {i: v.get('colours') for i, v in say.items() if v.get('colours')}
    for i, c in two.items():
        if len(c) != 2 or not all(re.fullmatch('#[0-9A-Fa-f]{6}', x) for x in c): sys.exit('Nothing was written: covers.json gives %s other than two colours like #112233.' % i)
    return two

def write(path, covers, version, two={}):
    part = path + '.part'
    with zipfile.ZipFile(part, 'w', zipfile.ZIP_STORED) as z:
        z.writestr('glowpack.json', json.dumps({'glowpack': 1, 'id': 'covers', 'name': 'Covers', 'kind': 'covers', 'version': version, 'covers': {i: {'cover': i + '.jpg', **({'colours': two[i]} if i in two else {})} for i in covers}}, indent=1))
        for i, b in covers.items(): z.writestr(i + '.jpg', b)
    os.replace(part, path)

def main():
    if len(sys.argv) not in (2, 3): sys.exit(__doc__)
    folder = sys.argv[1]; to = sys.argv[2] if len(sys.argv) > 2 else os.path.join(folder, 'Covers.zip'); good, wrong = gather(folder)
    for w in wrong: print('  ' + w)
    if wrong or not good: sys.exit('Nothing was written: %s.' % ('put the above right first' if wrong else 'there is no picture in ' + folder))
    write(to, good, int(time.time()), colours(folder)); print('%s: covers for %d packs, %.1f MB' % (to, len(good), os.path.getsize(to) / 1e6))

if __name__ == '__main__': main()
