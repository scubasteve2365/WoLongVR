# gh_score.py <evidence dir>: scores the paired pictures of gh_h1.sh. For each B edge value and spin direction (r, l):
# share of pixels off by more than 24 (any channel) against the real right eye, character box (centre 30 % x lower 55 %)
# and whole picture, A and B. Writes zoomed crops of the box (real / A / B / A error / B error) per frame and the viz frames.
import sys, glob, os, re, numpy as np
from PIL import Image

E = sys.argv[1]


def load(P, n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8)
    raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)


def box(h, w):
    return (slice(int(h * .40), int(h * .95)), slice(int(w * .35), int(w * .65)))


rows = {}
for t in sorted(glob.glob(os.path.join(E, '*_rebuilt.txt'))):
    P = t[:-12]; name = os.path.basename(P)
    m = re.match(r'(e\d+|viz)([rl])_(\d)', name)
    if not m or not all(os.path.exists(P + n + '.txt') for n in ('_rebuilt', '_rebuiltB', '_real')): continue
    a, b, r = load(P, '_rebuilt'), load(P, '_rebuiltB'), load(P, '_real')
    h, w = r.shape[:2]; s = box(h, w)
    ea, eb = np.abs(a - r).max(2) > 24, np.abs(b - r).max(2) > 24
    if m.group(1) != 'viz':
        rows.setdefault((m.group(1), m.group(2)), []).append((ea[s].mean() * 100, eb[s].mean() * 100, ea.mean() * 100, eb.mean() * 100))
    def c(x): return Image.fromarray(np.clip(x[s], 0, 255).astype(np.uint8))
    def em(e): return Image.fromarray((e[s] * 255).astype(np.uint8)).convert('RGB')
    tiles = [c(r), c(a), c(b), em(ea), em(eb)] if m.group(1) != 'viz' else [c(r), c(a), c(b)]
    W, H = tiles[0].size; sheet = Image.new('RGB', (W * len(tiles), H))
    for i, im in enumerate(tiles): sheet.paste(im, (i * W, 0))
    sheet.thumbnail((W * len(tiles) // 2, H // 2)); sheet.save(P + '_sheet.jpg', quality=88)
print('| B edge | spin | box A | box B | box B-A | whole A | whole B | whole B-A | frames |')
print('|---|---|---|---|---|---|---|---|---|')
for (v, d), o in sorted(rows.items()):
    o = np.array(o)
    print('| %s | %s | %.2f | %.2f | %+.2f | %.2f | %.2f | %+.2f | %d |' % (v[1:], 'right' if d == 'r' else 'left', o[:, 0].mean(), o[:, 1].mean(),
          (o[:, 1] - o[:, 0]).mean(), o[:, 2].mean(), o[:, 3].mean(), (o[:, 3] - o[:, 2]).mean(), len(o)))
for f in sorted(glob.glob(os.path.join(E, 'viz*_rebuiltB.txt'))):
    P = f[:-13]; b = load(P, '_rebuiltB'); h, w = b.shape[:2]
    for nm, sl in (('box', box(h, w)), ('whole', (slice(None), slice(None)))):
        x = b[sl].reshape(-1, 3)
        def share(c): return (np.abs(x - np.array(c)).max(1) < 40).mean() * 100
        print('%s %s: own %.1f%% sky-own %.1f%% drawn %.1f%% sky-drawn %.1f%% fill(blue) %.2f%% last(magenta) %.2f%%' % (os.path.basename(P), nm,
              share((0, 204, 0)), share((0, 102, 0)), share((255, 0, 0)), share((128, 0, 0)), share((0, 0, 255)), share((255, 0, 255))))
