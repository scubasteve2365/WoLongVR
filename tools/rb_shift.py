"""Lab: sub-pixel shift between the rebuilt and the real eye (rbscore dump), by phase correlation per region. rb_shift.py <prefix>"""
import sys, numpy as np
P = sys.argv[1]
def load(n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32).mean(2)
a, b = load('_rebuilt'), load('_real')
def shift(x, y):
    X = np.fft.fft2(x); Y = np.fft.fft2(y); R = X * np.conj(Y); R /= np.abs(R) + 1e-9; r = np.fft.ifft2(R).real
    iy, ix = np.unravel_index(np.argmax(r), r.shape); h, w = r.shape
    def sub(c, m, n):  # parabolic refine
        l, cc, rr = r[(iy - (m == 0)) % h, (ix - (m == 1)) % w], r[iy, ix], r[(iy + (m == 0)) % h, (ix + (m == 1)) % w]
        d = l - 2 * cc + rr; return c + (0.5 * (l - rr) / d if d else 0)
    dx = sub(ix if ix <= w // 2 else ix - w, 1, w); dy = sub(iy if iy <= h // 2 else iy - h, 0, h)
    return dx, dy
h, w = a.shape
for name, (y0, y1, x0, x1) in {'centre': (h//4, 3*h//4, w//4, 3*w//4), 'left': (h//4, 3*h//4, w//16, w//3), 'right': (h//4, 3*h//4, 2*w//3, 15*w//16), 'top': (h//16, h//3, w//4, 3*w//4), 'bottom': (2*h//3, 15*h//16, w//4, 3*w//4)}.items():
    dx, dy = shift(a[y0:y1, x0:x1], b[y0:y1, x0:x1]); print('%-7s rebuilt is shifted %+.2f px x, %+.2f px y from the real eye' % (name, dx, dy))
