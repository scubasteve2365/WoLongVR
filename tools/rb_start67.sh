#!/bin/bash
# Build 67: start in Rebuilt Stereo (as Steve does), through the title, Continue and the lore cards; then DLSS constants
# while still, head turning and stick turning.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-03/s67; mkdir -p $E; rm -f $E/*
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=4.000/' $G/WoLongVR.ini
$L steamvr_off >/dev/null; sleep 3
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null
$L cmd "eyesn 6 $E/menu" >/dev/null; sleep 2
$L pad "wait:800 start:200 wait:1500 a:250" > /dev/null
for k in 1 2 3 4; do sleep 3; $L cmd "eyes $E/card$k" >/dev/null; done
sleep 8
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 10
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L cmd "slconst 4" >/dev/null; sleep 2
$L cmd "headsway 8 1.0" >/dev/null; sleep 2; $L cmd "slconst 4" >/dev/null; sleep 2; $L cmd "headsway 0" >/dev/null
($L pad "rs:0.4,0:4000" >/dev/null &); sleep 1.5; $L cmd "slconst 4" >/dev/null; sleep 4
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
grep -E 'VOID|HUDPATH|STEREO|SLC2P|crash|REBUILD shader' $G/WoLongVR.log | cut -c1-250
