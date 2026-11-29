import sys
from PIL import Image, ImageStat
im = Image.open(sys.argv[1]).convert('L'); w, h = im.size; hw = w // 2
print('%.0f' % ImageStat.Stat(im.crop((int(hw*0.2), int(h*0.6), int(hw*0.8), int(h*0.95)))).mean[0])
