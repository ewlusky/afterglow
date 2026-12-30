#!/usr/bin/env python3
"""Writes module.json, sounds.json and art/ of the punch-ins: the sixteen pads stand in one list here, and the Lightpad's squares, the
drawing and the picture that lights each pad are made from it. Run it after a change; `make.py --check` says whether the files are its own."""
import json, math, os, sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# lowest row first: name, foot and head colour, how its strings lie over a bar (0..1)
hit = lambda x: math.exp(-5 * (x % 1))
PADS = [
    ('Roll', '#c2324e', '#ff8a3c', lambda x: hit(x * 8)), ('Triplet', '#d6472f', '#ffb13c', lambda x: hit(x * 6)),
    ('Gallop', '#a72a62', '#ff6f45', lambda x: hit(x * 8) if int(x * 8) % 4 != 1 else hit(x * 4) * 0.6), ('Build', '#e0602b', '#ffd04a', lambda x: hit(x * [4, 8, 16, 32][min(3, int(x * 4))]) * (0.35 + 0.65 * x)),
    ('Stop', '#8a1f6b', '#ff5376', lambda x: (1 - x) * (0.5 + 0.5 * math.sin(38 * (1 - (1 - x) ** 3)))), ('Reverse', '#8b2a9b', '#ff62ad', lambda x: math.exp(-5 * (1 - (x * 2) % 1))),
    ('Scratch', '#6a2bb0', '#e65fdc', lambda x: 0.5 + 0.5 * math.sin(16 * math.sin(2 * math.pi * x * 1.5))), ('Half', '#4a35c4', '#b970ff', lambda x: math.exp(-1.6 * x) * (0.55 + 0.45 * math.cos(9 * x))),
    ('Shuffle', '#3a45d0', '#55b4ff', lambda x: hit(x * 8) * [1, .4, .8, .4, .5, 1, .3, .9][int(x * 8) % 8]), ('Glitch', '#2766d2', '#3fe0e6', lambda x: [hit(x * 8), hit(x * 48), hit(x * 8), math.exp(-5 * (1 - (x * 8) % 1)), hit(x * 32), hit(x * 8), hit(x * 24), hit(x * 8)][int(x * 8) % 8]),
    ('Gate', '#17808f', '#4fe3ae', lambda x: 0.8 if (x * 8) % 1 < 0.58 else 0.05), ('Freeze', '#5a5fd8', '#b4d6ff', lambda x: 0.5 + 0.22 * math.sin(x * 21) + 0.16 * math.sin(x * 34)),
    ('Thin', '#8a9c2c', '#f7ef6e', lambda x: 0.5 + 0.42 * x * math.sin(60 * x * x + 6 * x)), ('Close', '#d1842a', '#ffe45c', lambda x: 0.5 + 0.42 * (1 - x) * math.sin(60 * (x - x * x / 2))),
    ('Crush', '#b8552f', '#ffd25c', lambda x: 0.5 + round(math.sin(math.floor(x * 14) / 2) * 2) / 5), ('Echo', '#b86f7e', '#fff0a0', lambda x: hit(x * 5) * 0.72 ** int(x * 5)),
]
N = lambda key, name, d, main=False, unit='norm', lo=0, hi=1, **more: dict(key=key, name=name, **{'def': d}, min=lo, max=hi, unit=unit, **more, **({'main': True} if main else {}))
ROWS = [
    N('stay', 'Pads let go', 0, True, 'enum', 0, 3, choices=['With the finger', 'On the beat', 'On the bar', 'When touched']),
    N('dice', 'Dice', 0, True, 'enum', 0, 15, choices=[str(i + 1) for i in range(16)]),
    N('touch', 'Lean', 0.5, True), N('tight', 'Tight', 0, True), N('climb', 'Climb', 0, True, 'semis', -24, 24), N('mix', 'Mix', 1, True),
    N('grit', 'Grit', 0, True), N('flick', 'Flick', 0.5, True),
    N('time', 'Echo time', 2, unit='enum', hi=4, choices=['Sixteenth', 'Eighth', 'Dotted eighth', 'Quarter', 'Dotted quarter']),
    N('again', 'Echo again', 0.55), N('crush', 'Crush depth', 0.6), N('edge', 'Filter edge', 0.35),
]
for i, r in enumerate(ROWS): r['index'] = i
SOUNDS = [
    ('Straight', {}), ('Tape Room', dict(grit=0.35, tight=0.1, flick=0.7, again=0.62)), ('Short and Dry', dict(tight=0.8, flick=0, again=0.3, time=1)),
    ('Falling Down', dict(climb=-12, grit=0.2)), ('Up the Stairs', dict(climb=12, tight=0.35)), ('Rocket', dict(climb=24, stay=2, flick=0.9, time=3)),
    ('Dub Hands', dict(flick=1, again=0.8, time=2, edge=0.6, grit=0.25)), ('Broken Radio', dict(grit=0.7, crush=1, edge=0.75, dice=6)),
    ('Underneath', dict(mix=0.55, tight=0.4, flick=0.3)), ('Loose Dice', dict(dice=10, touch=0.7, tight=0.2)), ('On the Bar', dict(stay=2)), ('Leave It On', dict(stay=3, mix=0.8)),
]
W, H, X, Y, C, R, G = 1000, 620, 24, 24, 146, 137, 8        # the drawing: the pads' corner, one pad's size, the gap


