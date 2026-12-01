#!/bin/bash
# Build 62: standing still with a swaying head (headsway 1.5 deg, 0.7 Hz): native, Rebuilt Stereo, Rebuilt without the DLSS vector fix.
# Steadiness: per-frame image shift of each eye (phase correlation); a smooth sway gives a smooth sequence.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-01/sway; mkdir -p $E; rm -f $E/*
sed -i 's/^Dlss=.*/Dlss=3.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rbjit 0;headsway 1.5 0.7" >/dev/null
run() { $L cmd "$2" >/dev/null; sleep 4; $L cmd "eyesn 14 $E/$1" >/dev/null; sleep 13; }
run nat "alteye 0;rebuild 0"
run rb "rebuild 6;alteye 1;rbmvfix 1"
run rbnofix "rbmvfix 0"
run alt "rebuild 1"
$L cmd "headsway 0" >/dev/null; $L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini; $L release >/dev/null
py -3.12 -I - <<'PY'
import glob, numpy as np
from PIL import Image
E='C:/VRLab/evidence/WoLongVR/2026-12-01/sway/'
def shift(a,b):
    A=np.fft.fft2(a); B=np.fft.fft2(b); R=A*np.conj(B); R/=np.abs(R)+1e-9; r=np.fft.ifft2(R).real
    y,x=np.unravel_index(np.argmax(r),r.shape); h,w=r.shape
    if x>w//2: x-=w
    return x
for tag in ('nat','rb','rbnofix','alt'):
    for eye in 'LR':
        fs=sorted(glob.glob(E+tag+'_*_'+eye+'.bmp'))
        ims=[np.asarray(Image.open(f).convert('L'),dtype=np.float32) for f in fs]
        if len(ims)<3: print(tag, eye, 'no frames'); continue
        h,w=ims[0].shape; c=[im[h//4:3*h//4, w//4:3*w//4] for im in ims]
        s=[shift(c[i+1],c[i]) for i in range(len(c)-1)]
        d=[np.abs(ims[i+1]-ims[i]).mean() for i in range(len(ims)-1)]
        rough=np.mean(np.abs(np.diff(s,2))) if len(s)>2 else 0
        print('%-8s %s dx %s | roughness %.2f | diff %s' % (tag, eye, ' '.join('%d'%v for v in s), rough, ' '.join('%.1f'%v for v in d)))
PY
