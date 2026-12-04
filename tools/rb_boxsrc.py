"""Lab: character box of a paired score dump: share and error of each pixel source (B = source view), and a 2x2 picture
(real, rebuilt, source, error). py -3.12 -I rb_boxsrc.py <prefix>"""
import sys, numpy as np
from PIL import Image
P = sys.argv[1]
def load(n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split()); raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    a = raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32); return a[:, :, ::-1] if f == 87 else a
rb, real, viz = load('_rebuilt'), load('_real'), load('_rebuiltB')
h, w = real.shape[:2]; y0, y1, x0, x1 = int(h * .40), int(h * .95), int(w * .35), int(w * .65)
d = np.abs(rb - real).max(2); bad = d > 24
r, g, b = viz[..., 0], viz[..., 1], viz[..., 2]
src = {'own': (g > 150) & (r < 40) & (b < 40), 'drawn': (r > 200) & (g < 40) & (b < 40), 'edge': (b > 200) & (r < 40) & (g < 40), 'drawnonly': (r > 200) & (g > 200) & (b < 40)}
box = np.zeros_like(bad); box[y0:y1, x0:x1] = True
for k, m in src.items():
    n = (m & box).sum()
    if n: print('%-9s share %.1f%%  off>24 among them %.1f%%  share of the box errors %.1f%%' % (k, 100 * n / box.sum(), 100 * (bad & m & box).sum() / n, 100 * (bad & m & box).sum() / max(1, (bad & box).sum())))
crop = lambda a: Image.fromarray(a[y0:y1, x0:x1].clip(0, 255).astype(np.uint8))
W, H = x1 - x0, y1 - y0
o = Image.new('RGB', (W * 2, H * 2)); o.paste(crop(real), (0, 0)); o.paste(crop(rb), (W, 0)); o.paste(crop(viz), (0, H)); o.paste(crop(np.repeat((d * 3)[..., None], 3, 2)), (W, H))
o.resize((W, H)).save(P + '_box.png')
