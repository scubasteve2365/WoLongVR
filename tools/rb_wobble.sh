#!/bin/bash
# Build 61: frame-to-frame wobble of one eye in Rebuilt Stereo, standing still, DLSS Performance (as Steve), jitter sign 0 / +1 / -1, and native.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-30/wob; mkdir -p $E; rm -f $E/*
sed -i 's/^Dlss=.*/Dlss=3.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
sleep 3; $L cmd "eyesn 12 $E/nat" >/dev/null; sleep 12
$L cmd "rebuild 6;alteye 1" >/dev/null; sleep 4
for s in 0 1 -1; do $L cmd "rbjit $s" >/dev/null; sleep 2; $L cmd "eyesn 12 $E/j$s" >/dev/null; sleep 12; done
$L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini; $L release >/dev/null
python - <<'PY'
import glob, numpy as np
from PIL import Image
E='C:/VRLab/evidence/WoLongVR/2026-11-30/wob/'
for tag in ('nat','j0','j1','j-1'):
    for eye in 'LR':
        fs=sorted(glob.glob(E+tag+'_*_'+eye+'.bmp'))
        ims=[np.asarray(Image.open(f).convert('L'),dtype=np.float32) for f in fs]
        d=[np.abs(ims[i+1]-ims[i]).mean() for i in range(len(ims)-1)]
        print('%-4s %s frames %d  frame-to-frame mean abs %s' % (tag, eye, len(ims), ' '.join('%.2f'%x for x in d)))
PY
