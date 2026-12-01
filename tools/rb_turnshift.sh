#!/bin/bash
# Build 61: per-frame image shift of each eye during a steady right-stick turn: native, Rebuilt Stereo, Rebuilt without the DLSS vector fix.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-30/ts; mkdir -p $E; rm -f $E/*
sed -i 's/^Dlss=.*/Dlss=3.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rbjit 0" >/dev/null
run() { $L cmd "$2" >/dev/null; sleep 3; ($L pad "rs:0.25,0:6000" >/dev/null &); sleep 2; $L cmd "eyesn 12 $E/$1" >/dev/null; sleep 12; }
run nat "alteye 0;rebuild 0"
run rb "rebuild 6;alteye 1;rbmvfix 1"
run rbnofix "rbmvfix 0"
$L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini; $L release >/dev/null
python - <<'PY'
import glob, numpy as np
from PIL import Image
E='C:/VRLab/evidence/WoLongVR/2026-11-30/ts/'
def shift(a,b):
    A=np.fft.fft2(a); B=np.fft.fft2(b); R=A*np.conj(B); R/=np.abs(R)+1e-9; r=np.fft.ifft2(R).real
    y,x=np.unravel_index(np.argmax(r),r.shape); h,w=r.shape
    if x>w//2: x-=w
    if y>h//2: y-=h
    return x,y
for tag in ('nat','rb','rbnofix'):
    for eye in 'LR':
        fs=sorted(glob.glob(E+tag+'_*_'+eye+'.bmp'))
        ims=[np.asarray(Image.open(f).convert('L'),dtype=np.float32) for f in fs]
        h,w=ims[0].shape; c=[im[h//4:3*h//4, w//4:3*w//4] for im in ims]
        s=[shift(c[i+1],c[i])[0] for i in range(len(c)-1)]
        print('%-8s %s dx per frame: %s' % (tag, eye, ' '.join('%d'%v for v in s)))
PY
