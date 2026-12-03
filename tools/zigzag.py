"""Lab: per-frame horizontal image step of each eye (phase correlation, sub-pixel, centre region) against the step the
submitted head yaw predicts (k px per radian, fitted on all runs of the tag). Residual = image error the runtime cannot fix.
zigzag.py <dir> <tag>..."""
import sys, os, glob, numpy as np
from PIL import Image
def shift(a, b):
    win = np.outer(np.hanning(a.shape[0]), np.hanning(a.shape[1])); a = (a - a.mean()) * win; b = (b - b.mean()) * win
    R = np.fft.fft2(a) * np.conj(np.fft.fft2(b)); R /= np.abs(R) + 1e-9; r = np.fft.ifft2(R).real
    iy, ix = np.unravel_index(np.argmax(r), r.shape); h, w = r.shape
    l, c, rr = r[iy, (ix - 1) % w], r[iy, ix], r[iy, (ix + 1) % w]; d = l - 2 * c + rr
    return (ix if ix <= w // 2 else ix - w) + (0.5 * (l - rr) / d if d else 0)
D = sys.argv[1]
for tag in sys.argv[2:]:
    for ei, eye in enumerate('LR'):
        S = []; Y = []; per = []
        for run in sorted(set(os.path.basename(f).split('_')[0] for f in glob.glob(D + '/' + tag + '*_' + eye + '.bmp'))):
            fs = sorted(glob.glob(D + '/' + run + '_*_' + eye + '.bmp'))
            yaw = np.loadtxt(D + '/' + run + '_yaw.txt')[:, 1 + ei]
            ims = [np.asarray(Image.open(f).convert('L'), dtype=np.float32) for f in fs]
            h, w = ims[0].shape; c = [im[h // 4:3 * h // 4, w // 4:3 * w // 4] for im in ims]
            s = np.array([shift(c[i + 1], c[i]) for i in range(len(c) - 1)]) * 4
            dy = np.diff(yaw)[:len(s)]
            S += list(s); Y += list(dy); per.append((run, s, dy))
        S = np.array(S); Y = np.array(Y); k = (S * Y).sum() / max((Y * Y).sum(), 1e-12)
        res_all = []
        for run, s, dy in per:
            res = s - k * dy; res_all += list(np.abs(res))
            print('%-4s %s %-5s residual %s' % (tag, eye, run, ' '.join('%+.1f' % v for v in res)))
        print('%-4s %s  k %.0f px/rad, mean |step| %.2f px, mean |residual| %.2f px' % (tag, eye, k, np.abs(S).mean(), np.mean(res_all)))
