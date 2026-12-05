"""gh_chk_score.py <evidence dir>: scores gh_checks.sh. Prints markdown tables; writes crops; deletes .raw and .bmp after.
1a: SLC2P game vs mod per eye (span ratio of the off-identity parts), mv_probe.py per eye on the rbdumps.
1b: drawn-frame sharpness (mean abs Laplacian of luminance) in the character box crop and its hair region, per eye,
    native vs Rebuilt Stereo drawn frames (yaw.txt column 4 = rebuilt eye), plus Rebuilt frames for reference.
2:  paired jitter sign variants: share off by more than 24 in the box and whole picture, mean and spread of B-A.
Breakup: hair crops still (head sway) vs slow spin from the paired control, and the scene-size depth around the hair."""
import sys, glob, os, re, subprocess, numpy as np
from PIL import Image

E = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114


def lap(y): return np.abs(4 * y[1:-1, 1:-1] - y[:-2, 1:-1] - y[2:, 1:-1] - y[1:-1, :-2] - y[1:-1, 2:]).mean()


def hair(a):
    h, w = a.shape[:2]; return a[:int(h * .45), int(w * .2):int(w * .8)]


# ---- 1a
log = open(os.path.join(E, 'WoLongVR.log'), encoding='utf-8', errors='replace').read().splitlines()
print('## 1a DLSS clipToPrevClip, game vs mod (inverse current x previous over the eye\'s own last draw)')
print('| vp | game off-identity size | mod off-identity size | game / mod | jitter |')
print('|---|---|---|---|---|')
I = np.eye(4).ravel(); g = {}
jit = {}
for l in log:
    m = re.search(r'SLCONST vp (\d) jitter (\S+) (\S+)', l)
    if m: jit.setdefault(m.group(1), []).append((float(m.group(2)), float(m.group(3))))
    m = re.search(r'SLC2P vp (\d) (game|mod)\s+(.*)', l)
    if not m: continue
    v = np.array([float(x) for x in m.group(3).replace('|', ' ').split()])
    if m.group(2) == 'game': g[m.group(1)] = v
    elif m.group(1) in g:
        a, b = g.pop(m.group(1)) - I, v - I
        r = (a * b).sum() / max((b * b).sum(), 1e-12)
        print('| %s | %.5f | %.5f | %.2f | %s |' % (m.group(1), np.abs(a).sum(), np.abs(b).sum(), r, jit.get(m.group(1), [('', '')])[-1]))
print('\n## 1a motion vectors vs two-tick camera motion (mv_probe.py, axis 0 = horizontal)')
print('| dump | eye | game = k x camera | correlation |')
print('|---|---|---|---|')
for P in sorted({f[:-7] for f in glob.glob(os.path.join(E, 'mv*_d0.txt'))}):
    for e in (0, 1):
        try:
            o = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'mv_probe.py'), P, str(e)], capture_output=True, text=True).stdout
            m = re.search(r'axis 0 game = (\S+) x camera \(uv\), correlation (\S+)', o)
            print('| %s | %s | %s | %s |' % (os.path.basename(P), 'left' if e == 0 else 'right', m.group(1), m.group(2).rstrip(',')))
        except Exception as x:
            print('| %s | %d | failed %s | |' % (os.path.basename(P), e, x))

# ---- 1b
print('\n## 1b sharpness of shown frames (mean abs Laplacian, luminance 0..255), spin right and left together')
print('| mode | eye | frames | box mean | box spread | hair mean | hair spread |')
print('|---|---|---|---|---|---|---|')
groups = {}; first = {}
for y in sorted(glob.glob(os.path.join(E, '*_yaw.txt'))):
    P = y[:-8]; tag = os.path.basename(P)
    if not (tag.startswith('alt') or tag.startswith('nat')): continue
    rows = [l.split() for l in open(y).read().splitlines() if l.strip()]
    for i, r in enumerate(rows):
        reb = int(r[3]) if len(r) > 3 else -1
        for ei, en in ((0, 'L'), (1, 'R')):
            f = '%s_%02d_%s.bmp' % (P, i, en)
            if not os.path.exists(f): continue
            kind = 'native' if tag.startswith('nat') else ('rebuilt-mode drawn' if reb != ei else 'rebuilt-mode rebuilt')
            a = np.asarray(Image.open(f).convert('RGB')).astype(np.float32)
            groups.setdefault((kind, en), []).append((lap(lum(a)), lap(lum(hair(a)))))
            if tag.endswith('r') or tag.endswith('r1'):
                first.setdefault((kind, en), f)
for (k, en), o in sorted(groups.items()):
    o = np.array(o)
    print('| %s | %s | %d | %.2f | %.2f | %.2f | %.2f |' % (k, en, len(o), o[:, 0].mean(), o[:, 0].std(), o[:, 1].mean(), o[:, 1].std()))
