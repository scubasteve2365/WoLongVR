#!/bin/bash
# Build 67: lore card in Rebuilt Stereo; which alternate draws carry the card UI (altwhite 0..3), black and white HUD dumps each.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-03/card; mkdir -p $E; rm -f $E/*
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=4.000/' $G/WoLongVR.ini
$L steamvr_off >/dev/null; sleep 3
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; sleep 2
$L pad "wait:800 start:200 wait:1500 a:250" > /dev/null
sleep 2
for r in 1 2; do for m in 0 1 2 3; do $L cmd "altwhite $m" >/dev/null; sleep 1.2; $L cmd "eyes $E/r${r}m$m" >/dev/null; sleep 0.8; done; done
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
grep -E 'VOID|ALTUI|HUDPATH' $G/WoLongVR.log | cut -c1-200
cd $E; py -3.12 -c "
from PIL import Image; import numpy as np, glob
for f in sorted(glob.glob('*_hud*.bmp')):
    a=np.asarray(Image.open(f).convert('RGB'),dtype=np.float32); print(f,'mean %.1f'%a.mean())"
