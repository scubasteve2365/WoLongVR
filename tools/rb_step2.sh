#!/bin/bash
# Build 44: per-eye depth and motion copies at DLSS; dump both eyes and turn them into pictures.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb; mkdir -p $E
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 1" >/dev/null; sleep 12; $L cmd "rbdump $E/s2" >/dev/null; sleep 8
grep -E "REBUILD|LAB rebuild|EXCEPTION|CPU pair" $G | tail -6 | cut -c1-200
$L cmd "eyes $E/s2eyes" >/dev/null; sleep 4; $L stop >/dev/null; $L release >/dev/null
python - <<'PY'
import numpy as np
from PIL import Image
E='C:/VRLab/evidence/WoLongVR/2026-11-30/rb/s2'
for e in (0,1):
    w,h,p,f=map(int,open(E+'_d%d.txt'%e).read().split()); raw=np.fromfile(E+'_d%d.raw'%e,dtype=np.uint8)[:p*h].reshape(h,p)
    d=raw[:, :w*4].copy().view(np.float32).reshape(h,w)
    print('eye',e,'depth min %.6f max %.6f mean %.6f'%(d.min(),d.max(),d.mean()))
    v=np.clip((d-d.min())/(np.ptp(d)+1e-9),0,1); Image.fromarray((v**0.3*255).astype(np.uint8)).save(E+'_d%d.png'%e)
    w,h,p,f=map(int,open(E+'_m%d.txt'%e).read().split()); raw=np.fromfile(E+'_m%d.raw'%e,dtype=np.uint8)[:p*h].reshape(h,p)
    m=raw[:, :w*4].copy().view(np.float16).reshape(h,w,2).astype(np.float32)
    print('eye',e,'motion abs mean %.5f max %.5f'%(np.abs(m).mean(),np.abs(m).max()))
d0=np.array(Image.open(E+'_d0.png')).astype(int); d1=np.array(Image.open(E+'_d1.png')).astype(int)
print('left/right depth picture mean diff', np.abs(d0-d1).mean())
PY
