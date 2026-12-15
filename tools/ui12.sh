#!/bin/bash
# ui12.sh <name>: dump eyes + UI plane, jpg of left eye, right eye and UI side by side (2026-12-12 Aoye glare), delete the bmps.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-12-12/aoye; mkdir -p $E
$L cmd "eyes $E/$1" >/dev/null; touch games/WoLongVR/session_lock.json; sleep 4
py -3.12 -c "
from PIL import Image
import os
E,n='$E','$1'
ims=[Image.open(f'{E}/{n}_{s}.bmp').convert('RGB') for s in ('L','R')]
st=[sum(i.convert('L').resize((64,64)).getdata())/4096 for i in ims]
ims=[i.resize((640,int(640*i.size[1]/i.size[0]))) for i in ims]
if os.path.exists(f'{E}/{n}_hudw.bmp'):
  u=Image.open(f'{E}/{n}_hudw.bmp').convert('RGB');ims.append(u.resize((640,int(640*u.size[1]/u.size[0]))))
o=Image.new('RGB',(640*len(ims),max(i.size[1] for i in ims)))
for k,i in enumerate(ims): o.paste(i,(640*k,0))
o.save(f'{E}/{n}.jpg',quality=80); print(f'{E}/{n}.jpg mean luma L %.1f R %.1f'%tuple(st))"
rm -f $E/$1_*.bmp
