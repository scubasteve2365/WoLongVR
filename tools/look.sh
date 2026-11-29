#!/bin/bash
# look.sh <name> ["pad steps"]: optional pad move, then dump the eyes and make a small left+right jpg.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-11-29/look; mkdir -p $E
[ -n "$2" ] && $L pad "$2" >/dev/null
sleep 1; $L cmd "eyes $E/$1" >/dev/null; sleep 4
python -c "
from PIL import Image
a=Image.open('$E/$1_L.bmp').convert('RGB');b=Image.open('$E/$1_R.bmp').convert('RGB');w,h=a.size
o=Image.new('RGB',(w//2,h//4));o.paste(a.resize((w//4,h//4)),(0,0));o.paste(b.resize((w//4,h//4)),(w//4,0));o.save('$E/$1.jpg',quality=85)"
echo $E/$1.jpg
