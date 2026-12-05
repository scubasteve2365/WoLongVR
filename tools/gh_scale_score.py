"""gh_scale_score.py <evidence dir>: scores gh_scale.sh (ghost 74g8). Tables per World scale, flip-books; deletes .raw/.bmp.
- viz share (rebuilt frames, character box): magenta = last resort, blue = gap walk (Fill gaps), of all box pixels.
- copy measure: body copy = rebuilt pixels in the side band equal (max channel diff < 6) to the drawn eye at the same place
  while the drawn eye of the same frame differs there from this eye's next drawn frame... too indirect; the flip-books and
  the zoom sheet carry the copy judgement, by eye.
- shimmer (World scale 1, head sway, no spin): mean abs frame-to-frame change of luminance in the upper box (foliage
  behind the character), rebuilt frames vs drawn frames, outline 2 vs 18.
- cost: RBTIME averages per (scale, outline) window during the 10 s spins.
- paired: share off by more than 24 in the box, A outline 2 vs B outline 18, mean and spread of B-A, per scale."""
import sys, glob, os, re, numpy as np
from PIL import Image, ImageDraw

E = sys.argv[1]


def rows(tag):
    y = os.path.join(E, tag + '_yaw.txt')
    return [int(l.split()[3]) for l in open(y).read().splitlines() if l.strip()] if os.path.exists(y) else []


def img(tag, i, e):
    f = os.path.join(E, '%s_%02d_%s.bmp' % (tag, i, 'LR'[e]))
    return np.asarray(Image.open(f).convert('RGB')) if os.path.exists(f) else None


def rebuilt_frames(tag):
    out = []
    for i, e in enumerate(rows(tag)):
        if e in (0, 1):
            a = img(tag, i, e)
            if a is not None: out.append((i, e, a))
    return out


print('## Viz in rebuilt frames, Fill gaps (outline 18), character box, full-speed spins both ways')
print('| World scale | rebuilt frames | last resort (magenta) % | gap walk (blue) % |')
print('|---|---|---|---|')
for w in (1, 2, 3):
    m, b, n = [], [], 0
    for d in 'rl':
        for i, e, a in rebuilt_frames('v%d%s' % (w, d)):
            a = a.astype(int); n += 1
            m.append(((a[..., 0] > 200) & (a[..., 1] < 60) & (a[..., 2] > 200)).mean() * 100)
            b.append(((a[..., 0] < 60) & (a[..., 1] < 60) & (a[..., 2] > 200)).mean() * 100)
    if n: print('| %d | %d | %.3f (max %.3f) | %.2f (max %.2f) |' % (w, n, np.mean(m), np.max(m), np.mean(b), np.max(b)))


