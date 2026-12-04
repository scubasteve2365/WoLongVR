# gh_e2e.py <dir> <tag>...: the real Rebuilt Stereo path, end to end. Each run is 16 consecutive frames as sent to the
# headset (eyesnc: the character box at full size, both eyes) with which eye was rebuilt in each (yaw.txt column 4).
# During a steady camera spin the background slides at a steady speed, so the second difference
# |f(k-1) - 2 f(k) + f(k+1)| is the same for every frame of a clean sequence. A frame that carries an error the frames
# around it do not (a ghost in a rebuilt frame, a trail in a drawn one) stands out. Reported per eye, split by whether the
# middle frame was drawn or rebuilt, as the share of box pixels whose second difference is over 48 (any channel).
# Native runs (no eye rebuilt) give the floor. Also writes <run>_strip_<eye>.jpg: 8 frames side by side, rebuilt ones marked.
import sys, os, glob, numpy as np
from PIL import Image, ImageDraw

D = sys.argv[1]
print('| run | eye | middle frame | 2nd diff > 48 | frames |')
print('|---|---|---|---|---|')
for tag in sys.argv[2:]:
    agg = {}
    for yf in sorted(glob.glob(os.path.join(D, tag + '*_yaw.txt'))):
        run = yf[:-8]
        y = np.loadtxt(yf).reshape(-1, 4)
        reb = y[:, 3].astype(int)
        for ei, eye in enumerate('LR'):
            fs = [run + '_%02d_%s.bmp' % (k, eye) for k in range(len(y))]
            if not all(os.path.exists(f) for f in fs): continue
            ims = [np.asarray(Image.open(f).convert('RGB'), dtype=np.float32) for f in fs]
            for k in range(1, len(ims) - 1):
                sd = np.abs(ims[k - 1] - 2 * ims[k] + ims[k + 1]).max(2)
                kind = 'native' if reb[k] < 0 else ('rebuilt' if reb[k] == ei else 'drawn')
                agg.setdefault((eye, kind), []).append((sd > 48).mean() * 100)
            # strip of the first 8 frames, half size
            n = min(8, len(ims)); h, w = ims[0].shape[:2]
            strip = Image.new('RGB', (w // 2 * n, h // 2))
            for k in range(n):
                im = Image.fromarray(ims[k].astype(np.uint8)).resize((w // 2, h // 2))
                if reb[k] == ei: ImageDraw.Draw(im).rectangle([0, 0, w // 2 - 1, 12], fill=(255, 0, 255))
                strip.paste(im, (k * w // 2, 0))
            strip.save(run + '_strip_%s.jpg' % eye, quality=85)
    for (eye, kind), v in sorted(agg.items()):
        print('| %s | %s | %s | %.2f %% | %d |' % (tag, eye, kind, np.mean(v), len(v)))
