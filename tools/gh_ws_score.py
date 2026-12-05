"""gh_ws_score.py <evidence dir>: scores gh_ws.sh (ghost 74g7). Flip-books, tables; deletes .raw and .bmp after.
Flip-book: 8 consecutive shown frames of the LEFT eye, character box (x 35-65 %, y 40-95 % of the eye) at full size,
4 x 2, each labelled with frame, drawn / rebuilt. A half-size copy (_half.jpg) for quick looks.
Band edge energy: mean abs Laplacian of luminance in the side bands of the box (left and right quarter), where a
dotted silhouette beside the body shows up; rebuilt / drawn ratio. Body brightness: mean luminance and a 16-bin
histogram distance of the middle of the box, rebuilt vs drawn. Paired: share of pixels off by more than 24 against the
real eye on the same frame, whole box and side bands, world scale 1 vs 3."""
import sys, glob, os, re, numpy as np
from PIL import Image, ImageDraw

E = sys.argv[1]


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114
def lap(y): return np.abs(4 * y[1:-1, 1:-1] - y[:-2, 1:-1] - y[2:, 1:-1] - y[1:-1, :-2] - y[1:-1, 2:]).mean()
def bands(a): w = a.shape[1]; return a[:, :w // 4], a[:, 3 * w // 4:]
def mid(a): h, w = a.shape[:2]; return a[int(h * .1):int(h * .9), int(w * .3):int(w * .7)]


def frames(tag):
    y = os.path.join(E, tag + '_yaw.txt')
    if not os.path.exists(y): return []
    rows = [l.split() for l in open(y).read().splitlines() if l.strip()]
    out = []
    for i, r in enumerate(rows):
        reb = int(r[3]) if len(r) > 3 else -1
        for ei, en in ((0, 'L'), (1, 'R')):
            f = os.path.join(E, '%s_%02d_%s.bmp' % (tag, i, en))
            if os.path.exists(f): out.append((i, ei, f, reb == ei, r[0]))
    return out


def flipbook(tag):
    fr = [x for x in frames(tag) if x[1] == 0][:8]
    if len(fr) < 8: return None
    ims = []
    for i, e, f, reb, no in fr:
        im = Image.open(f).convert('RGB'); d = ImageDraw.Draw(im)
        txt = 'frame %d  slot %s  LEFT  %s' % (i, no, 'REBUILT' if reb else 'drawn')
        d.rectangle([0, 0, 520, 44], fill=(0, 0, 0)); d.text((10, 12), txt, fill=(255, 255, 0) if reb else (255, 255, 255))
        ims.append(im)
    W, H = ims[0].size; s = Image.new('RGB', (W * 4 + 24, H * 2 + 8), (40, 40, 40))
    for k, im in enumerate(ims): s.paste(im, ((k % 4) * (W + 8), (k // 4) * (H + 8)))
    p = os.path.join(E, 'flip_%s.jpg' % tag); s.save(p, quality=90)
    s.resize((s.width // 3, s.height // 3)).save(p[:-4] + '_small.jpg', quality=88)
    return p


groups = [('world scale 1, spin', ['w1r', 'w1l']), ('world scale 3, spin', ['w3r1', 'w3l1', 'w3r2', 'w3l2']),
          ('world scale 3, spin, Resolve2 (outline 18)', ['r2r', 'r2l']), ('world scale 3, spin + head sway and slide', ['hmr', 'hml']), ('world scale 3, standing, no spin', ['still'])]
print('## Real Rebuilt Stereo, standing still, character box, both eyes (rebuilt vs drawn frames)')
print('| case | frames reb / drawn | side-band edge rebuilt | drawn | ratio | body mean lum rebuilt | drawn | body histogram distance |')
print('|---|---|---|---|---|---|---|---|')
for name, tags in groups:
    g = {True: [], False: []}; hist = {True: np.zeros(16), False: np.zeros(16)}
    for t in tags:
        for i, e, f, reb, no in frames(t):
            a = np.asarray(Image.open(f).convert('RGB')).astype(np.float32); y = lum(a)
            l, r = bands(y); m = mid(y)
            g[reb].append(((lap(l) + lap(r)) / 2, m.mean()))
            hist[reb] += np.histogram(m, 16, (0, 256))[0]
    if not g[True] or not g[False]:
        print('| %s | missing | | | | | | |' % name); continue
    R, D = np.array(g[True]), np.array(g[False])
    hr, hd = hist[True] / hist[True].sum(), hist[False] / hist[False].sum()
    print('| %s | %d / %d | %.2f | %.2f | %.2f | %.1f | %.1f | %.3f |' % (name, len(R), len(D), R[:, 0].mean(), D[:, 0].mean(), R[:, 0].mean() / D[:, 0].mean(),
          R[:, 1].mean(), D[:, 1].mean(), 0.5 * np.abs(hr - hd).sum()))
for name, tags in groups:
    for t in tags[:2]:
        p = flipbook(t)
        if p: print('flip-book %s: %s' % (name, p))


def load(P, n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)


print('\n## Native lab paired (rebuilt from the other eye on the same frame, against the real eye), full-speed spin right')
print('| world scale | frames | box off > 24 % | side bands off > 24 % | whole picture % |')
print('|---|---|---|---|---|')
crops = {}
for w in ('1', '3'):
    o = []
    for t in sorted(glob.glob(os.path.join(E, 'p%s_*_rebuilt.txt' % w))):
        P = t[:-12]
        if not all(os.path.exists(P + n + '.raw') for n in ('_rebuilt', '_real')): continue
        a, r = load(P, '_rebuilt'), load(P, '_real'); h, ww = r.shape[:2]
        bx = (slice(int(h * .40), int(h * .95)), slice(int(ww * .35), int(ww * .65)))
        err = np.abs(a - r).max(2) > 24; eb = err[bx]; l, rr = bands(eb)
        o.append((eb.mean() * 100, (l.mean() + rr.mean()) * 50, err.mean() * 100))
        if w not in crops: crops[w] = np.hstack([np.clip(r[bx], 0, 255), np.clip(a[bx], 0, 255)]).astype(np.uint8)
    if o:
        o = np.array(o); print('| %s | %d | %.2f | %.2f | %.2f |' % (w, len(o), o[:, 0].mean(), o[:, 1].mean(), o[:, 2].mean()))
for w, c in crops.items():
    Image.fromarray(c).save(os.path.join(E, 'paired_ws%s_real_rebuilt.jpg' % w), quality=90)
    print('paired crop world scale %s: real | rebuilt: %s' % (w, os.path.join(E, 'paired_ws%s_real_rebuilt.jpg' % w)))

if '--keep' not in sys.argv:
    for f in glob.glob(os.path.join(E, '*.raw')) + glob.glob(os.path.join(E, '*.bmp')):
        os.remove(f)
    print('raw dumps deleted')
