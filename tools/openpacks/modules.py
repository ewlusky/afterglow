"""modules - a library's effects, effect chains, touch curves and modulators, as the apps read them: glowmodules.txt, one
line a thing, its parts parted by tabs. (library.py writes it; tropic.h, tropic_with_module, says what each does to a sound.)
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

  module  ID  effect|chain|curve|modulator  NAME     what follows is this one's, up to the next
  route   0..2                                       a chain's: one after another, or two ways side by side
  slot    1..12  TYPE  0|1                           an effect (of a chain: in this place, and whether it is on)
  set     NAME  VALUE                                a number of that effect, or of the modulator, by today's name
  touch   STRIKE|GLIDE|PRESS|SLIDE                   what a curve is for
  node    X  Y  COEF                                 a point of a curve"""
import json, re

NEW = {'Bitcrusher Blend': 'Bitcrusher Dry / Wet', 'Chorus Wet': 'Chorus Dry / Wet', 'Chorus Width': 'Chorus Stereo Width', 'Compressor Mix': 'Compressor Dry / Wet',
       'Flanger Mix': 'Flanger Dry / Wet', 'Flanger Spread': 'Flanger Stereo Width', 'Phaser Mix': 'Phaser Dry / Wet', 'Noise Gate Mix': 'Noise Gate Dry / Wet',
       'Delay2 Mix': 'Model Delay Dry / Wet', 'Delay2 XFeedback': 'Model Delay Crossover', 'Distortion 2 Mix': 'Model Distortion Dry / Wet', 'Distortion Blend': 'Simple Distortion Dry / Wet',
       'Reverb Damping': 'Room Reverb Damping', 'Reverb Pre Delay': 'Room Reverb Delay', 'Reverb Size': 'Room Reverb Size', 'Reverb Wet': 'Room Reverb Dry / Wet', 'Reverb2 Mix': 'Big Reverb Dry / Wet'}
START = [('Granular Delay ', 'Grain Delay '), ('Delay2 ', 'Model Delay '), ('Distortion 2 ', 'Model Distortion '), ('Distortion ', 'Simple Distortion '), ('Reverb2 ', 'Big Reverb ')]
# what the first formats leave out when it is as they start it (2.0.6 and 2.0.7)
FIRST = {2: {'Simple Distortion Bite': 0, 'Simple Distortion Drive': .5, 'Simple Distortion Fuzz': .6, 'Simple Distortion Level': .2}, 4: {'Chorus Dry / Wet': .5},
         6: {'Model Delay Slew': 0, 'Model Delay Tone': .1, 'Model Delay Width': 0}, 8: {'Room Reverb Damping': .5, 'Room Reverb Delay': 0, 'Room Reverb Size': .5, 'Room Reverb Dry / Wet': .5},
         9: {'Big Reverb ' + n: .5 for n in ('Decay', 'Density', 'Damping Gain', 'Damping Frequency', 'Pre Delay', 'Early Gain', 'Late Gain', 'Stereo Width', 'Dry / Wet')}, 11: {'Compressor Dry / Wet': .5},
         12: {'Model Distortion Drive': .1, 'Model Distortion Input Gain': 1, 'Model Distortion Kind': 0, 'Model Distortion Dry / Wet': .5, 'Model Distortion Output Gain': .7}}

def today(name):
    if name in NEW: return NEW[name]
    if re.match(r'Delay (Left|Right) (Feedback|Wet)$', name): return 'Simple ' + name
    for old, new in START:
        if name.startswith(old): return new + name[len(old):]
    return name

def number(v):
    f = float(v)
    if not abs(f) < 1e9: raise ValueError(v)
    return ('%.9f' % f).rstrip('0').rstrip('.') if abs(f) >= 1e-9 else '0'

def many(x): return x if isinstance(x, list) else [x] if x else []
def clean(s): return re.sub(r'[\x00-\x1f\x7f]+', ' ', str(s)).strip()

def effect(d, slot, on, version):
    kind = int(d['@categoryId']); has = {today(p['@id']): number(p['@value']) for p in many(d.get('PARAM'))}
    if version in ('2.0.6', '2.0.7'): has = {**{k: number(v) for k, v in FIRST.get(kind, {}).items()}, **has}
    return ['slot\t%d\t%d\t%d' % (slot, kind, on)] + ['set\t%s\t%s' % (clean(k), v) for k, v in has.items()]

def nodes(d): return ['node\t%s\t%s\t%s' % (number(n['@x']), number(n['@y']), number(n.get('@coef') or 0)) for n in many((d.get('CURVE_STATE') or d).get('NODE'))]

def lines(i, j):
    """a module's lines; [] when it is of a kind nobody knows"""
    d, kind, name, version = j['data'], j['kind'], clean(j['name']), j['data'].get('@version')
    if kind == 'effect': return ['module\t%s\teffect\t%s' % (i, name)] + effect(d, 1, 1, version)
    if kind == 'effect_chain':
        out = ['module\t%s\tchain\t%s' % (i, name), 'route\t%d' % int(d.get('@routingKind') or 0)]
        for n in range(12):
            s = d.get('EFFECT_SLOT%d' % n)
            if s and int(s['@categoryId']): out += effect(s, n + 1, int(float(s.get('@enabled', 1)) > .5), version)
        return out
    if kind == 'curve':
        touch = next((t for w, t in (('glide', 'GLIDE'), ('press', 'PRESS'), ('slide', 'SLIDE'), ('mod-wheel', 'SLIDE')) if w in name.lower()), 'STRIKE')
        return ['module\t%s\tcurve\t%s' % (i, name), 'touch\t' + touch] + nodes(d)
    if kind == 'multimod': return ['module\t%s\tmodulator\t%s' % (i, name)] + ['set\t%s\t%s' % (clean(p['@id']), number(p['@value'])) for p in many(d.get('PARAM'))] + nodes(d)
    return []

def of_file(i, path):
    """the same for a module's .json file; [] when it is not one that is known"""
    try:
        with open(path, encoding='utf-8') as f: return lines(clean(i), json.load(f))
    except (KeyError, ValueError, TypeError, AttributeError): return []
