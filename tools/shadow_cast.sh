#!/bin/bash
# Build 31 smoke: launch with CastAll on (ini default), walk the fort route, log caster counts and pair time with castall 1 and 0.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-29/cast
mkdir -p $E
$L steamvr_off >/dev/null; sleep 3
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L pad "ls:0,1:3000" >/dev/null; $L pad "ls:0,1:4000" >/dev/null; sleep 2
for c in 1 0 1; do $L cmd "castall $c" >/dev/null; sleep 11; $L cmd "eyes $E/c$c_$RANDOM" >/dev/null; sleep 4; done
grep -E "castall|CPU pair" $G/WoLongVR.log | tail -8 | cut -c1-220
grep XRSTAT $G/WoLongVR.log | tail -1 | cut -c1-80; grep -c "EXCEPTION c0" $G/WoLongVR.log; grep -m1 "build 31" $G/WoLongVR.log | cut -c1-40
