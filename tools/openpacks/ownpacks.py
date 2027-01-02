#!/usr/bin/env python3
r"""ownpacks - packs of one's own out of a library's zips: a few picked sounds each, a picture, and a glowpack.json that says what
is in it (tools/openpacks/README.md, "Packs of one's own").
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

  python3 ownpacks.py ROSTER PACKS ZIPS OUT [--covers FOLDER] [--shapes FILE] [--only ID ...]
  python3 ownpacks.py ROSTER PACKS ZIPS --check       what would go where, and what is wrong: nothing is written

ROSTER  a .csv of the picked sounds: zip, name (or id, as the app's reader gives it), pack, category, engine, tags, memory_mb, load; and
        shown, the name it gets in its pack where that is another. A pack's sounds stand in the order of their lines.
PACKS   a .csv of the packs: id, name, line, version, colour1, colour2, cover (a picture's file name)
ZIPS    the folder of the library's zips (library.py, openpacks.py)

OUT gets a zip a pack, and one for each zip of the library that has sample sets which several packs play (kind "samples"): a set lies
in one place only. Samples are copied as they are. What it reads and writes is a person's own: it never goes into a repository, a build
or a release."""
import argparse, collections, csv, json, os, re, struct, sys, zipfile
from xml.sax.saxutils import quoteattr
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import openpacks as op

FORMAT = 1
KINDS = ('Bass', 'Leads', 'Pads', 'Keys', 'Plucks', 'Strings', 'Brass', 'Winds', 'Voices', 'Mallets', 'World', 'Textures', 'Drums')
SYNTHS = ('.strobe2', '.cypher2')

def rows(path):
    with open(path, encoding='utf-8-sig', newline='') as f: return [{(k or '').strip().lower(): (v or '').strip() for k, v in r.items() if isinstance(v, str)} for r in csv.DictReader(f)]
def slug(s): return re.sub(r'[^a-z0-9]+', '-', s.lower()).strip('-')[:40].strip('-')
def clean(s): return re.sub(r'[\\/:*?"<>|]', '_', s).strip(' .') or 'x'

def picture(b):
    """(width, height) of a JPEG, or None"""
    if b[:2] != b'\xff\xd8': return None
    at = 2
    while at + 9 < len(b):
        if b[at] != 0xFF: return None
        m, n = b[at + 1], struct.unpack('>H', b[at + 2:at + 4])[0]
        if 0xC0 <= m <= 0xCF and m not in (0xC4, 0xC8, 0xCC): h, w = struct.unpack('>HH', b[at + 5:at + 9]); return w, h
        at += 2 + n
    return None

