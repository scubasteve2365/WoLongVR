#!/bin/bash
# Build 68 at 72 Hz (Steve's rate): Rebuilt Stereo + DLSS Ultra Performance, Matched (4) against Game's (0), standing, stick turn, head sway.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/res72; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=4.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
for m in 4 0 4 0; do
  $L cmd "rbmvfix $m" >/dev/null; sleep 3; $L cmd "eyes $E/still_m$m" >/dev/null; sleep 4
  ($L pad "rs:0.3,0:3000" >/dev/null &); sleep 1.5; $L cmd "eyes $E/turn_m$m" >/dev/null; sleep 4
  $L cmd "headsway 6 0.5" >/dev/null; sleep 2; $L cmd "eyes $E/sway_m$m" >/dev/null; sleep 4; $L cmd "headsway 0" >/dev/null; sleep 1
done
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
py -3.12 games/WoLongVR/tools/nullhz.py 144
grep -E "XRSTAT" $G/WoLongVR.log | tail -2 | cut -c1-90
cd $E && py -3.12 -c "
from PIL import Image; import numpy as np, glob
for f in sorted(glob.glob('*_L.bmp'))+sorted(glob.glob('*_R.bmp')):
    a=np.asarray(Image.open(f).convert('L'),dtype=np.float32); h,w=a.shape; c=a[h//3:2*h//3,w//3:2*w//3]
    print(f, 'sharpness %.2f'%np.abs(np.diff(c,axis=1)).mean())"
