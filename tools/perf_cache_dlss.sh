#!/bin/bash
# Build 36: GPU per draw with the shadow cache fix on and off at the boulder; then a launch with DLSS Ultra Performance.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; T=games/WoLongVR/tools; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; INI=$G/WoLongVR.ini
sed -i '/^ShadowProbes=/d' $INI
bash $T/fort_start.sh >/dev/null || exit 1
$L cmd "fakepitch -25" >/dev/null
$L pad "ls:0,1:3000 ls:0,1:4000 wait:500" >/dev/null; $L pad "rs:-1,0:700 wait:300 ls:0,1:2000 wait:500" >/dev/null
for c in 3 0 3 0; do $L cmd "cachefix $c" >/dev/null; sleep 21; echo "== cachefix $c"; grep -E "THREADS|CPU pair" $G/WoLongVR.log | tail -4 | sed -E 's/^ *[0-9.]+ //' | cut -c1-110; done
$L stop >/dev/null; sleep 5
sed -i 's/^Dlss=.*/Dlss=4/' $INI
$L launch >/dev/null; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 10
echo "== DLSS ultra performance: running $($L running)"; grep -E "BASELINE|GAMESET|EXCEPTION|DLSS|HIST|XR ring" $G/WoLongVR.log | head -12 | cut -c1-200; tail -4 $G/WoLongVR.log | cut -c1-200
$L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2/' $INI
