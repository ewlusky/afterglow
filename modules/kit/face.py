#!/usr/bin/env python3
"""Draws a module's faces into one web page, to look at them without the app: its own face, the standard pages, the Lightpad.

The face is live: drag a knob, tap a switch or a choice, and the artwork that follows it moves. What follows the sound (`view`)
is moved by a made-up wave and pulse, since the page makes no sound. `face.html?still` holds that still, for a picture.

    python modules/kit/face.py modules/<id> face.html

The app draws the real ones. Places, colours, artwork and words are the same; the fine drawing of a knob may differ.

A face that the module draws itself (`look.face.draw`) is drawn by the module's own code here too: the page builds it to WebAssembly
(page.c) and paints what it lists (list.js). The module plays a made-up input, or its phrase, without being heard, so what follows
the sound is what its render really writes. Drag what the face offers; the sliders under it turn the rows from outside.
`face.html?still` stops after 1.3 seconds (`?still=4`: after four), `?calm` asks for less motion. That needs clang with wasm-ld, or
`python -m pip install ziglang`; CC=... chooses.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
"""
import base64, html, json, math, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))

FONT = {'plain': 'system-ui,sans-serif', 'round': 'ui-rounded,"Arial Rounded MT Bold",Nunito,sans-serif', 'serif': 'Georgia,serif', 'mono': 'ui-monospace,Consolas,monospace',
        'wide': '"Archivo Expanded","Segoe UI",system-ui,sans-serif;font-stretch:expanded', 'narrow': '"Arial Narrow","Roboto Condensed",system-ui,sans-serif;font-stretch:condensed'}
MIME = {'.svg': 'image/svg+xml', '.png': 'image/png', '.jpg': 'image/jpeg'}


def wasm(folder, m):
    """The module and page.c as WebAssembly, for a face it draws itself: (the bytes, '') or (None, why not)."""
    src = os.path.join(folder, 'src', 'module.c')
    if not os.path.isfile(src): return None, 'the page builds only a module written in C (src/module.c) for a face it draws itself'
    cc = os.environ.get('CC', '').split()
    if not cc or not any(k in ' '.join(cc) for k in ('clang', 'zig')):
        cc = [shutil.which('clang')] if shutil.which('clang') else None
        if not cc:
            try:
                import ziglang  # noqa: F401
                cc = [sys.executable, '-m', 'ziglang', 'cc']
            except ImportError: cc = ['zig', 'cc'] if shutil.which('zig') else None
    if not cc: return None, 'to show a face that the module draws, the page needs clang with wasm-ld, or: python -m pip install ziglang'
    target = ['-target', 'wasm32-freestanding'] if 'zig' in ' '.join(cc) else ['--target=wasm32']
    f = lambda x: f'{float(x)!r}f'
    name = re.sub('[.-]', '_', m['id']); rows = m['rows']; face = m['look']['face']; ports = m.get('ports', [])
    count = lambda kind, way: sum(1 for q in ports if q.get('kind') == kind and q.get('dir') == way)
    ph = (m.get('phrase') or [dict(at=0, len=1, note=60, strike=0.8), dict(at=1, len=1, note=64, strike=0.6), dict(at=2, len=2, note=67, strike=0.8)]) if count('notes', 'in') else []
    gen = f'''/* written by face.py */
#define M agm_{name}
#define F agm_face_{name}
extern const agm_module M; extern const agm_face F;
#define FACE_HEIGHT {f(face["height"])}
enum {{ N_ROWS = {len(rows)}, N_PICTURES = {len(face["draw"].get("pictures", []))}, N_WORDS = {len(face["draw"].get("words", []))}, N_SOUND_IN = {count("sound", "in")}, N_NOTES_IN = {count("notes", "in")}, N_PHRASE = {len(ph)} }};
static const float ROW_LO[] = {{ {", ".join(f(r["min"]) for r in rows)}, 0 }}, ROW_HI[] = {{ {", ".join(f(r["max"]) for r in rows)}, 0 }}, ROW_DEF[] = {{ {", ".join(f(r["def"]) for r in rows)}, 0 }};
static const int ROW_STEPS[] = {{ {", ".join(str(int(r["unit"] in ("bool", "enum", "count"))) for r in rows)}, 0 }};
static const struct {{ float at, len; int note; float strike, press, slide; }} PHRASE[] = {{ {" ".join(f"{{ {f(q['at'])}, {f(q['len'])}, {int(q['note'])}, {f(q['strike'])}, {f(q.get('press', 0))}, {f(q.get('slide', 0))} }}," for q in ph)} {{ 0, 0, 0, 0, 0, 0 }} }};
'''
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, 'page_gen.h'), 'w', encoding='utf-8') as h: h.write(gen)
        flags = target + ['-std=c11', '-O2', '-ffp-contract=off', '-ffreestanding', '-fno-math-errno', '-w', '-isystem', os.path.join(HERE, 'wasm'), '-I', os.path.dirname(HERE)]
        mo, po, out = (os.path.join(tmp, n) for n in ('m.o', 'p.o', 'face.wasm'))
        for cmd in (cc + flags + ['-fbuiltin', '-c', src, '-o', mo],                       # (what the processor can do itself, it does)
                    cc + flags + ['-I', tmp, '-I', HERE, '-c', os.path.join(HERE, 'page.c'), '-o', po],
                    cc + target + ['-nostdlib', '-Wl,--no-entry', '-Wl,--import-undefined', '-Wl,--strip-all', '-Wl,-z,stack-size=262144', mo, po, '-o', out]):
            try: r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
            except OSError as e: return None, f'{cmd[0]} does not run here ({e})'
            if r.returncode: return None, 'the module could not be built for the page:\n' + r.stdout.strip()[-1500:]
        with open(out, 'rb') as h: return h.read(), ''


