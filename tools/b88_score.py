"""b88_score.py: build 88 (Rebuilt sharpness) scoring. Two modes, each appends one JSON line to <out.jsonl>.

seq <tag prefix> <out.jsonl> <label> : an eyesnc 16 capture in real Rebuilt Stereo (box 0.30 0.15 0.35 0.80 of the eye).
  Per eye, per area (ground, foliage, character), detail = mean square of (luma - blur) on every frame.
  pulse  = mean detail of the rebuilt frames / mean detail of the drawn frames (1.0 = rebuilt as sharp as drawn).
  steady = mean |ln(detail k / detail k-1)| over consecutive frames of that eye (lower = less pulse frame to frame).
  shimmer (foliage) = mean |luma k - luma k-1| entering a rebuilt frame / the same entering a drawn frame.
  The .bmp files and _yaw.txt are deleted after scoring.
pair <rbpair prefix> <out.jsonl> <label> : a native lab pair (rbpair path 6 6, B with rbpairf F). PSNR of rebuilt A
  (rbfilter 0, Soft) and rebuilt B (filter F) against the real eye, whole eye and the three areas. The .raw files are
  deleted unless a 4th argument 'keep' is given.
"""
import sys, os, json, glob, numpy as np
from PIL import Image

MODE, P, OUT, LABEL = sys.argv[1:5]
KEEP = len(sys.argv) > 5 and sys.argv[5] == 'keep'
# areas inside the capture box (fractions of the box): foliage at the top, the character in the middle, ground below
AREAS = {'foliage': (0.0, 0.3125, 0.0, 1.0), 'character': (0.3375, 0.6875, 0.371, 0.8), 'ground': (0.7125, 1.0, 0.0, 1.0)}
BOX = (0.30, 0.15, 0.35, 0.80)  # x y w h of the capture box in the eye


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114


def blur(y):
    k = np.array([1, 4, 6, 4, 1], np.float32) / 16
    for ax in (0, 1):
        y = sum(np.roll(y, i - 2, axis=ax) * k[i] for i in range(5))
    return y


def area(a, nm):
    y0, y1, x0, x1 = AREAS[nm]; h, w = a.shape[:2]
    return a[int(h * y0) + 4:int(h * y1) - 4, int(w * x0) + 4:int(w * x1) - 4]


def seq():
    rows = [l.split() for l in open(P + '_yaw.txt').read().splitlines() if l.strip()]
    res = {'label': LABEL, 'mode': 'seq', 'frames': len(rows)}
    for ei, en in ((0, 'L'), (1, 'R')):
        det = {k: [] for k in AREAS}; reb = []; prev = None; sh = {True: [], False: []}
        for i, r in enumerate(rows):
            f = '%s_%02d_%s.bmp' % (P, i, en)
            if not os.path.exists(f): continue
            y = lum(np.asarray(Image.open(f).convert('RGB'), np.float32))
            hp = y - blur(y)
            for k in AREAS: det[k].append(float((area(hp, k) ** 2).mean()))
            isr = int(r[3]) == ei; reb.append(isr)
            fo = area(y, 'foliage')
            if prev is not None: sh[isr].append(float(np.abs(fo - prev).mean()))
            prev = fo
        e = {}
        reb = np.array(reb)
        for k in AREAS:
            d = np.array(det[k])
            if reb.any() and (~reb).any():
                e[k] = {'pulse': float(d[reb].mean() / d[~reb].mean()), 'steady': float(np.abs(np.diff(np.log(d))).mean())}
        e['shimmer'] = float(np.mean(sh[True]) / np.mean(sh[False])) if sh[True] and sh[False] else None
        e['rebuilt_frames'] = int(reb.sum())
        res[en] = e
    for f in glob.glob(P + '_[0-9][0-9]_[LR].bmp'): os.remove(f)
    if os.path.exists(P + '_yaw.txt'): os.remove(P + '_yaw.txt')
    return res


def load(n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    a = raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)
    return a[:, :, ::-1] if f == 87 else a


def psnr(a, b):
    return float(10 * np.log10(255 ** 2 / max(((a - b) ** 2).mean(), 1e-9)))


def pair():
    real, a, b = load('_real'), load('_rebuilt'), load('_rebuiltB')
    h, w = real.shape[:2]
    bx = lambda m: m[int(h * BOX[1]):int(h * (BOX[1] + BOX[3])), int(w * BOX[0]):int(w * (BOX[0] + BOX[2]))]
    res = {'label': LABEL, 'mode': 'pair', 'A_all': psnr(a, real), 'B_all': psnr(b, real)}
    for k in AREAS:
        res['A_' + k] = psnr(area(bx(a), k), area(bx(real), k)); res['B_' + k] = psnr(area(bx(b), k), area(bx(real), k))
    if KEEP:
        np.save(P + '_box.npy', np.stack([bx(real), bx(a), bx(b)]).astype(np.uint8))
    for f in glob.glob(P + '_*.raw'): os.remove(f)
    return res


r = seq() if MODE == 'seq' else pair()
with open(OUT, 'a') as f: f.write(json.dumps(r) + '\n')
print(LABEL, 'ok')
