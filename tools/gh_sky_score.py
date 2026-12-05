"""gh_sky_score.py <evidence dir> [--keep]: scores gh_sky.sh (ghost 74g9, Steve's sky per-eye mismatch).
Fine-detail energy of the sky crop: mean abs Laplacian of luminance (0-255), and the row-to-row part (horizontal-line
dither shows there). Per case: drawn frames vs rebuilt frames, per eye; native: left vs right of the same frame.
Zoom sheet (3x nearest) of drawn vs rebuilt (same eye) and native L vs R. Deletes the .bmp files unless --keep."""
import sys, glob, os, numpy as np
from PIL import Image, ImageDraw

E = sys.argv[1]


def rows(tag):
    y = os.path.join(E, tag + '_yaw.txt')
    return [int(l.split()[3]) for l in open(y).read().splitlines() if l.strip()] if os.path.exists(y) else []


def img(tag, i, e):
    f = os.path.join(E, '%s_%02d_%s.bmp' % (tag, i, 'LR'[e]))
    return np.asarray(Image.open(f).convert('RGB')).astype(np.float32) if os.path.exists(f) else None


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114


def energy(a):
    y = lum(a)
    lap = np.abs(4 * y[1:-1, 1:-1] - y[:-2, 1:-1] - y[2:, 1:-1] - y[1:-1, :-2] - y[1:-1, 2:])
    rowd = np.abs(2 * y[1:-1, :] - y[:-2, :] - y[2:, :])
    return lap.mean(), rowd.mean()


cases = [('astill', 'still, sky fetch as now'), ('asway', 'head sway, as now'), ('aslow', 'slow spin, as now'),
         ('afast', 'fast spin, as now'), ('k1sway', 'head sway, Catmull-Rom'), ('k1fast', 'fast spin, Catmull-Rom'),
         ('k2sway', 'head sway, nearest'), ('k2fast', 'fast spin, nearest'), ('k4sway', 'head sway, drawn eye first'),
         ('k4fast', 'fast spin, drawn eye first'), ('f1sway', 'head sway, rbfilter 1 (all fetches Catmull-Rom)'),
         ('f1fast', 'fast spin, rbfilter 1')]
print('## Sky crop fine detail (mean abs Laplacian; row part in brackets), Rebuilt Stereo')
print('| case | eye | drawn frames | rebuilt frames | rebuilt / drawn |')
print('|---|---|---|---|---|')
keep = {}
for tag, lab in cases:
    r = rows(tag)
    for e in (0, 1):
        D, R = [], []
        for i, rb in enumerate(r):
            a = img(tag, i, e)
            if a is None: continue
            (R if rb == e else D).append(energy(a))
            if tag in ('asway', 'afast', 'k1fast', 'k2fast', 'k4fast') and e == 0:
                keep.setdefault((tag, 'R' if rb == e else 'D'), a)
        if D and R:
            d, rr = np.mean(D, 0), np.mean(R, 0)
            print('| %s | %s | %.3f (%.3f) | %.3f (%.3f) | %.2f |' % (lab, 'LR'[e], d[0], d[1], rr[0], rr[1], rr[0] / d[0]))
print('\n## Native (rebuild 0): left vs right of the same frame')
print('| case | frames | left | right | right / left |')
print('|---|---|---|---|---|')
for tag in ('nstill', 'nsway'):
    r = rows(tag); Lh, Rh = [], []
    for i in range(len(r)):
        a, b = img(tag, i, 0), img(tag, i, 1)
        if a is None or b is None: continue
        Lh.append(energy(a)); Rh.append(energy(b))
        if i == 2: keep[(tag, 'L')] = a; keep[(tag, 'R')] = b
    if Lh:
        l, rr = np.mean(Lh, 0), np.mean(Rh, 0)
        print('| %s | %d | %.3f (%.3f) | %.3f (%.3f) | %.2f |' % (tag, len(Lh), l[0], l[1], rr[0], rr[1], rr[0] / l[0]))
    print('rebuilt-eye column in %s: %s' % (tag, sorted(set(r))))

tiles = []
for tag in ('asway', 'afast', 'k1fast', 'k2fast', 'k4fast'):
    for kind in ('D', 'R'):
        if (tag, kind) in keep: tiles.append(('%s left eye %s' % (tag, 'drawn' if kind == 'D' else 'rebuilt'), keep[(tag, kind)]))
for tag in ('nstill',):
    for kind in ('L', 'R'):
        if (tag, kind) in keep: tiles.append(('native %s eye' % kind, keep[(tag, kind)]))
if tiles:
    ims = []
    for label, a in tiles:
        h, w = a.shape[:2]; c = a[int(h * .3):int(h * .3) + 110, int(w * .4):int(w * .4) + 200].astype(np.uint8)
        im = Image.fromarray(c).resize((600, 330), Image.NEAREST)
        d = ImageDraw.Draw(im); d.rectangle([0, 0, 600, 22], fill=(0, 0, 0)); d.text((6, 5), label, fill=(255, 255, 0)); ims.append(im)
    s = Image.new('RGB', (1208, 338 * ((len(ims) + 1) // 2)), (40, 40, 40))
    for k, im in enumerate(ims): s.paste(im, ((k % 2) * 608, (k // 2) * 338))
    s.save(os.path.join(E, 'sky_zoom_sheet.png')); print('sheet', os.path.join(E, 'sky_zoom_sheet.png'))
for t in ('level', 'pitched'):
    for f in glob.glob(os.path.join(E, t + '*.bmp')): Image.open(f).convert('RGB').save(f[:-4] + '.jpg', quality=85)
if '--keep' not in sys.argv:
    n = 0
    for f in glob.glob(os.path.join(E, '*.bmp')): os.remove(f); n += 1
    print('bmp deleted:', n)
