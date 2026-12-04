#!/bin/bash
# Build 68 lab: which part blurs Matched while moving at 72 Hz? configs "rbmvfix rbmvcopy": 0 1 (Game's), 4 1 (Matched), 4 0 (Matched for DLSS only), 2 0 (camera only for DLSS only).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/blur72; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=4.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
for r in a b; do for c in "0 1" "4 1" "4 0" "2 0"; do set -- $c; n=m$1c$2$r
  $L cmd "rbmvfix $1;rbmvcopy $2" >/dev/null; sleep 2
  ($L pad "rs:0.3,0:3000" >/dev/null &); sleep 1.5; $L cmd "eyes $E/turn_$n" >/dev/null; sleep 4
  $L cmd "headsway 6 0.5" >/dev/null; sleep 2; $L cmd "eyes $E/sway_$n" >/dev/null; sleep 4; $L cmd "headsway 0" >/dev/null; sleep 1
done; done
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
cd $E && py -3.12 -c "
from PIL import Image; import numpy as np, glob
for f in sorted(glob.glob('*.bmp')):
    if 'hud' in f or 'menu' in f: continue
    a=np.asarray(Image.open(f).convert('L'),dtype=np.float32); h,w=a.shape; c=a[h//3:2*h//3,w//3:2*w//3]
    print(f, '%.2f'%np.abs(np.diff(c,axis=1)).mean())"
