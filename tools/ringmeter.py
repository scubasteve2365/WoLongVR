# ringmeter.py <folder> <prefix>: mean brightness of the ground in front of the character, per eye dump (left, right).
import sys, glob, os
from PIL import Image, ImageStat
d, p = sys.argv[1], sys.argv[2]
for f in sorted(glob.glob(os.path.join(d, p + '_*_L.bmp'))):
    out = []
    for e in ('L', 'R'):
        im = Image.open(f[:-5] + e + '.bmp').convert('L'); w, h = im.size
        box = (int(w * 0.20), int(h * 0.55), int(w * 0.70), int(h * 0.80))
        out.append(ImageStat.Stat(im.crop(box)).mean[0])
    print(os.path.basename(f)[:-6], '%.1f %.1f' % tuple(out))