def square(i):
    r, c = divmod(i, 5)
    if r == 0: return [dict(row='dice', **{'as': 'knob'}), dict(row='tight', **{'as': 'knob'}), dict(row='climb', **{'as': 'knob'}), dict(row='grit', **{'as': 'knob'}), dict(row='mix', **{'as': 'knob'})][c]
    if c == 4: return {'as': 'choice', 'row': 'stay', 'value': 4 - r}
    p = (4 - r) * 4 + c
    return {'as': 'note', 'note': 36 + p, 'name': PADS[p][0]}


def place(p): return X + (p % 4) * (C + G), Y + (3 - p // 4) * (R + G)


def module():
    k = lambda row, x, y, s=100: {'as': 'knob', 'row': row, 'x': x, 'y': y, 'w': s, 'h': s}
    items = [{'as': 'picture', 'file': 'art/veil.svg', 'x': place(p)[0], 'y': place(p)[1], 'w': C, 'h': R, 'by': p, 'move': 'fade', 'to': 0} for p in range(16)]
    for p in range(16):
        x, y = place(p); items += [{'as': 'pad', 'note': 36 + p, 'name': PADS[p][0], 'style': 'none', 'x': x, 'y': y, 'w': C, 'h': R},
                                   {'as': 'text', 'text': PADS[p][0], 'size': 20, 'color': '#fff8ea', 'x': x + 14, 'y': y + R - 36, 'w': C - 20, 'h': 28}]
    items += [{'as': 'curve', 'view': [16, 64], 'x': 668, 'y': 40, 'w': 308, 'h': 90, 'color': '#ffd04a'},
              {'as': 'choice', 'row': 'stay', 'x': 668, 'y': 160, 'w': 308, 'h': 62}, {'as': 'choice', 'row': 'dice', 'x': 668, 'y': 238, 'w': 308, 'h': 62},
              k('tight', 668, 326), k('climb', 772, 326), k('touch', 876, 326), k('grit', 668, 466), k('flick', 772, 466), k('mix', 876, 466)]
    K = lambda *r: [{'as': 'choice' if x in ('stay', 'dice', 'time') else 'knob', 'row': x} for x in r]
    return {
        'id': 'atelier.eff.punch', 'kind': 'effect', 'family': 'motion', 'name': 'Punch-ins', 'version': 1,
        'about': 'Sixteen pads that roll, stop, turn and scatter whatever is playing, and let go in time.',
        'tags': ['live', 'performance', 'stutter', 'tape', 'glitch', 'remix'], 'caps': {'abi': 1, 'loadQ8': 14, 'loadFrom': 'guess'}, 'rows': ROWS,
        'ports': [{'key': 'in', 'name': 'In', 'kind': 'sound', 'dir': 'in'}, {'key': 'pads', 'name': 'Pads', 'kind': 'notes', 'dir': 'in'}, {'key': 'out', 'name': 'Out', 'kind': 'sound', 'dir': 'out'},
                  {'key': 'cut', 'name': 'Each cut', 'kind': 'control', 'dir': 'out', 'min': 0}, {'key': 'lean', 'name': 'Lean', 'kind': 'control', 'dir': 'out', 'min': 0}],
        'faces': {'panel': [
            {'name': 'Pads', 'sections': [{'name': 'Time', 'items': K('stay', 'dice', 'tight')}, {'name': 'Hands', 'items': K('touch', 'climb', 'flick')}, {'name': 'Sound', 'items': K('grit', 'mix')}]},
            {'name': 'Echo', 'sections': [{'name': 'Echo', 'items': K('time', 'again')}, {'name': 'Filter and Crush', 'items': K('edge', 'crush')}]}],
            'lightpad': {'as': 'squares', 'squares': [square(i) for i in range(25)]},
            'pencil': {'tilt': {'row': 'grit', 'amount': 0.6}, 'roll': {'row': 'climb', 'amount': 0.5}, 'assign': True}},
        'look': {'colors': {'back': '#100b20', 'panel': '#1e1636', 'ink': '#fff3df', 'accent': '#ff6f7d', 'glow': '#ffd04a'}, 'knob': 'arc', 'letters': 'round',
                 'face': {'height': H, 'art': 'art/face.svg', 'items': items}},
        'phrase': [{'at': a, 'len': n, 'note': 36 + p, 'strike': 0.7, 'press': f} for a, n, p, f in
                   [(1, 1, 0, 0.1), (2, 1, 0, 0.6), (3.5, 0.5, 5, 0), (4, 1, 9, 0.4), (5, 1, 8, 0.5), (6, 2, 3, 0), (8.5, 1.5, 10, 0.4), (10, 1, 13, 0.8), (11, 1, 14, 0.7), (12, 1, 15, 0.8), (14, 2, 4, 0)]]}


def art():
    d, s = [], []
    for p, (name, foot, head, f) in enumerate(PADS):
        x, y = place(p)
        d.append(f'<linearGradient id="g{p}" x1="0" y1="1" x2="1" y2="0"><stop offset="0" stop-color="{foot}"/><stop offset="1" stop-color="{head}"/></linearGradient>')
        s.append(f'<rect x="{x}" y="{y}" width="{C}" height="{R}" rx="16" fill="url(#g{p})"/><path d="M{x} {y + R - 40}c{C * .3:.0f} -16 {C * .6:.0f} 14 {C} -4v28q0 16 -16 16h{-(C - 32)}q-16 0 -16 -16z" fill="#100b20" opacity=".34"/>')   # (a hill of paper to stand the name on)
        for k in range(4):                                   # four strings, each a little calmer than the one in front
            pts = ' '.join(f'{x + 12 + (C - 24) * i / 48:.1f},{y + 42 + k * 16 - (28 - 6 * k) * f(min(.9999, i / 48)):.1f}' for i in range(49))
            s.append(f'<polyline points="{pts}" fill="none" stroke="#fff8ea" stroke-width="{2.4 - .4 * k:.1f}" stroke-linejoin="round" opacity="{.95 - .2 * k:.2f}"/>')
    face = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}"><defs><radialGradient id="b" cx=".3" cy="0" r="1.2"><stop offset="0" stop-color="#2b1c4d"/><stop offset="1" stop-color="#100b20"/></radialGradient>' + ''.join(d) + \
        f'</defs><rect width="{W}" height="{H}" fill="url(#b)"/>' + ''.join(s) + '<rect x="656" y="24" width="332" height="118" rx="16" fill="#1e1636"/><rect x="656" y="150" width="332" height="160" rx="16" fill="#1e1636"/><rect x="656" y="318" width="332" height="278" rx="16" fill="#1e1636"/></svg>\n'
    return {'art/face.svg': face, 'art/veil.svg': f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {C} {R}"><rect width="{C}" height="{R}" rx="16" fill="#100b20" opacity=".45"/></svg>\n'}


def neat(m):                                                 # one row, item or square to a line
    t = json.dumps(m, ensure_ascii=False)
    out, depth, text, prev = [], 0, False, ''
    flat = json.loads(t)
    def w(v, ind):
        one = json.dumps(v, ensure_ascii=False)
        if len(one) + ind < 150 or not isinstance(v, (dict, list)): return one
        pad = ' ' * (ind + 2)
        if isinstance(v, dict): return '{\n' + ',\n'.join(f'{pad}{json.dumps(k)}: {w(x, ind + 2)}' for k, x in v.items()) + '\n' + ' ' * ind + '}'
        return '[\n' + ',\n'.join(pad + w(x, ind + 2) for x in v) + '\n' + ' ' * ind + ']'
    return w(flat, 0) + '\n'


files = {'module.json': neat(module()), 'sounds.json': neat({'sounds': [{'name': n, 'family': 'motion', 'knobs': k} for n, k in SOUNDS]}), **art()}
bad = 0
for name, text in files.items():
    path = os.path.join(HERE, name)
    if '--check' in sys.argv:
        if not os.path.exists(path) or open(path, encoding='utf-8').read() != text: bad = 1; print(name, 'is not what test/make.py writes')
    else:
        os.makedirs(os.path.dirname(path), exist_ok=True); open(path, 'w', encoding='utf-8', newline='\n').write(text)
sys.exit(bad)
