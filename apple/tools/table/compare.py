# Holds a Mac's picture of the app's card against the draft's own, two PNG of one size:
#   python3 apple/tools/table/compare.py MAC.png DRAFT.png OUT-FOLDER [rows left out at the top] [at the bottom]
# MAC.png: `screens.yml` by hand with the state `tablecard:12:whole` for the iPad; the picture is in the job's log
# between "@@SHOT atelier tablecard" and "@@END". DRAFT.png: `node apple/tools/table/shot.mjs DRAFT.png`.
# It says: sizes and colour profiles (a picture in another profile than sRGB is brought to sRGB first); how far pixels
# differ; how far they still differ when each may look one pixel to any side, so that a line one rasterizer draws a
# hair beside the other's is not a difference; and how bright each part of the card is in one against the other. It
# writes a picture of the differences, eight times as bright, and the worst places side by side. The rows left out (64
# and 64 unless said) are the clock at the top and the bar at the bottom, which only the Mac's picture has.
# It wants numpy and Pillow. No test runs it: HANDOFF.md has what the first comparison said, to read a later one by.
# SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).
import sys, io, os
import numpy as np
from PIL import Image, ImageCms

def load(path):
    im = Image.open(path)
    icc = im.info.get('icc_profile')
    name = 'none'
    if icc:
        prof = ImageCms.ImageCmsProfile(io.BytesIO(icc))
        name = ImageCms.getProfileDescription(prof).strip()
        if 'sRGB' not in name:
            im = ImageCms.profileToProfile(im.convert('RGB'), prof, ImageCms.createProfile('sRGB'), outputMode='RGB')
    return np.asarray(im.convert('RGB')).astype(np.int16), name, im.size

def near(a, b):
    # for each pixel of a, the least difference to b's pixels at most one away
    h, w, _ = a.shape
    pad = np.pad(b, ((1, 1), (1, 1), (0, 0)), mode='edge')
    best = np.full((h, w), 255, dtype=np.int16)
    for dy in range(3):
        for dx in range(3):
            d = np.abs(a - pad[dy:dy + h, dx:dx + w]).max(axis=2)
            best = np.minimum(best, d)
    return best

mac, mp, ms = load(sys.argv[1]); draft, dp, ds = load(sys.argv[2]); out = sys.argv[3]
top = int(sys.argv[4]) if len(sys.argv) > 4 else 64; bottom = int(sys.argv[5]) if len(sys.argv) > 5 else 64
os.makedirs(out, exist_ok=True)
print('mac', ms, 'profile:', mp, '| draft', ds, 'profile:', dp)
if ms != ds: sys.exit('the two pictures are not of one size')
A = mac[top:mac.shape[0] - bottom]; B = draft[top:draft.shape[0] - bottom]
d = np.abs(A - B).max(axis=2)
print('pixels held against each other: %d x %d (left out: %d at the top, %d at the bottom)' % (A.shape[1], A.shape[0], top, bottom))
print('the same to the last step: %.2f%%; within 2: %.2f%%; within 8: %.2f%%' % (100 * (d == 0).mean(), 100 * (d <= 2).mean(), 100 * (d <= 8).mean()))
print('differ by more than 8: %.3f%%; more than 16: %.3f%%; more than 32: %.4f%%; more than 64: %.4f%%; the most: %d' % (100 * (d > 8).mean(), 100 * (d > 16).mean(), 100 * (d > 32).mean(), 100 * (d > 64).mean(), d.max()))
lit = (np.maximum(A, B).max(axis=2) > 24)
print('lit pixels (brighter than the ground in either): %.1f%% of the card; among them within 2: %.2f%%, within 8: %.2f%%, mean difference %.2f' % (100 * lit.mean(), 100 * (d[lit] <= 2).mean(), 100 * (d[lit] <= 8).mean(), d[lit].mean()))
n = np.maximum(near(A, B), near(B, A))
print('when a pixel may look one to any side: more than 8: %.4f%%; more than 16: %.4f%%; more than 32: %.5f%%; the most: %d' % (100 * (n > 8).mean(), 100 * (n > 16).mean(), 100 * (n > 32).mean(), n.max()))
# how bright each part is: the card in 6 across and 12 down
rows, cols = 12, 6; H, W = d.shape; ratios = []
for r in range(rows):
    for c in range(cols):
        ys, xs = slice(r * H // rows, (r + 1) * H // rows), slice(c * W // cols, (c + 1) * W // cols)
        a, b = A[ys, xs].astype(np.float64).sum(axis=(0, 1)), B[ys, xs].astype(np.float64).sum(axis=(0, 1))
        ratios.append(a / np.maximum(b, 1))
ratios = np.array(ratios)
print('light in each of 72 parts, the Mac\'s over the draft\'s: red %.4f to %.4f, green %.4f to %.4f, blue %.4f to %.4f' % (ratios[:, 0].min(), ratios[:, 0].max(), ratios[:, 1].min(), ratios[:, 1].max(), ratios[:, 2].min(), ratios[:, 2].max()))
print('all the light: red %.5f green %.5f blue %.5f' % tuple(A.astype(np.float64).sum(axis=(0, 1)) / B.astype(np.float64).sum(axis=(0, 1))))
s = (A - B).astype(np.float64)
print('mean of Mac minus draft where lit: red %+.3f green %+.3f blue %+.3f' % tuple(s[lit].mean(axis=0)))
# a picture of the differences (times 8), and the worst places side by side
Image.fromarray(np.clip(d * 8, 0, 255).astype(np.uint8)).save(os.path.join(out, 'differences-x8.png'))
Image.fromarray(np.clip(n * 8, 0, 255).astype(np.uint8)).save(os.path.join(out, 'differences-one-aside-x8.png'))
k = 160; worst = []
blocks = n[:H // k * k, :W // k * k].reshape(H // k, k, W // k, k).astype(np.float64)
score = (blocks > 16).sum(axis=(1, 3))
for idx in np.argsort(score.ravel())[::-1][:3]:
    r, c = divmod(int(idx), W // k)
    if score[r, c] == 0: break
    y, x = r * k, c * k
    pair = np.concatenate([A[y:y + k, x:x + k], np.full((k, 6, 3), 255, dtype=np.int16), B[y:y + k, x:x + k]], axis=1).astype(np.uint8)
    name = 'worst-%d-at-%d-%d.png' % (len(worst) + 1, x, y + top)
    Image.fromarray(pair).resize((pair.shape[1] * 3, pair.shape[0] * 3), Image.NEAREST).save(os.path.join(out, name))
    worst.append((name, int(score[r, c])))
print('worst places (Mac left, draft right, three times as large):', worst)
