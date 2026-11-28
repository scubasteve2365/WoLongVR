#!/bin/bash
# Build 28 lab: at the fort cliff, tilt the head down (fakepitch) and dump eyes, to see Steve's hard shadow line.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-28/near
mkdir -p $E
$L steamvr_off >/dev/null; sleep 3
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L pad "ls:0,1:3000" >/dev/null; $L pad "ls:0,1:4000" >/dev/null; $L pad "ls:-1,0.3:1200 ls:0,1:2500" >/dev/null; $L pad "ls:0,-1:2500 ls:1,-0.3:1200" >/dev/null; sleep 2
shot() { $L cmd "eyes $E/$1" >/dev/null; sleep 4; }
$L cmd "fakepitch -50" >/dev/null; sleep 2
$L cmd "nearlog 30" >/dev/null; sleep 2
for m in 0 2 1 0 2; do $L cmd "shadownear $m" >/dev/null; sleep 2; shot "m${m}_$RANDOM"; done
$L cmd "fakepitch 0" >/dev/null; sleep 2; $L cmd "shadownear 0" >/dev/null; sleep 2; shot lvl_m0; $L cmd "shadownear 2" >/dev/null; sleep 2; shot lvl_m2
sleep 3; grep -E "NEAR " $G/WoLongVR.log | head -30 | cut -c1-160; grep NEARZ $G/WoLongVR.log | tail -2
grep XRSTAT $G/WoLongVR.log | tail -1 | cut -c1-80; grep -c "EXCEPTION c0" $G/WoLongVR.log
