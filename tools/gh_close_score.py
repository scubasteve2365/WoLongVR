"""gh_close_score.py <evidence dir>: scores gh_close.sh. Markdown tables, crops; deletes .raw and .bmp after.
Edge energy = mean abs Laplacian of luminance (rebuilt close to drawn = success). Hair band = top 45 % x middle 60 % of the
character box crop; pole band = right 40 % x top 60 %."""
import sys, glob, os, re, numpy as np
from PIL import Image

E = sys.argv[1]


def lum(a): return a[..., 0] * .299 + a[..., 1] * .587 + a[..., 2] * .114
def lap(y): return np.abs(4 * y[1:-1, 1:-1] - y[:-2, 1:-1] - y[2:, 1:-1] - y[1:-1, :-2] - y[1:-1, 2:]).mean()
def hair(a): h, w = a.shape[:2]; return a[:int(h * .45), int(w * .2):int(w * .8)]
def pole(a): h, w = a.shape[:2]; return a[:int(h * .6), int(w * .6):]


def frames(tag):
    y = os.path.join(E, tag + '_yaw.txt')
    if not os.path.exists(y): return []
    out = []
    for i, r in enumerate([l.split() for l in open(y).read().splitlines() if l.strip()]):
        reb = int(r[3]) if len(r) > 3 else -1
        for ei, en in ((0, 'L'), (1, 'R')):
            f = os.path.join(E, '%s_%02d_%s.bmp' % (tag, i, en))
            if os.path.exists(f): out.append((f, reb == ei))
    return out


def energy_table(title, tags):
    print('\n## ' + title)
    print('| close r | frames rebuilt / drawn | hair rebuilt | hair drawn | hair ratio | box rebuilt | box drawn | box ratio |')
    print('|---|---|---|---|---|---|---|---|')
    crops = []
    for r, ts in tags:
        g = {True: [], False: []}; firstReb = None; firstDr = None
        for t in ts:
            for f, reb in frames(t):
                a = np.asarray(Image.open(f).convert('RGB')).astype(np.float32)
                g[reb].append((lap(lum(hair(a))), lap(lum(a))))
                if reb and firstReb is None: firstReb = a
                if not reb and firstDr is None: firstDr = a
        if not g[True] or not g[False]:
            print('| %s | missing | | | | | | |' % r); continue
        R, Dd = np.array(g[True]), np.array(g[False])
        print('| %s | %d / %d | %.2f (%.2f) | %.2f (%.2f) | %.2f | %.2f | %.2f | %.2f |' % (r, len(R), len(Dd), R[:, 0].mean(), R[:, 0].std(), Dd[:, 0].mean(), Dd[:, 0].std(),
              R[:, 0].mean() / Dd[:, 0].mean(), R[:, 1].mean(), Dd[:, 1].mean(), R[:, 1].mean() / Dd[:, 1].mean()))
        crops.append((r, firstReb, firstDr))
    return crops


def sheet(crops, part, name):
    ims = []
    for r, a, d in crops:
        if a is not None: ims.append(Image.fromarray(part(a).astype(np.uint8)))
    if not ims: return
    W, H = ims[0].size; s = Image.new('RGB', (W * len(ims) + 8 * (len(ims) - 1), H))
    for i, im in enumerate(ims): s.paste(im.resize((W, H)), (i * (W + 8), 0))
    s.save(os.path.join(E, name)); print('crop %s: rebuilt frames, close r %s' % (name, ' '.join(str(c[0]) for c in crops)))


c = energy_table('Real Rebuilt Stereo, full-speed spins (both ways), rebuilt vs drawn frames', [(r, ['c%d%s' % (r, d) for d in 'rl']) for r in (0, 1, 2, 3)])
sheet(c, hair, 'spin_hair_by_r.png'); sheet(c, pole, 'spin_pole_by_r.png')
if c and c[0][2] is not None: Image.fromarray(hair(c[0][2]).astype(np.uint8)).save(os.path.join(E, 'spin_hair_drawn.png'))
s = energy_table('Real Rebuilt Stereo, standing still with head sway', [(r, ['s%dx' % r]) for r in (0, 2)])
sheet(s, hair, 'still_hair_by_r.png'); sheet(s, lambda a: a, 'still_box_by_r.png')

# cost
log = open(os.path.join(E, 'WoLongVR.log'), encoding='utf-8', errors='replace').read().splitlines()
groups = []; done = False
for l in log:
    if done: break
    if 'CMD alteye 0' in l: done = True; continue
    m = re.search(r'CMD rbclose (\d)', l)
    if m: groups.append((m.group(1), [])); continue
    m = re.search(r'GPU per draw, average/max: left ([\d.]+)/[\d.]+ ms right ([\d.]+)', l)
    if m and groups: groups[-1][1].append(float(m.group(1)) + float(m.group(2)))
print('\n## GPU per draw, left + right averages, while standing (5 s windows after each of the last four rbclose commands; first window may straddle)')
for k, v in groups[-4:]: print('close r %s: %s' % (k, ' '.join('%.2f' % x for x in v)))


# paired
def load(P, n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)
def box(h, w): return (slice(int(h * .40), int(h * .95)), slice(int(w * .35), int(w * .65)))


