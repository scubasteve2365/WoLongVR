# br.py <look jpg>: ground brightness in front of the character, left eye and right eye (about 37 shadow, 130 gone).
import sys
from PIL import Image, ImageStat
im = Image.open(sys.argv[1]).convert('L'); w, h = im.size; hw = w // 2
f = lambda x0: ImageStat.Stat(im.crop((x0 + int(hw*0.2), int(h*0.6), x0 + int(hw*0.8), int(h*0.95)))).mean[0]
print('%.0f %.0f' % (f(0), f(hw)) if len(sys.argv) > 2 else '%.0f' % max(f(0), f(hw)))
