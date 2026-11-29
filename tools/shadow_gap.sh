#!/bin/bash
# Build 30 lab: at the fort cliff, stretch the pair (eyegap) so the update side refits and re-registers shadows inside
# the pair like on GPU-bound RigA, then compare the shadow modes 0 (game), 2 (build 29, z held), 3 (build 30, x y z held).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-29/gap
mkdir -p $E
$L steamvr_off >/dev/null; sleep 3
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L pad "ls:0,1:3000" >/dev/null; $L pad "ls:0,1:4000" >/dev/null; $L pad "ls:-1,0.3:1200 ls:0,1:2500" >/dev/null; $L pad "ls:0,-1:2500 ls:1,-0.3:1200" >/dev/null; sleep 2
shot() { $L cmd "eyes $E/$1" >/dev/null; sleep 4; }
$L cmd "fakepitch -50" >/dev/null; sleep 2
for g in 0 14; do
  $L cmd "eyegap $g" >/dev/null; sleep 6
  for m in 0 2 3; do $L cmd "shadownear $m" >/dev/null; sleep 2; for k in 1 2 3; do shot "g${g}_m${m}_$k"; done; done
done
$L cmd "nearlog 16" >/dev/null; sleep 2
$L cmd "eyegap 0" >/dev/null; $L cmd "fakepitch 0" >/dev/null; $L cmd "shadownear 3" >/dev/null; sleep 6
grep -E "NEAR " $G/WoLongVR.log | tail -16 | cut -c1-220; grep -E "NEARZ|shadow fits" $G/WoLongVR.log | tail -24 | cut -c1-260
grep XRSTAT $G/WoLongVR.log | tail -1 | cut -c1-80; grep -c "EXCEPTION c0" $G/WoLongVR.log
