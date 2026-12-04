#!/bin/bash
# Build 71 smoke: Rebuilt Stereo from the ini, 72 Hz, DLSS Performance; Test tab, Rebuilt outline row Off then On; spins; no exceptions.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/b72; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=3.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L key insert 120 >/dev/null; sleep 1.5
for t in 1 2 3; do $L pad "rb:100 wait:700" >/dev/null; done
$L pad "down:100 wait:700" >/dev/null; $L pad "right:100 wait:800" >/dev/null
$L cmd "eyes $E/menu_off" >/dev/null; sleep 4
$L pad "right:100 wait:800" >/dev/null; $L pad "right:100 wait:800" >/dev/null; $L cmd "eyes $E/menu_on" >/dev/null; sleep 4
$L key insert 120 >/dev/null; sleep 2
for k in 1 2; do $L pad "rs:0.7,0:3000" >/dev/null; sleep 1; done; $L cmd "eyes $E/spin" >/dev/null; sleep 4
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
grep -E "build 72|STEREO|MENU|FOCUS|EXCEPTION" $G/WoLongVR.log | tail -12 | cut -c1-170
echo "exceptions $(grep -c 'EXCEPTION c0' $G/WoLongVR.log)"
cd $E && py -3.12 -c "
from PIL import Image; import glob
for f in glob.glob('menu_*_menu.bmp'): Image.open(f).convert('RGB').save(f[:-4]+'.png')"
ls $E