def sheet(name, tiles):
    ims = []
    for label, a in tiles:
        im = Image.fromarray(a); h, w = a.shape[:2]
        im = im.crop((int(w * .1), 0, int(w * .9), int(h * .65)))
        d = ImageDraw.Draw(im); d.rectangle([0, 0, 640, 44], fill=(0, 0, 0)); d.text((10, 12), label, fill=(255, 255, 0))
        ims.append(im)
    W, H = ims[0].size; s = Image.new('RGB', (W * 2 + 8, (H + 8) * ((len(ims) + 1) // 2)), (40, 40, 40))
    for k, im in enumerate(ims): s.paste(im, ((k % 2) * (W + 8), (k // 2) * (H + 8)))
    s.save(os.path.join(E, name), quality=90); s.resize((s.width // 3, s.height // 3)).save(os.path.join(E, name[:-4] + '_small.jpg'), quality=88)
    print('sheet', os.path.join(E, name))


# the eye that ghosts: left eye in spins right, right eye in spins left; third rebuilt frame of that eye
for w in (1, 2, 3):
    tiles = []
    for d, eye in (('r', 0), ('l', 1)):
        for kind, lab in (('d', 'Character only'), ('f', 'Fill gaps')):
            fr = [x for x in rebuilt_frames('%s%d%s' % (kind, w, d)) if x[1] == eye]
            if len(fr) > 2: tiles.append(('scale %d, spin %s, %s eye rebuilt, %s' % (w, 'right' if d == 'r' else 'left', 'left' if eye == 0 else 'right', lab), fr[2][2]))
    if tiles: sheet('scale%d_default_vs_fill.jpg' % w, tiles)
vt = []
for d, eye in (('r', 0), ('l', 1)):
    fr = [x for x in rebuilt_frames('v3%s' % d) if x[1] == eye]
    if fr: vt.append(('scale 3 viz, spin %s' % ('right' if d == 'r' else 'left'), fr[min(2, len(fr) - 1)][2]))
if vt: sheet('scale3_viz.jpg', vt)


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114


print('\n## Foliage shimmer, World scale 1, head sway 6 deg 1 Hz, no spin: mean abs change from the frame before, upper box')
print('| outline | rebuilt frames | drawn frames | rebuilt / drawn |')
print('|---|---|---|---|')
for tag, lab in (('sh2', 'Character only (2)'), ('sh18', 'Fill gaps (18)')):
    r = rows(tag); R, Dd = [], []
    for e in (0, 1):
        prev = None
        for i in range(len(r)):
            a = img(tag, i, e)
            if a is None: prev = None; continue
            y = lum(a.astype(np.float32)); h, w = y.shape; y = y[:int(h * .45)]
            if prev is not None: (R if r[i] == e else Dd).append(np.abs(y - prev).mean())
            prev = y
    if R and Dd: print('| %s | %.2f | %.2f | %.2f |' % (lab, np.mean(R), np.mean(Dd), np.mean(R) / np.mean(Dd)))

print('\n## GPU per rebuild during a 10 s full-speed spin (RBTIME, ms)')
log = open(os.path.join(E, 'WoLongVR.log'), encoding='utf-8', errors='replace').read().splitlines()
cur = None; cost = {}; wsNow = '3'
on = False
for l in log:
    if 'LAB rbtime 1' in l: on = True
    if 'LAB rbtime 0' in l: on = False
    m = re.search(r'CMD world scale (\d)', l)
    if m: wsNow = m.group(1); continue
    m = re.search(r'CMD rbedge (\d+)', l)
    if m and on: cur = (wsNow, m.group(1)); continue
    m = re.search(r'RBTIME GPU per rebuild: without hair fill (\d+) x ([\d.]+) ms, with it (\d+) x ([\d.]+) ms', l)
    if m and on and cur:
        n1, t1, n2, t2 = int(m.group(1)), float(m.group(2)), int(m.group(3)), float(m.group(4))
        if n1 + n2 > 100: cost.setdefault(cur, []).append((t1 * n1 + t2 * n2) / (n1 + n2))
print('| World scale | Character only | Fill gaps |')
print('|---|---|---|')
for w in ('1', '3'):
    print('| %s | %s | %s |' % (w, ' '.join('%.3f' % x for x in cost.get((w, '2'), [])), ' '.join('%.3f' % x for x in cost.get((w, '18'), []))))
for l in log:
    if 'RBGAP' in l: print(l.strip()[:150])


def load(P, n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)


print('\n## Native lab paired on the same frame (held picture one tick old), A Character only, B Fill gaps, off by > 24')
print('| World scale | frames | box A | box B | box B-A (spread) | whole B-A (spread) |')
print('|---|---|---|---|---|---|')
for w in (1, 2, 3):
    o = []
    for t in sorted(glob.glob(os.path.join(E, 'k%d*_rebuilt.txt' % w))):
        P = t[:-12]
        if not all(os.path.exists(P + n + '.raw') for n in ('_rebuilt', '_rebuiltB', '_real')): continue
        a, b, r = load(P, '_rebuilt'), load(P, '_rebuiltB'), load(P, '_real'); h, ww = r.shape[:2]
        bx = (slice(int(h * .40), int(h * .95)), slice(int(ww * .35), int(ww * .65)))
        ea, eb = np.abs(a - r).max(2) > 24, np.abs(b - r).max(2) > 24
        o.append((ea[bx].mean() * 100, eb[bx].mean() * 100, ea.mean() * 100, eb.mean() * 100))
    if o:
        o = np.array(o); db = o[:, 1] - o[:, 0]; dw = o[:, 3] - o[:, 2]
        print('| %d | %d | %.2f | %.2f | %+.2f (%.2f) | %+.2f (%.2f) |' % (w, len(o), o[:, 0].mean(), o[:, 1].mean(), db.mean(), db.std(), dw.mean(), dw.std()))

if '--keep' not in sys.argv:
    n = 0
    for f in glob.glob(os.path.join(E, '*.raw')) + glob.glob(os.path.join(E, '*.bmp')): os.remove(f); n += 1
    print('raw dumps deleted:', n)
