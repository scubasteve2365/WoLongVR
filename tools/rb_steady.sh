#!/bin/bash
# Build 63: DLSS steadiness in Rebuilt Stereo with a swaying head, per vector fix variant. For each eye, consecutive frames are
# aligned by their global shift and the leftover difference measured (a steady picture leaves little).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-01/st; mkdir -p $E; rm -f $E/*
sed -i 's/^Dlss=.*/Dlss=3.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rbjit 0;headsway 2 0.8" >/dev/null
run() { $L cmd "$2" >/dev/null; sleep 4; $L cmd "eyesn 14 $E/$1" >/dev/null; sleep 13; }
run nat "alteye 0;rebuild 0"
run f0 "rebuild 6;alteye 1;rbmvfix 0"
run f1 "rbmvfix 1"
run f2 "rbmvfix 2"
run f3 "rbmvfix 3;rbobj 1"
$L cmd "headsway 0;rbobj 2" >/dev/null; $L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini; $L release >/dev/null
py -3.12 -I - <<'PY'
import glob, numpy as np
from PIL import Image
E='C:/VRLab/evidence/WoLongVR/2026-12-01/st/'
def align_resid(a,b):
    A=np.fft.fft2(a); B=np.fft.fft2(b); R=A*np.conj(B); R/=np.abs(R)+1e-9; r=np.fft.ifft2(R).real
    y,x=np.unravel_index(np.argmax(r),r.shape); h,w=r.shape
    if x>w//2: x-=w
    if y>h//2: y-=h
    bb=np.roll(np.roll(b,y,0),x,1)
    return np.abs(a-bb)[16:-16,16:-16].mean()
for tag in ('nat','f0','f1','f2','f3'):
    for eye in 'LR':
        fs=sorted(glob.glob(E+tag+'_*_'+eye+'.bmp'))
        ims=[np.asarray(Image.open(f).convert('L'),dtype=np.float32) for f in fs]
        if len(ims)<3: print(tag,eye,'none'); continue
        h,w=ims[0].shape; c=[im[h//4:3*h//4, w//4:3*w//4] for im in ims]
        r=[align_resid(c[i+1],c[i]) for i in range(len(c)-1)]
        print('%-4s %s residual mean %.2f | %s' % (tag, eye, np.mean(r), ' '.join('%.1f'%v for v in r)))
PY
