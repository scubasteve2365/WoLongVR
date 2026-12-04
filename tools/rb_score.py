"""Lab: score a rebuilt eye against the real eye (rbscore dump). py -3.12 -I rb_score.py <path prefix>"""
import sys, numpy as np
from PIL import Image
P = sys.argv[1]
def load(n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split())
    raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    a = raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)
    return a[:, :, ::-1] if f == 87 else a  # BGRA -> RGB
import os
rb, real, src = load('_rebuilt'), load('_real'), load('_src')
rbB = load('_rebuiltB') if os.path.exists(P + '_rebuiltB.txt') else None
def score(a, b, name):
    d = np.abs(a - b).max(axis=2); mse = ((a - b) ** 2).mean()
    print('%-22s mean abs %.2f  off>24 %.2f%%  off>64 %.2f%%  PSNR %.2f dB' % (name, d.mean(), (d > 24).mean() * 100, (d > 64).mean() * 100, 10 * np.log10(255 ** 2 / max(mse, 1e-9))))
score(rb, real, 'rebuilt A vs real'); score(src, real, 'left (unmoved) vs real')
if rbB is not None: score(rbB, real, 'rebuilt B vs real')
h, w = real.shape[:2]
# build 70: the character box (third person: centre, lower half), where Steve sees ghosting while the camera spins
by0, by1, bx0, bx1 = int(h * 0.40), int(h * 0.95), int(w * 0.35), int(w * 0.65)
score(rb[by0:by1, bx0:bx1], real[by0:by1, bx0:bx1], 'character box A')
if rbB is not None: score(rbB[by0:by1, bx0:bx1], real[by0:by1, bx0:bx1], 'character box B')
out = np.concatenate([src, rb, real], 1).clip(0, 255).astype(np.uint8)
Image.fromarray(out).resize((w * 3 // 4, h // 4)).save(P + '_cmp.jpg', quality=85)
err = (np.abs(rb - real).max(axis=2) * 3).clip(0, 255).astype(np.uint8)
Image.fromarray(err).resize((w // 4, h // 4)).save(P + '_err.png')