def main(folder, out):
    with open(os.path.join(folder, 'module.json'), encoding='utf-8') as f: m = json.load(f)
    rows = {r['key']: r for r in m['rows']}; look = m.get('look') or {}
    c = look.get('colors') or dict(back='#15171c', panel='#20242c', ink='#f2f4f8', accent='#62b0ff', glow='#bfe0ff')
    esc = html.escape

    def data(name):
        with open(os.path.join(folder, name), 'rb') as f: return f'data:{MIME[os.path.splitext(name)[1]]};base64,{base64.b64encode(f.read()).decode()}'
    def travel(r):
        lo, v, hi = r['min'], r['def'], r['max']
        return math.log(v / lo) / math.log(hi / lo) if r.get('curve') == 'log' else (v - lo) / (hi - lo)
    def words(x, y, t, size, anchor='middle', color=None): return f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" fill="{color or c["ink"]}">{esc(str(t))}</text>'
    def control(it, x, y, w, h):
        kind, k = it['as'], it.get('row'); r = rows.get(k, {}); style = it.get('style', look.get('knob', 'arc'))
        if kind == 'knob':
            if style == 'none': return ''
            R = min(w, h - 26) / 2 - 6; cx, cy = x + w / 2, y + R + 6; a = math.radians(135 + 270 * travel(r)); px, py = cx + R * math.cos(a), cy + R * math.sin(a)
            s = lambda rad, ang: (cx + rad * math.cos(math.radians(ang)), cy + rad * math.sin(math.radians(ang)))
            (ax, ay), (bx, by) = s(R, 135), s(R, 45); big = int(270 * travel(r) > 180)
            if style == 'bar': body = f'<rect x="{x + 6}" y="{cy - 8}" width="{w - 12}" height="16" rx="8" fill="{c["panel"]}"/><rect x="{x + 6}" y="{cy - 8}" width="{(w - 12) * travel(r)}" height="16" rx="8" fill="{c["accent"]}"/>'
            else:
                body = f'<path d="M{ax} {ay} A{R} {R} 0 1 1 {bx} {by}" fill="none" stroke="{c["panel"]}" stroke-width="8" stroke-linecap="round"/><path d="M{ax} {ay} A{R} {R} 0 {big} 1 {px} {py}" fill="none" stroke="{c["accent"]}" stroke-width="8" stroke-linecap="round"/>'
                if style in ('cap', 'dot'): body += f'<circle cx="{cx}" cy="{cy}" r="{R - 12}" fill="{c["panel"]}" stroke="{c["ink"]}" stroke-opacity=".25"/>'
                q = R - 22 if style == 'dot' else R - 14
                body += f'<circle cx="{cx + q * math.cos(a)}" cy="{cy + q * math.sin(a)}" r="5" fill="{c["glow"]}"/>'
            return body + words(cx, y + h - 6, r.get('name', k), 18)
        if kind in ('switch', 'choice'):
            t = r.get('name', k) if kind == 'switch' else r['choices'][int(r['def'])]
            return f'<rect x="{x}" y="{y}" width="{w}" height="{h - 24}" rx="12" fill="{c["accent"] if kind == "switch" and r["def"] else c["panel"]}" stroke="{c["accent"]}"/>' + words(x + w / 2, y + (h - 24) / 2 + 6, t, 18) + (words(x + w / 2, y + h - 6, r.get('name', k), 16) if kind == 'choice' else '')
        if kind == 'field': return '' if it.get('style') == 'none' else f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="14" fill="{c["panel"]}" stroke="{c["accent"]}"/>' + words(x + w / 2, y + h - 10, f'{rows[it["x_row"]]["name"]} / {rows[it["y_row"]]["name"]}', 18)
        rs = it['rows']; q = w / len(rs)          # envelope, steps: bars
        return ''.join(f'<rect x="{x + i * q + 3}" y="{y}" width="{q - 6}" height="{h - 24}" rx="5" fill="{c["panel"]}"/><rect x="{x + i * q + 3}" y="{y + (h - 24) * (1 - travel(rows[k]))}" width="{q - 6}" height="{(h - 24) * travel(rows[k])}" rx="5" fill="{c["accent"]}"/>' for i, k in enumerate(rs)) + words(x + w / 2, y + h - 6, kind, 16)

    def svg(w, h, body): return f'<svg viewBox="0 0 {w} {h}" xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"><rect width="{w}" height="{h}" fill="{c["back"]}"/>{body}</svg>'
    parts = []; face = look.get('face'); why = ''
    if face and 'draw' in face:                   # it draws itself: its own code, as WebAssembly, and list.js to paint what it lists
        code, why = wasm(folder, m); d = face['draw']
        if code:
            say = dict(wasm=base64.b64encode(code).decode(), rows=m['rows'], pictures=[data(n) for n in d.get('pictures', [])], words=d.get('words', []), colors=c,
                       font=FONT[look.get('letters', 'plain')].split(';')[0], height=face['height'], art=data(face['art']) if 'art' in face else None)
            with open(os.path.join(HERE, 'list.js'), encoding='utf-8') as f: js = f.read()
            parts.append(('Its own face, drawn by the module', f'<canvas id="face" style="aspect-ratio:1000/{face["height"]}"></canvas><p id="said"></p><div id="rows"></div><script>const P = {json.dumps(say).replace("</", "<" + chr(92) + "/")};\n{js}</script>'))
        else: parts.append(('Its own face, drawn by the module', f'<p>{esc(why)}</p>'))
    elif face:
        files = {it['file']: data(it['file']) for it in face['items'] if it['as'] == 'picture'}
        if 'art' in face: files[face['art']] = data(face['art'])
        say = dict(face=face, rows=rows, colors=c, knob=look.get('knob', 'arc'), letters=look.get('letters', 'plain'), fonts={k: v.split(';')[0] for k, v in FONT.items()}, files=files)
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'face.js'), encoding='utf-8') as f: js = f.read()
        parts.append(('Its own face', f'<div id="face"></div><script>const M = {json.dumps(say).replace("</", "<" + chr(92) + "/")};\n{js}</script>'))
    for pg in m['faces']['panel']:
        b, y = '', 10
        for sec in pg['sections']:
            b += words(20, y + 24, sec.get('name', ''), 20, 'start'); y += 40; x = 20
            for it in sec['items']:
                w = 110 if it['as'] in ('knob', 'switch', 'choice') else 60 + 44 * len(it['rows']); w = min(w, 960)
                if x + w > 980: x = 20; y += 130
                b += control(it, x, y, w, 120); x += w + 20
            y += 140
        parts.append((f'Standard page: {pg["name"]}', svg(1000, y, b)))
    pad = m['faces']['lightpad']; b = ''
    if pad['as'] == 'field': b = f'<rect x="10" y="10" width="480" height="480" rx="20" fill="{c["panel"]}"/>' + words(250, 470, rows[pad['x']]['name'] + ' →', 24) + words(40, 250, '↑ ' + rows[pad['y']]['name'], 24, 'start')
    else:
        for i, q in enumerate(pad['squares']):
            x, y = 10 + i % 5 * 98, 10 + i // 5 * 98
            b += f'<rect x="{x}" y="{y}" width="88" height="88" rx="10" fill="{c["panel"] if q is None or q["as"] != "note" else c["accent"]}" fill-opacity="{0.35 if q is None else 1}"/>'
            if q: b += words(x + 44, y + 50, q.get('name') or rows[q['row']]['name'], 15)
    parts.append(('Lightpad', svg(500, 500, b)))
    page = ''.join(f'<h2>{esc(t)}</h2><div class="{"pad" if t == "Lightpad" else ""}">{s}</div>' for t, s in parts)
    with open(out, 'w', encoding='utf-8') as f:
        f.write(f'<!doctype html><meta charset="utf-8"><title>{esc(m["name"])}</title><style>body{{background:#0b0c0f;color:#ddd;font:16px {FONT[look.get("letters", "plain")]};max-width:1000px;margin:24px auto;padding:0 16px}}svg,canvas{{width:100%;border-radius:16px;font-family:inherit;display:block}}canvas{{touch-action:none;user-select:none}}#said{{font-size:13px;opacity:.7}}#rows{{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));gap:6px 24px;font-size:14px}}#rows label{{display:grid;grid-template-columns:90px 1fr 70px;gap:8px;align-items:center}}.pad{{max-width:420px}}h2{{font-size:16px;opacity:.7}}</style><h1>{esc(m["name"])}</h1><p>{esc(m["about"])}</p>{page}')
    print('wrote', out)
    if why: sys.exit('face.py: ' + why)


if __name__ == '__main__':
    if len(sys.argv) != 3: sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
