"""b90_score.py: build 90 (edge texels follow their colour) scoring. Appends one JSON line to <out.jsonl>.

Boxes are fractions of the eye: x0 y0 x1 y1, given as env B90_CHAR and B90_BRANCH ("0.35 0.40 0.65 0.95").

pair <rbpair prefix> <out.jsonl> <label> [keep]
  Native lab pair (rbpair path 6 6). A = Fill gaps, B = Fill gaps + edge colour (rbedgecolb 1), both Sharp.
  PSNR and share of pixels off by more than 24, A and B against the real eye: whole eye, character box, branch box.
  Outline error: the same measured only on edge pixels of the real eye in the character box (Sobel of luma above 24).
  .raw deleted; with keep, the three boxes are saved as one zoomed jpg (real, A, B) for the notes.
seq <eyesnc prefix> <out.jsonl> <label> [flip]
  Real Rebuilt Stereo, eyesnc 16 crop of the branch box. Per eye: branch shimmer = mean |luma k - luma k-1| entering a
  rebuilt frame / entering a drawn frame; detail ratio rebuilt / drawn as in build 88. With flip, a flip book of 8 left
  eye frames (jpg). The .bmp files are deleted after.
"""
import sys, os, json, glob, numpy as np
from PIL import Image, ImageDraw

MODE, P, OUT, LABEL = sys.argv[1:5]
EXTRA = sys.argv[5] if len(sys.argv) > 5 else ''
CHAR = [float(v) for v in os.environ.get('B90_CHAR', '0.35 0.40 0.65 0.95').split()]
BRANCH = [float(v) for v in os.environ.get('B90_BRANCH', '0.30 0.05 0.70 0.35').split()]


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114


def blur(y):
    k = np.array([1, 4, 6, 4, 1], np.float32) / 16
    for ax in (0, 1):
        y = sum(np.roll(y, i - 2, axis=ax) * k[i] for i in range(5))
    return y


def box(a, b):
    h, w = a.shape[:2]
    return a[int(h * b[1]):int(h * b[3]), int(w * b[0]):int(w * b[2])]


def load(n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    a = raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)
    return a[:, :, ::-1] if f == 87 else a


def err(a, b, m=None):
    d2 = ((a - b) ** 2).mean(axis=2); dm = np.abs(a - b).max(axis=2)
    if m is not None: d2, dm = d2[m], dm[m]
    return float(10 * np.log10(255 ** 2 / max(d2.mean(), 1e-9))), float((dm > 24).mean() * 100)


def pair():
    real, a, b = load('_real'), load('_rebuilt'), load('_rebuiltB')
    r = {'label': LABEL, 'mode': 'pair'}
    for nm, sel in (('all', None), ('char', CHAR), ('branch', BRANCH)):
        ra, aa, bb = (real, a, b) if sel is None else (box(real, sel), box(a, sel), box(b, sel))
        r['A_' + nm], r['Aoff_' + nm] = err(aa, ra); r['B_' + nm], r['Boff_' + nm] = err(bb, ra)
    for nm, sel in (('charedge', CHAR), ('branchedge', BRANCH)):
        rc = lum(box(real, sel)); gx = np.abs(np.roll(rc, 1, 1) - np.roll(rc, -1, 1)); gy = np.abs(np.roll(rc, 1, 0) - np.roll(rc, -1, 0))
        m = (gx + gy) > 24; m[:2] = m[-2:] = False; m[:, :2] = m[:, -2:] = False
        r['A_' + nm], r['Aoff_' + nm] = err(box(a, sel), box(real, sel), m); r['B_' + nm], r['Boff_' + nm] = err(box(b, sel), box(real, sel), m)
        r['n_' + nm] = int(m.sum())
    if EXTRA == 'keep':
        rows = []
        for sel in (CHAR, BRANCH):
            ims = [Image.fromarray(box(x, sel).clip(0, 255).astype(np.uint8)) for x in (real, a, b)]
            w = 600; ims = [im.resize((w, int(im.size[1] * w / im.size[0]))) for im in ims]
            for im, t in zip(ims, ('real eye', 'Fill gaps', 'Fill gaps + edge colour')):
                d = ImageDraw.Draw(im); d.rectangle([0, 0, 200, 22], fill=(0, 0, 0)); d.text((6, 5), t, fill=(255, 255, 0))
            rows.append(np.concatenate([np.asarray(im) for im in ims], 1))
        wmin = min(x.shape[1] for x in rows)
        Image.fromarray(np.concatenate([x[:, :wmin] for x in rows], 0)).save(P + '_cmp.jpg', quality=88)
    for f in glob.glob(P + '_*.raw'): os.remove(f)
    return r


def seq():
    rows = [l.split() for l in open(P + '_yaw.txt').read().splitlines() if l.strip()]
    res = {'label': LABEL, 'mode': 'seq', 'frames': len(rows)}
    flips = []
    for ei, en in ((0, 'L'), (1, 'R')):
        det, reb, sh, prev = [], [], {True: [], False: []}, None
        for i, r in enumerate(rows):
            f = '%s_%02d_%s.bmp' % (P, i, en)
            if not os.path.exists(f): continue
            im = np.asarray(Image.open(f).convert('RGB'), np.float32); y = lum(im)
            det.append(float(((y - blur(y)) ** 2).mean())); isr = int(r[3]) == ei; reb.append(isr)
            if prev is not None: sh[isr].append(float(np.abs(y - prev).mean()))
            prev = y
            if EXTRA == 'flip' and ei == 0 and len(flips) < 8:
                t = Image.fromarray(im.astype(np.uint8)); d = ImageDraw.Draw(t)
                d.rectangle([0, 0, 260, 24], fill=(0, 0, 0)); d.text((6, 6), 'frame %d LEFT %s' % (i, 'REBUILT' if isr else 'drawn'), fill=(255, 255, 0) if isr else (255, 255, 255))
                flips.append(np.asarray(t))
        reb = np.array(reb); d = np.array(det)
        res[en] = {'shimmer': float(np.mean(sh[True]) / np.mean(sh[False])) if sh[True] and sh[False] else None,
                   'detail': float(d[reb].mean() / d[~reb].mean()) if reb.any() and (~reb).any() else None}
    if flips:
        h, w = flips[0].shape[:2]; g = np.zeros((h * 2, w * 4, 3), np.uint8)
        for k, f in enumerate(flips): g[(k // 4) * h:(k // 4 + 1) * h, (k % 4) * w:(k % 4 + 1) * w] = f
        im = Image.fromarray(g)
        if im.size[0] > 2400: im = im.resize((2400, int(im.size[1] * 2400 / im.size[0])))
        im.save(P + '_flip.jpg', quality=85)
    for f in glob.glob(P + '_[0-9][0-9]_[LR].bmp'): os.remove(f)
    return res


r = pair() if MODE == 'pair' else seq()
with open(OUT, 'a') as f: f.write(json.dumps(r) + '\n')
print(LABEL, 'ok')