class Library:
    """what the zips hold: presets by their names, sets and wavetables by their ids, plain sounds and kits by their names"""
    def __init__(self, folder):
        self.zips, self.presets, self.loose, self.kits, self.sets, self.tables, self.called = {}, {}, {}, {}, {}, {}, {}
        for f in sorted(os.listdir(folder)):
            if not f.lower().endswith('.zip'): continue
            z = self.zips[f] = zipfile.ZipFile(os.path.join(folder, f)); names = z.namelist(); key = f.lower()
            for n in names:
                low = n.lower()
                if low.endswith('.manifest'):
                    top = n.rsplit('/', 1)[0] + '/' if '/' in n else ''; seen = collections.Counter()
                    for tag in re.findall(r'<Preset\b[^>]*>', z.read(n).decode('utf-8-sig', 'replace')):
                        a = op.attrs(tag); p = top + a.get('path', '').replace('\\', '/')
                        if p not in z.NameToInfo or (key, p) in seen: continue
                        seen[key, p] += 1; self.presets.setdefault((key, op.flat(a.get('name', ''))), []).append((f, p, a.get('engine', '')))
                elif low.endswith(SYNTHS): self.presets.setdefault((key, op.flat(os.path.basename(n)[:-8])), []).append((f, n, 'Strobe2' if low.endswith('2') and 'strobe' in low else 'Cypher2'))
                elif low.endswith('.sfz'): self.loose.setdefault((key, op.flat(os.path.basename(n)[:-4])), (f, n))
                elif low.endswith('renders.json'):
                    j = json.loads(z.read(n).decode('utf-8-sig')); top = n.rsplit('/', 1)[0] + '/' if '/' in n else ''
                    for k, v in (j.items() if isinstance(j, dict) else enumerate(j)):
                        k = str(k); self.kits[key, op.flat(re.sub(r'^NOISE\s+', '', k).split(' / ')[-1])] = (f, top + (v.get('folder') or k) + '/', v)
            for n, to in (('glowsets.txt', self.sets), ('glowtables.txt', self.tables)):
                if n in names:
                    for l in z.read(n).decode().splitlines():
                        i, _, p = l.partition(' ')
                        if p in z.NameToInfo: to.setdefault(i.lower(), (f, p))

    def find(self, zip, name, engine):
        """('preset' | 'samples' | 'kit', where it is), or None. A reader calls the second sound of one name NAME 2."""
        key = zip.lower() if zip.lower().endswith('.zip') else zip.lower() + '.zip'; kit = engine.lower() == 'kit'
        m = re.fullmatch(r'(.*\S)\s+(\d+)', name)
        for n, k in ((name, 0),) + (((m[1], int(m[2]) - 1),) if m else ()):
            if kit and (key, op.flat(n)) in self.kits: return 'kit', self.kits[key, op.flat(n)]
            if engine.lower() == 'samples' and (key, op.flat(n)) in self.loose: return 'samples', self.loose[key, op.flat(n)]
            if len(self.presets.get((key, op.flat(n)), ())) > k: return 'preset', self.presets[key, op.flat(n)][k]
            if (key, op.flat(n)) in self.loose: return 'samples', self.loose[key, op.flat(n)]
        return None
    def read(self, at): return self.zips[at[0]].read(at[1])
    def plays(self, at):
        """the ids of the sets and of the wavetables a preset plays"""
        if at[1].lower().endswith(SYNTHS): return [], []
        text = self.read(at).decode('utf-8-sig', 'replace'); old = {op.spelled(w): w for w in op.old_waves(text)}; self.called.update(old)
        return list(dict.fromkeys(i.lower() for i, _ in op.asks(text)[1] if i)), list(dict.fromkeys(op.waves(text) + list(old)))
    def files(self, at):
        """a set's files: its .sfz and every sample that one names, beside it"""
        z = self.zips[at[0]]; top = at[1].rsplit('/', 1)[0] + '/' if '/' in at[1] else ''; out = [at[1]]
        for s in re.findall(r'\bsample=(.+?)(?=\s+[a-z_0-9]+=|\s*$)', z.read(at[1]).decode('utf-8', 'replace'), re.M):
            n = top + s.strip().replace('\\', '/')
            if n in z.NameToInfo and n not in out: out.append(n)
        return out
    def size(self, f, names): return sum(self.zips[f].getinfo(n).file_size for n in names)

