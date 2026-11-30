"""Lab: compare the game's motion vectors with camera-only motion from depth and the two cameras (rbdump with cameras)."""
import sys, numpy as np
P = sys.argv[1]; e = int(sys.argv[2]) if len(sys.argv) > 2 else 0
def load(n, dt, ch):
    L = open(P + n + '.txt').read().split('\n'); w, h, p, f = map(int, L[0].split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p].reshape(h, p)
    bpp = np.dtype(dt).itemsize * ch
    a = raw[:, :w * bpp].copy().view(dt).reshape(h, w, ch)
    vp = [np.array(list(map(float, L[i].split()))).reshape(4, 4) for i in (1, 2)] if len(L) > 2 and L[1].strip() else None
    return a, vp
d, vp = load('_d%d' % e, np.float32, 1); d = d[:, :, 0]
m, _ = load('_m%d' % e, np.float16, 2); m = m.astype(np.float32)
cur, prev = vp
h, w = d.shape
ys, xs = np.mgrid[0:h, 0:w]
u = (xs + 0.5) / w; v = (ys + 0.5) / h
nx = u * 2 - 1; ny = -(v * 2 - 1)
ok = d > 0
P4 = np.stack([nx, ny, d, np.ones_like(d)], -1)[ok]
W = P4 @ np.linalg.inv(cur); W /= W[:, 3:4]
C = W @ prev; C = C[:, :3] / C[:, 3:4]
pu = C[:, 0] * 0.5 + 0.5; pv = -C[:, 1] * 0.5 + 0.5
cam = np.stack([pu - u[ok], pv - v[ok]], -1)
gm = m[ok]
print('pixels', ok.sum(), 'camera motion uv mean abs', np.abs(cam).mean(0), 'game mv mean abs', np.abs(gm).mean(0))
for k in (0, 1):
    a = cam[:, k]; b = gm[:, k]; s = (a * b).sum() / max((a * a).sum(), 1e-12)
    r = np.corrcoef(a, b)[0, 1] if a.std() > 0 and b.std() > 0 else 0
    print('axis', k, 'game = %.4f x camera (uv), correlation %.3f, residual mean abs %.6f' % (s, r, np.abs(b - s * a).mean()))
