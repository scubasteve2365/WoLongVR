"""gh_sky3_score.py <evidence dir> [--keep]: scores gh_sky3.sh. Sky crop (x 20-80 %, y 3-33 %) of each paired frame:
mean abs error against the real eye (0-255), and fine-detail energy (mean abs Laplacian of luminance) as a share of the
real eye's. A = sky fetch as now, B = nearest (s2/f2) or Catmull-Rom (s1/f1). Zoom sheet with contrast x8. Deletes raw."""
import sys, glob, os, numpy as np
from PIL import Image, ImageDraw

E = sys.argv[1]


def load(P, n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114


def hf(a):
    y = lum(a); return np.abs(4 * y[1:-1, 1:-1] - y[:-2, 1:-1] - y[2:, 1:-1] - y[1:-1, :-2] - y[1:-1, 2:]).mean()


print('| case | frames | error A | error B | B - A | detail A / real | detail B / real |')
print('|---|---|---|---|---|---|---|')
zoom = {}
for pre, lab in (('s0', 'head sway, B as before (bilinear)'), ('f0', 'fast spin, B as before (bilinear)'), ('s2', 'head sway, B nearest'), ('f2', 'fast spin, B nearest'), ('s1', 'head sway, B Catmull-Rom'),
                 ('f1', 'fast spin, B Catmull-Rom')):
    o = []
    for t in sorted(glob.glob(os.path.join(E, pre + '*_rebuilt.txt'))):
        P = t[:-12]
        if not all(os.path.exists(P + n + '.raw') for n in ('_rebuilt', '_rebuiltB', '_real')): continue
        a, b, r = load(P, '_rebuilt'), load(P, '_rebuiltB'), load(P, '_real'); h, w = r.shape[:2]
        c = (slice(int(h * .03), int(h * .33)), slice(int(w * .2), int(w * .8)))
        a, b, r = a[c], b[c], r[c]
        hr = hf(r)
        o.append((np.abs(a - r).mean(), np.abs(b - r).mean(), hf(a) / hr, hf(b) / hr))
        if pre not in zoom: zoom[pre] = (r, a, b)
    if o:
        o = np.array(o)
        print('| %s | %d | %.3f | %.3f | %+.3f (spread %.3f) | %.2f | %.2f |' % (lab, len(o), o[:, 0].mean(), o[:, 1].mean(),
              (o[:, 1] - o[:, 0]).mean(), (o[:, 1] - o[:, 0]).std(), o[:, 2].mean(), o[:, 3].mean()))
ims = []
for pre, (r, a, b) in zoom.items():
    for lab, x in (('real', r), ('A now', a), ('B ' + {'2': 'nearest', '1': 'Catmull-Rom', '0': 'bilinear'}[pre[1]], b)):
        h, w = x.shape[:2]; c = x[h // 3:h // 3 + 90, w // 2:w // 2 + 160]
        m = c.mean((0, 1)); c = np.clip((c - m) * 8 + 128, 0, 255).astype(np.uint8)
        im = Image.fromarray(c).resize((480, 270), Image.NEAREST)
        d = ImageDraw.Draw(im); d.rectangle([0, 0, 480, 20], fill=(0, 0, 0)); d.text((5, 4), '%s %s (contrast x8)' % (pre, lab), fill=(255, 255, 0))
        ims.append(im)
if ims:
    s = Image.new('RGB', (3 * 488, 278 * ((len(ims) + 2) // 3)), (40, 40, 40))
    for k, im in enumerate(ims): s.paste(im, ((k % 3) * 488, (k // 3) * 278))
    s.save(os.path.join(E, 'sky_paired_zoom.png')); print('sheet', os.path.join(E, 'sky_paired_zoom.png'))
if '--keep' not in sys.argv:
    n = 0
    for f in glob.glob(os.path.join(E, '*.raw')) + glob.glob(os.path.join(E, '*.bmp')): os.remove(f); n += 1
    print('raw deleted:', n)
