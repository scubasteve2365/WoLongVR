#!/bin/bash
# Build 68: Steve's setup (Rebuilt Stereo from the ini, DLSS Ultra Performance): into the world, open the menu and go to the
# Test tab (build 67 crashed there), then eye pictures with Rebuilt motion Matched (4), Game's (0) and Native, standing still.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/res68; mkdir -p $E; rm -f $E/*
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=4.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "eyes $E/m4" >/dev/null; sleep 4
$L cmd "rbmvfix 0" >/dev/null; sleep 3; $L cmd "eyes $E/m0" >/dev/null; sleep 4; $L cmd "rbmvfix 4" >/dev/null
$L cmd "alteye 0" >/dev/null; sleep 3; $L cmd "eyes $E/nat" >/dev/null; sleep 4; $L cmd "alteye 1" >/dev/null; sleep 2
$L key insert 120 >/dev/null; sleep 1.5
for t in 1 2 3 4 5 6; do $L pad "rb:100 wait:700" >/dev/null; done
$L cmd "eyes $E/menu" >/dev/null; sleep 4; $L key insert 120 >/dev/null; sleep 2
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
grep -E "STEREO|HIST bits|EXCEPTION|crash|MENU" $G/WoLongVR.log | tail -8 | cut -c1-160
cd $E && py -3.12 -c "
from PIL import Image; import numpy as np, glob
for f in sorted(glob.glob('*_L.bmp')):
    a=np.asarray(Image.open(f).convert('L'),dtype=np.float32); h,w=a.shape; c=a[h//3:2*h//3,w//3:2*w//3]
    print(f, a.shape, 'sharpness %.2f'%np.abs(np.diff(c,axis=1)).mean())
    Image.open(f).convert('RGB').crop((w//3,h//3,2*w//3,2*h//3)).save(f[:-4]+'_c.png')"