res = {}; pc = {}
for t in sorted(glob.glob(os.path.join(E, 'k*_rebuilt.txt'))):
    P = t[:-12]; m = re.match(r'k(\d)([rls])_(\d)', os.path.basename(P))
    if not m or not all(os.path.exists(P + n + '.raw') for n in ('_rebuilt', '_rebuiltB', '_real')): continue
    a, b, r = load(P, '_rebuilt'), load(P, '_rebuiltB'), load(P, '_real')
    h, w = r.shape[:2]; s_ = box(h, w)
    ea, eb = np.abs(a - r).max(2) > 24, np.abs(b - r).max(2) > 24
    res.setdefault((m.group(1), m.group(2)), []).append((ea[s_].mean() * 100, eb[s_].mean() * 100, ea.mean() * 100, eb.mean() * 100))
    key = (m.group(1), m.group(2))
    if key not in pc:
        hb = (slice(int(h * .25), int(h * .70)), slice(int(w * .36), int(w * .64)))
        pc[key] = [np.clip(x[hb], 0, 255).astype(np.uint8) for x in (r, a, b)]
        tb = (slice(0, int(h * .45)), slice(0, int(w * .5)))
        if m.group(2) == 's': Image.fromarray(np.hstack([np.clip(x[tb], 0, 255).astype(np.uint8) for x in (r, a, b)])).save(os.path.join(E, 'paired_still_tree_real_A_B.png'))
print('\n## Native lab paired on the same frame (A = no close), share off by more than 24')
print('| B close r | motion | frames | box A | box B | box B-A (spread) | whole A | whole B | whole B-A (spread) |')
print('|---|---|---|---|---|---|---|---|---|')
for (v, d), o in sorted(res.items(), key=lambda x: (x[0][1], x[0][0])):
    o = np.array(o); db = o[:, 1] - o[:, 0]; dw = o[:, 3] - o[:, 2]
    print('| %s | %s | %d | %.2f | %.2f | %+.2f (%.2f) | %.2f | %.2f | %+.2f (%.2f) |' % (v, {'r': 'spin right', 'l': 'spin left', 's': 'still, head sway'}[d], len(o),
          o[:, 0].mean(), o[:, 1].mean(), db.mean(), db.std(), o[:, 2].mean(), o[:, 3].mean(), dw.mean(), dw.std()))
for key, ims in pc.items():
    if key[0] in '23': Image.fromarray(np.hstack(ims)).save(os.path.join(E, 'paired_k%s%s_real_A_B.png' % key))

# dot pattern of depth and vectors in the dump (drawn eye at dump time: both eyes' last copies)
for e in (0, 1):
    try:
        def rd(n, dt, ch):
            L = open('%s_%s%d.txt' % (os.path.join(E, 'dots'), n, e)).read().split('\n'); w, h, p, f = map(int, L[0].split())
            raw = np.fromfile('%s_%s%d.raw' % (os.path.join(E, 'dots'), n, e), dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p].reshape(h, p)
            return raw[:, :w * np.dtype(dt).itemsize * ch].copy().view(dt).reshape(h, w, ch)
        d = rd('d', np.float32, 1)[:, :, 0]; mv = rd('m', np.float16, 2).astype(np.float32)
        h, w = d.shape; z = (slice(int(h * .25), int(h * .60)), slice(int(w * .38), int(w * .62)))
        dz, mz = d[z], mv[z]
        near = dz > np.percentile(dz, 90) * 0.93
        k = 4; pad = np.pad(near.astype(float), k); cs = np.pad(np.cumsum(np.cumsum(pad, 0), 1), ((1, 0), (1, 0))); n = 2 * k + 1
        dens = (cs[n:, n:] - cs[:-n, n:] - cs[n:, :-n] + cs[:-n, :-n])[:dz.shape[0], :dz.shape[1]] / n / n
        zone = (dens > .25) & (dens < .85)
        mag = np.linalg.norm(mz, axis=2) * np.array([w, h]).mean()
        dots, gaps = mag[zone & near], mag[zone & ~near]
        print('dots eye %d: %dx%d, dotted zone %d texels; vector length (texels) on dots %.2f, in gaps %.2f, character solid %.2f, background %.2f' % (
            e, w, h, zone.sum(), np.median(dots), np.median(gaps), np.median(mag[near & ~zone]), np.median(mag[~near & ~zone])))
        im = (np.clip(mag / max(np.percentile(mag, 99), 1e-6), 0, 1) * 255).astype(np.uint8)
        Image.fromarray(im).resize((im.shape[1] * 3, im.shape[0] * 3), Image.NEAREST).save(os.path.join(E, 'dots_mv%d_hair.png' % e))
        dd = dz.copy(); lo = np.percentile(dd[dd > 0], 2) if (dd > 0).any() else 0
        im2 = (np.clip((dd - lo) / max(dd.max() - lo, 1e-9), 0, 1) * 255).astype(np.uint8)
        Image.fromarray(im2).resize((im2.shape[1] * 3, im2.shape[0] * 3), Image.NEAREST).save(os.path.join(E, 'dots_depth%d_hair.png' % e))
    except Exception as x:
        print('dots eye', e, 'failed', x)

for f in glob.glob(os.path.join(E, '*.raw')) + glob.glob(os.path.join(E, '*.bmp')):
    os.remove(f)
print('raw dumps deleted')