def plan(lib, roster, packs, say):
    """{pack id: {..., sounds [(row, name, kind, where, sets, tables)], own, needs}}, {shared id: {name, sets, tables}}"""
    P = collections.OrderedDict()
    for r in packs:
        i = r.get('id', '')
        if not re.fullmatch('[a-z0-9][a-z0-9-]{0,39}', i): say('pack %r: an id is small letters, digits and -' % i); continue
        if i in P: say('pack %s is there twice' % i); continue
        if not r.get('name'): say('pack %s has no name' % i)
        for k, most in (('name', 24), ('line', 60)):
            if len(r.get(k, '')) > most: say('pack %s: its %s is longer than %d characters' % (i, k, most))
        if not all(re.fullmatch('#[0-9A-Fa-f]{6}', r.get(k, '')) for k in ('colour1', 'colour2')): say('pack %s: its colours are not two of #RRGGBB' % i)
        P[i] = dict(row=r, id=i, sounds=[], names=set())
    users, tables = collections.defaultdict(set), collections.defaultdict(set)
    for r in roster:
        p = P.get(r.get('pack', '')); name = r.get('name') or r.get('id', '').rsplit('/', 1)[-1]; who = '%s: %s' % (r.get('zip'), name)
        if not p:
            if r.get('pack'): say('%s: no pack %s' % (who, r['pack']))
            continue
        kind = next((k for k in KINDS if k.lower() == r.get('category', '').lower()), None)
        if not kind: say('%s: no category %r' % (who, r.get('category'))); continue
        at = lib.find(r.get('zip', ''), name, r.get('engine', ''))
        if not at: say(who + ': it is not in that zip'); continue
        shown = r.get('shown') or name
        if op.flat(shown) in p['names']: say('%s: pack %s has a sound of that name' % (who, p['id'])); continue
        sets, waves = lib.plays(at[1]) if at[0] == 'preset' else ([], [])
        lost = [i for i in sets if i not in lib.sets] + [i for i in waves if i not in lib.tables]
        if lost:
            own = [lib.called[i] for i in lost if i in lib.called]
            say('%s: left out, nobody has %d of what it plays' % (who, len(lost)) + (' (%s: a wave of the synth\'s own. Put the library\'s Built-in Waves.zip beside its zips)' % ', '.join(own) if own else '')); continue
        p['names'].add(op.flat(shown)); p['sounds'].append((r, shown, kind, at, sets, waves))
        for i in sets: users[lib.sets[i]].add(p['id'])
        for i in waves: tables[lib.tables[i]].add(p['id'])
    S = collections.OrderedDict()
    for p in P.values():
        p['own'] = collections.OrderedDict(); p['tabs'] = collections.OrderedDict(); p['needs'] = []
        for _, _, _, _, sets, waves in p['sounds']:
            for ids, home, who, mine in ((sets, lib.sets, users, 'own'), (waves, lib.tables, tables, 'tabs')):
                for i in ids:
                    at = home[i]; to = p
                    if len(who[at]) > 1:
                        k = ('shared-' + slug(at[0][:-4]))[:40].strip('-'); to = S.setdefault(k, dict(id=k, name=at[0][:-4], own=collections.OrderedDict(), tabs=collections.OrderedDict()))
                        if k not in p['needs']: p['needs'].append(k)
                    to[mine].setdefault(at, set()).add(i)
        if not p['sounds']: say('pack %s has no sounds' % p['id'])
    return P, S

