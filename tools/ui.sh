#!/bin/bash
# ui.sh <name>: dump eyes + UI plane, write a small jpg of left eye and UI side by side, delete the bmps.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-12-05/b82b
$L cmd "eyes $E/$1" >/dev/null; sleep 4
python -c "
from PIL import Image
a=Image.open('$E/$1_L.bmp').convert('RGB').resize((640,556));u=Image.open('$E/$1_hudw.bmp').convert('RGB');u=u.resize((640,int(640*u.size[1]/u.size[0])))
o=Image.new('RGB',(1280,max(556,u.size[1])));o.paste(a,(0,0));o.paste(u,(640,0));o.save('$E/$1.jpg',quality=80)"
rm -f $E/$1_*.bmp; echo $E/$1.jpg