tiles = [(k, first[k]) for k in (('native', 'L'), ('native', 'R'), ('rebuilt-mode drawn', 'L'), ('rebuilt-mode drawn', 'R'), ('rebuilt-mode rebuilt', 'L'), ('rebuilt-mode rebuilt', 'R')) if k in first]
if tiles:
    ims = [Image.fromarray(hair(np.asarray(Image.open(f).convert('RGB')))) for _, f in tiles]
    W, H = ims[0].size; s = Image.new('RGB', (W * len(ims) + 8 * (len(ims) - 1), H))
    for i, im in enumerate(ims): s.paste(im, (i * (W + 8), 0))
    s.save(os.path.join(E, 'hair_drawn_native_vs_rebuiltmode.png'))
    print('crop order:', ', '.join('%s %s' % k for k, _ in tiles))


# ---- 2
def load(P, n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)


def box(h, w): return (slice(int(h * .40), int(h * .95)), slice(int(w * .35), int(w * .65)))


names = {'11': '+1 +1 (control)', '99': '-1 -1', '00': 'none', '19': 'x +1, y -1', '91': 'x -1, y +1'}
res = {}; crops = {}
for t in sorted(glob.glob(os.path.join(E, 'j*_rebuilt.txt'))):
    P = t[:-12]; m = re.match(r'j(\d\d)([st])_(\d)', os.path.basename(P))
    if not m or not all(os.path.exists(P + n + '.raw') for n in ('_rebuilt', '_rebuiltB', '_real')): continue
    a, b, r = load(P, '_rebuilt'), load(P, '_rebuiltB'), load(P, '_real')
    h, w = r.shape[:2]; s = box(h, w)
    ea, eb = np.abs(a - r).max(2) > 24, np.abs(b - r).max(2) > 24
    res.setdefault((m.group(1), m.group(2)), []).append((ea[s].mean() * 100, eb[s].mean() * 100, ea.mean() * 100, eb.mean() * 100))
    if m.group(1) == '11' and m.group(2) not in crops:
        hb = (slice(int(h * .25), int(h * .60)), slice(int(w * .38), int(w * .62)))
        crops[m.group(2)] = (r[hb], a[hb], P)
print('\n## 2 jitter sign, paired on the same frame (A = +1 +1), share off by more than 24')
print('| B jitter | motion | frames | box A | box B | box B-A (spread) | whole A | whole B | whole B-A (spread) |')
print('|---|---|---|---|---|---|---|---|---|')
for (v, c), o in sorted(res.items(), key=lambda x: (x[0][1], x[0][0] != '11', x[0][0])):
    o = np.array(o); db = o[:, 1] - o[:, 0]; dw = o[:, 3] - o[:, 2]
    print('| %s | %s | %d | %.2f | %.2f | %+.2f (%.2f) | %.2f | %.2f | %+.2f (%.2f) |' % (names.get(v, v), 'still, head sway' if c == 's' else 'slow spin',
          len(o), o[:, 0].mean(), o[:, 1].mean(), db.mean(), db.std(), o[:, 2].mean(), o[:, 3].mean(), dw.mean(), dw.std()))
if crops:
    ims = []
    for c in ('s', 't'):
        if c in crops:
            for x in crops[c][:2]: ims.append(Image.fromarray(np.clip(x, 0, 255).astype(np.uint8)))
    W, H = ims[0].size; s = Image.new('RGB', (W * len(ims) + 8 * (len(ims) - 1), H))
    for i, im in enumerate(ims): s.paste(im, (i * (W + 8), 0))
    s.save(os.path.join(E, 'hair_still_vs_spin_real_rebuilt.png'))
    print('still vs spin crop: real still, rebuilt still, real spin, rebuilt spin (where present)')

# ---- depth around the hair (scene size), next to the shown size
for P in sorted({f[:-7] for f in glob.glob(os.path.join(E, 'mv*_d0.txt'))}):
    for e in (0, 1):
        try:
            L = open('%s_d%d.txt' % (P, e)).read().split('\n'); w, h, p, f = map(int, L[0].split())
            raw = np.fromfile('%s_d%d.raw' % (P, e), dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p].reshape(h, p)
            d = raw[:, :w * 4].copy().view(np.float32).reshape(h, w)
            c = d[int(h * .25):int(h * .60), int(w * .38):int(w * .62)]
            lo, hi = np.percentile(c[c > 0], 2) if (c > 0).any() else 0, c.max()
            im = Image.fromarray((np.clip((c - lo) / max(hi - lo, 1e-9), 0, 1) * 255).astype(np.uint8))
            im = im.resize((im.width * 3, im.height * 3), Image.NEAREST)
            im.save('%s_depth%d_hair.png' % (P, e)); print('depth crop %s eye %d: %dx%d scene depth, shown 3x' % (os.path.basename(P), e, w, h))
        except Exception as x:
            print('depth crop failed', P, e, x)

for f in glob.glob(os.path.join(E, '*.raw')) + glob.glob(os.path.join(E, '*.bmp')):
    os.remove(f)
print('raw dumps deleted')