def write(lib, path, p, cover, shapes={}):
    part = path + '.part'; used = set()
    def place(top, name, end=''):
        """a path under `top` that nothing has yet: NAME, or NAME 2"""
        name = clean(name); q, i = name, 1
        while (top + q + end).lower() in used: i += 1; q = '%s %d' % (name, i)
        used.add((top + q + end).lower()); return top + q + end
    with zipfile.ZipFile(part, 'w', allowZip64=True) as z:
        def put(arc, data, stored=False):
            i = zipfile.ZipInfo(arc, (1980, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; z.writestr(i, data)
        sounds = p.get('sounds', []); r = p.get('row', {}); i = p['id']
        say = collections.OrderedDict(glowpack=FORMAT, id=i, name=r.get('name') or p.get('name', i), line=r.get('line', ''), version=int(r.get('version') or 1), kind='sounds' if sounds else 'samples')
        if sounds: say['colours'] = [r.get('colour1') or '#F2E8D5', r.get('colour2') or '#8A7F70']
        if cover: say['cover'] = 'cover.jpg'
        say['needs'] = p.get('needs', []); say['sounds'] = []
        for row, name, kind, at, _, _ in sounds:
            s = collections.OrderedDict(id='%s/%s' % (i, name), name=name, category=kind, engine=row.get('engine') or 'Samples', tags=[t.strip() for t in row.get('tags', '').split(';') if t.strip()])
            for k in ('memory_mb', 'load'):
                try: s[k] = float(row[k])
                except (KeyError, ValueError): pass
            if s['id'] in shapes: s['shape'] = shapes[s['id']]
            say['sounds'].append(s)
        put('glowpack.json', json.dumps(say, ensure_ascii=False, indent=None if shapes else 1).encode(), True)
        if cover: put('cover.jpg', cover, True)
        presets = [x for x in sounds if x[3][0] == 'preset']; lines = []
        for n, (_, name, _, at, _, _) in enumerate(presets):
            f, src, engine = at[1]; to = 'Presets/%03d%s' % (n + 1, os.path.splitext(src)[1]); put('%s/%s' % (i, to), lib.read(at[1]))
            lines.append('<Preset engine=%s name=%s path=%s/>' % (quoteattr(engine), quoteattr(name), quoteattr(to)))
        if presets: put('%s/%s.manifest' % (i, i), '<?xml version="1.0" encoding="UTF-8"?>\n\n<SoundPack name=%s>\n%s\n</SoundPack>\n' % (quoteattr(i), '\n'.join(lines)))
        def copy(at, top, name):
            """a set into a folder of its own; its .sfz's place"""
            src = lib.zips[at[0]]; base = at[1].rsplit('/', 1)[0] + '/' if '/' in at[1] else ''; out = place(top, name) + '/'; to = out + clean(name) + '.sfz'
            put(to, src.read(at[1]))
            for n in lib.files(at)[1:]:
                with src.open(n) as g: put(out + n[len(base):], g.read(), True)
            return to
        # (what its presets play lies under the manifest: a reader does not list it as sounds of its own)
        under = i + '/Sounds/' if sounds else 'Sounds/'; ids, tabs = {}, {}
        for at, all in p['own'].items():
            to = copy(at, under, os.path.basename(at[1])[:-4])
            for k in all: ids[k] = to
        for at, all in p['tabs'].items():
            n, end = os.path.splitext(os.path.basename(at[1])); to = place((i + '/' if sounds else '') + 'Wavetables/', n, end); put(to, lib.read(at), True)
            for k in all: tabs[k] = to
        for _, name, _, at, _, _ in sounds:
            if at[0] == 'samples': copy(at[1], 'Sounds/', name)
        kits = [x for x in sounds if x[3][0] == 'kit']; listed = {}
        for _, name, _, (_, (f, top, v)), _, _ in kits:
            d = clean(name); listed[name] = {**v, 'folder': d}
            for pad in v.get('pads', []):
                n = top + pad.get('file', '')
                if n in lib.zips[f].NameToInfo and '%s/%s/%s' % (i, d, pad['file']) not in z.NameToInfo: put('%s/%s/%s' % (i, d, pad['file']), lib.zips[f].read(n), True)
        if listed: put(i + '/renders.json', json.dumps(listed, ensure_ascii=False, indent=1))
        for f, all in (('glowsets.txt', ids), ('glowtables.txt', tabs)):
            if all: put(f, ''.join('%s %s\n' % x for x in sorted(all.items())))
    os.replace(part, path)

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('roster'); ap.add_argument('packs'); ap.add_argument('zips'); ap.add_argument('out', nargs='?'); ap.add_argument('--covers'); ap.add_argument('--shapes'); ap.add_argument('--only', action='append'); ap.add_argument('--check', action='store_true')
    a = ap.parse_args(); wrong = []
    if not a.check and not a.out: ap.error('where to? (or --check)')
    shapes = json.load(open(a.shapes, encoding='utf-8')) if a.shapes else {}
    lib = Library(a.zips); P, S = plan(lib, rows(a.roster), rows(a.packs), wrong.append); covers = {}
    for p in P.values():
        f = p['row'].get('cover'); at = os.path.join(a.covers or os.path.dirname(os.path.abspath(a.packs)), f) if f else None
        b = open(at, 'rb').read() if at and os.path.exists(at) else None; how = picture(b) if b else None
        if not b: wrong.append('pack %s has no cover' % p['id'])
        elif how != (1024, 1024) or len(b) > 400 * 1024: wrong.append('pack %s: its cover is %s and %d KB; it should be a JPEG of 1024 x 1024, 400 KB at most' % (p['id'], '%d x %d' % how if how else 'no JPEG', len(b) // 1024))
        if how: covers[p['id']] = b
    for p in list(P.values()) + list(S.values()):
        n = sum(lib.size(at[0], lib.files(at)) for at in p['own']); print('%-32s %3d sounds, %3d sets of its own (%.0f MB), %2d wavetables%s' % (p['id'], len(p.get('sounds', [])), len(p['own']), n / 1e6, len(p['tabs']), ', needs ' + ', '.join(p['needs']) if p.get('needs') else ''))
    for x in wrong: print('  ' + x)
    if a.check: return
    os.makedirs(a.out, exist_ok=True)
    for p in list(P.values()) + list(S.values()):
        if a.only and p['id'] not in a.only or 'sounds' in p and not p['sounds']: continue
        path = os.path.join(a.out, clean(p['row']['name'] if 'row' in p and p['row'].get('name') else p['id']) + '.zip'); write(lib, path, p, covers.get(p['id']), shapes); print('%s: %.1f MB' % (os.path.basename(path), os.path.getsize(path) / 1e6), flush=True)

if __name__ == '__main__': main()
