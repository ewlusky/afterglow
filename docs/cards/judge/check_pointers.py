#!/usr/bin/env python3
"""docs/cards/judge/check_pointers.py [--local ID=DIR ...]: the library's outside check on its own claims.
Every line in docs/cards/*.md holding   @src ID PATH#Ln "anchor"   is checked: the file is read at the full sha that
docs/cards/SOURCES.tsv pins for ID (GitHub contents API through gh, or `git show` in a local clone given with --local), and
the anchor text must occur within 6 lines of Ln. Exit 1 if any pointer fails. A failing pointer means the card's claim
is no longer tied to the code it cites: fix the card, never the anchor alone. A space in PATH is written ~ ."""
import base64, json, os, re, ssl, subprocess, sys, urllib.parse, urllib.request

LIB = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
POINTER = re.compile(r'@src\s+(\S+)\s+(\S+?)#L(\d+)\s+"((?:[^"\\]|\\.)+)"')
local = dict(a.split('=', 1) for a in sys.argv[1:] if '=' in a)

src = {}
for line in open(os.path.join(LIB, 'SOURCES.tsv'), encoding='utf-8'):
    if line.startswith('#') or not line.strip(): continue
    f = line.rstrip('\n').split('\t')
    src[f[0]] = (f[1], f[2])

cache = {}
def fetch(id_, path):
    key = (id_, path)
    if key in cache: return cache[key]
    repo, sha = src[id_]
    text = None
    if id_ in local:
        r = subprocess.run(['git', '-C', local[id_], 'show', '%s:%s' % (sha, path)], capture_output=True)
        if r.returncode == 0: text = r.stdout.decode('utf-8', 'replace')
    if text is None:
        ref = '' if sha == 'HEAD' else '?ref=' + sha
        r = subprocess.run(['gh', 'api', 'repos/%s/contents/%s%s' % (repo, urllib.parse.quote(path), ref)], capture_output=True)
        if r.returncode == 0:
            text = base64.b64decode(json.loads(r.stdout)['content']).decode('utf-8', 'replace')
    if text is None and sha != 'HEAD':                     # public repos: raw.githubusercontent.com at the pinned sha
        ca = os.path.expanduser('~/.ccr/ca-bundle.crt')
        ctx = ssl.create_default_context(cafile=ca) if os.path.exists(ca) else None
        try:
            with urllib.request.urlopen('https://raw.githubusercontent.com/%s/%s/%s' % (repo, sha, urllib.parse.quote(path)), context=ctx, timeout=30) as r:
                text = r.read().decode('utf-8', 'replace')
        except Exception as e:
            print('  (raw fetch %s %s: %s)' % (id_, path, e))
    cache[key] = text.splitlines() if text is not None else None
    return cache[key]

fails = n = 0
cards = sorted(f for f in os.listdir(LIB) if f.endswith('.md'))
for card in cards:
    for ln, line in enumerate(open(os.path.join(LIB, card), encoding='utf-8'), 1):
        for m in POINTER.finditer(line):
            id_, path, at, anchor = m.group(1), m.group(2).replace('~', ' '), int(m.group(3)), m.group(4).replace('\\"', '"')
            n += 1
            if id_ not in src: print('FAIL %s:%d unknown source %s' % (card, ln, id_)); fails += 1; continue
            lines = fetch(id_, path)
            if lines is None: print('FAIL %s:%d cannot read %s %s' % (card, ln, id_, path)); fails += 1; continue
            window = lines[max(0, at - 7):at + 6]
            if not any(anchor in w for w in window):
                hit = [i + 1 for i, w in enumerate(lines) if anchor in w]
                print('FAIL %s:%d %s %s#L%d "%s" (found at %s)' % (card, ln, id_, path, at, anchor, hit[:3] or 'nowhere'))
                fails += 1
print('%s: %d pointers in %d cards, %d failing' % ('FAIL' if fails else 'PASS', n, len(cards), fails))
sys.exit(1 if fails else 0)
