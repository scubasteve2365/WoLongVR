"""b93_sky.py base L R U D: both eyes of a dump (base_L.bmp, base_R.bmp) mapped into one tangent grid (left eye lens
tangents L R U D as rendered, right eye mirrored), then sky tiles (blue, bright, top half) matched sideways.
Null driver eyes are parallel, so anything at infinity must land at shift 0 in the grid. Prints per-tile shift median
(grid px and degrees), share of tiles within 2 px, and the mean abs difference of the sky tiles at shift 0."""
import sys, numpy as np
from PIL import Image
base = sys.argv[1]; L, R, U, D = map(float, sys.argv[2:6])
def load(p):
    a = np.asarray(Image.open(p).convert('RGB'), dtype=np.float32)
    return a[::2, ::2]  # half size is plenty
A, B = load(base + '_L.bmp'), load(base + '_R.bmp')
H, W, _ = A.shape
lensA = (L, R); lensB = (-R, -L)
t0, t1 = max(lensA[0], lensB[0]), min(lensA[1], lensB[1])
N = int(W * (t1 - t0) / (R - L))
ts = np.linspace(t0, t1, N)
def remap(img, lens):
    x = (ts - lens[0]) / (lens[1] - lens[0]) * (W - 1)
    x0 = np.clip(np.floor(x).astype(int), 0, W - 2); f = (x - x0)[None, :, None]
    return img[:, x0] * (1 - f) + img[:, x0 + 1] * f
a, b = remap(A, lensA), remap(B, lensB)
ga, gb = a.mean(2), b.mean(2)
deg_per_px = np.degrees(np.arctan(ts[1:]) - np.arctan(ts[:-1])).mean()
T = 48; shifts = []; diffs = []
for y in range(0, H // 2 - T, T):
    for x in range(64, N - T - 64, T):
        pa = a[y:y+T, x:x+T]
        sky = (pa[..., 2] > pa[..., 0] + 10) & (pa.mean(2) > 90)
        if sky.mean() < 0.95 or ga[y:y+T, x:x+T].std() < 2.0: continue  # sky with some structure (cloud edges)
        p = ga[y:y+T, x:x+T] - ga[y:y+T, x:x+T].mean(); best = (-2, 0)
        for dx in range(-60, 61):
            q = gb[y:y+T, x+dx:x+dx+T]; q = q - q.mean()
            c = (p*q).sum() / (np.sqrt((p*p).sum()*(q*q).sum()) + 1e-6)
            if c > best[0]: best = (c, dx)
        if best[0] > 0.8: shifts.append(best[1])
        diffs.append(np.abs(a[y:y+T, x:x+T] - b[y:y+T, x:x+T]).mean())
s = np.array(shifts)
if len(s):
    print(f"{base.split('/')[-1]}: sky tiles {len(s)}, shift median {np.median(s):+.1f} grid px ({np.median(s)*deg_per_px:+.2f} deg), "
          f"within 2 px {np.mean(np.abs(s) <= 2)*100:.0f} %, mean abs diff at 0 {np.mean(diffs):.2f}")
else:
    print(f"{base.split('/')[-1]}: no structured sky tiles (tiles tried {len(diffs)})")
Image.fromarray(np.concatenate([a, b], 1).astype(np.uint8)[::2, ::2]).save(base + '_grid.jpg', quality=85)
