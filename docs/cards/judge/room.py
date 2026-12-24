#!/usr/bin/env python3
"""docs/cards/judge/room.py [--rate 44100] FILE.f32...: how soon a reverb's answer to one click is dense, and whether it stays so
(32-bit floats, one channel, 48 kHz unless --rate says otherwise).
The measure is the normalised echo density of Abel and Huang (AES 121, 2006): in a 40 ms window, the share of samples
further out than one standard deviation, over the share noise has (0.317). 1 is as smooth as noise, near 0 is separate
echoes, heard as grain on drums. "lowest" is over 20 to 200 ms: an answer can be dense at once and thin again.
With no file it checks itself on noise that dies away. Python only."""
import array, math, random, sys
FS = 48000
if sys.argv[1:2] == ["--rate"]: FS = int(sys.argv[2]); del sys.argv[1:3]
W = FS // 50
HANN = [0.5 - 0.5 * math.cos(math.pi * i / W) for i in range(2 * W + 1)]
NOISE = math.erfc(1 / math.sqrt(2))

def density(x, t):
    lo = max(0, t - W); s = x[lo:t + W + 1]; h = HANN[W - (t - lo):][:len(s)]
    var = sum(a * v * v for a, v in zip(h, s)) / sum(h); sd = math.sqrt(var)
    return sum(a for a, v in zip(h, s) if abs(v) > sd) / sum(h) / NOISE

def show(name, x):
    first = next(i for i, v in enumerate(x) if abs(v) > 1e-7); x = x[first:]
    left = e = 0.0; back = []
    for v in reversed(x): e += v * v; back.append(e)
    back.reverse()
    at = lambda db: next(i for i, v in enumerate(back) if v < e * 10 ** (db / 10))
    rt = (at(-25) - at(-5)) / FS * 3
    step = FS // 250; curve = [density(x, t) for t in range(0, FS // 2, step)]
    ms = lambda i: 1000 * i * step / FS
    hit = next((round(ms(i)) for i, v in enumerate(curve) if v >= 0.9), None); low = min(v for i, v in enumerate(curve) if 20 <= ms(i) <= 200)
    print('%-28s RT60 %5.2f s  density at 10/20/40/80/160 ms: %s  0.9 first at %s ms  lowest %.2f'
          % (name, rt, ' '.join('%.2f' % density(x, FS * m // 1000) for m in (10, 20, 40, 80, 160)), hit, low))

if len(sys.argv) > 1:
    for name in sys.argv[1:]:
        a = array.array('f'); a.frombytes(open(name, 'rb').read()); show(name.split('/')[-1], a.tolist())
else:
    r = random.Random(1); show('noise that dies away', [r.gauss(0, 1) * 10 ** (-3 * i / FS / 1.3) for i in range(2 * FS)])
