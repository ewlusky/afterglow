#!/usr/bin/env python3
"""Writes module.json and sounds.json of the punch-ins: the sixteen pads stand in one list here, and the Lightpad's squares and what lies on
the face are made from it. (The shapes carved in the pads are the list's last column; the pictures in art/ were rendered from it.) Run it after a change; `make.py --check` says whether the files are its own."""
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
def square(i):
    r, c = divmod(i, 5)
    if r == 0: return [dict(row='dice', **{'as': 'knob'}), dict(row='tight', **{'as': 'knob'}), dict(row='climb', **{'as': 'knob'}), dict(row='grit', **{'as': 'knob'}), dict(row='mix', **{'as': 'knob'})][c]
    if c == 4: return {'as': 'choice', 'row': 'stay', 'value': 4 - r}
    p = (4 - r) * 4 + c
    return {'as': 'note', 'note': 36 + p, 'name': PADS[p][0]}


def place(p): return 30 + 150 * (p % 4), 28 + 148 * (3 - p // 4)              # a pad's corner on the drawing, 142 by 140


def face():
    """Everything that moves on art/slab.jpg. The pictures were rendered elsewhere; this only places them."""
    items = []; put = items.append
    def pic(f, x, y, w, h, **k): put({'as': 'picture', 'file': f'art/{f}.png', 'x': x, 'y': y, 'w': w, 'h': h, **k})
    def num(row, x, y, w, h, size, color): put({'as': 'value', 'row': row, 'x': x, 'y': y, 'w': w, 'h': h, 'size': size, 'align': 'center', 'color': color})
    lit = {'move': 'show', 'to': 1, 'blend': 'add'}
    for p in range(16): x, y = place(p); pic(f'pad-{p + 1:02d}', x - 30, y - 28, 202, 196, by=p, **lit)
    for p in range(16): pic(f'glow-{p + 1:02d}', 686, 27, 250, 250, by=p, **lit)
    pic('heart', 711, 52, 200, 200, by=81, **lit)
    put({'as': 'curve', 'view': [16, 64], 'x': 693, 'y': 34, 'w': 236, 'h': 236, 'color': '#ffc23d', 'draw': 'ring', 'line': 3, 'glow': True, 'blend': 'add'})
    pic('hand', 686, 27, 250, 250, by=80, move='turn', to=360, blend='add')
    caps = [('tight', 701, 452), ('climb', 811, 452), ('touch', 921, 452), ('grit', 701, 563), ('flick', 811, 563), ('mix', 921, 563)]
    for r, x, y in caps:
        pic('cap-' + r, x - 55, y - 55, 110, 110, row=r, **lit); pic('notch', x - 50, y - 50, 100, 100, row=r, move='turn', to=270); num(r, x - 34, y - 15, 68, 30, 18, '#fffaf0')
    for r, x, size in (('stay', 646, 17), ('dice', 816, 24)): num(r, x, 312, 160, 32, size, '#ffd27a'); put({'as': 'choice', 'row': r, 'x': x, 'y': 296, 'w': 160, 'h': 88, 'style': 'none'})
    for r, x, y in caps: put({'as': 'knob', 'row': r, 'x': x - 55, 'y': y - (52 if y < 500 else 47), 'w': 110, 'h': 111, 'style': 'none'})
    for p in range(16): x, y = place(p); put({'as': 'pad', 'note': 36 + p, 'name': PADS[p][0], 'style': 'none', 'x': x - 3, 'y': y - 3, 'w': 148, 'h': 146})
    return items


def module():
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
        'look': {'colors': {'back': '#0b0816', 'panel': '#1c1530', 'ink': '#fff3df', 'accent': '#ff6f7d', 'glow': '#ffc23d'}, 'knob': 'dot', 'letters': 'round',
                 'face': {'height': 640, 'art': 'art/slab.jpg', 'items': face()}},
        'phrase': [{'at': a, 'len': n, 'note': 36 + p, 'strike': 0.7, 'press': f} for a, n, p, f in
                   [(1, 1, 0, 0.1), (2, 1, 0, 0.6), (3.5, 0.5, 5, 0), (4, 1, 9, 0.4), (5, 1, 8, 0.5), (6, 2, 3, 0), (8.5, 1.5, 10, 0.4), (10, 1, 13, 0.8), (11, 1, 14, 0.7), (12, 1, 15, 0.8), (14, 2, 4, 0)]]}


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


files = {'module.json': neat(module()), 'sounds.json': neat({'sounds': [{'name': n, 'family': 'motion', 'knobs': k} for n, k in SOUNDS]})}
bad = 0
for name, text in files.items():
    path = os.path.join(HERE, name)
    if '--check' in sys.argv:
        if not os.path.exists(path) or open(path, encoding='utf-8').read() != text: bad = 1; print(name, 'is not what test/make.py writes')
    else:
        os.makedirs(os.path.dirname(path), exist_ok=True); open(path, 'w', encoding='utf-8', newline='\n').write(text)
sys.exit(bad)
