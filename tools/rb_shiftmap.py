"""Lab: per-tile sub-pixel shift (x,y) of the rebuilt eye against the real eye, 5x5 grid. rb_shiftmap.py <prefix>"""
import sys, numpy as np
P = sys.argv[1]
def load(n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32).mean(2)
a, b = load('_rebuilt'), load('_real')
def shift(x, y):
    x = x - x.mean(); y = y - y.mean(); win = np.outer(np.hanning(x.shape[0]), np.hanning(x.shape[1])); x *= win; y *= win
    X = np.fft.fft2(x); Y = np.fft.fft2(y); R = X * np.conj(Y); R /= np.abs(R) + 1e-9; r = np.fft.ifft2(R).real
    iy, ix = np.unravel_index(np.argmax(r), r.shape); h, w = r.shape
    def ref(c, axis):
        if axis: l, cc, rr = r[iy, (ix - 1) % w], r[iy, ix], r[iy, (ix + 1) % w]
        else: l, cc, rr = r[(iy - 1) % h, ix], r[iy, ix], r[(iy + 1) % h, ix]
        d = l - 2 * cc + rr; return c + (0.5 * (l - rr) / d if d else 0)
    return ref(ix if ix <= w // 2 else ix - w, 1), ref(iy if iy <= h // 2 else iy - h, 0), r.max()
h, w = a.shape; n = 5; th, tw = h // n, w // n
for j in range(n):
    row = []
    for i in range(n):
        dx, dy, pk = shift(a[j*th:(j+1)*th, i*tw:(i+1)*tw], b[j*th:(j+1)*th, i*tw:(i+1)*tw])
        row.append('%+5.2f,%+5.2f%s' % (dx, dy, '' if pk > 0.05 else '?'))
    print('  '.join(row))
