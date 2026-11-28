#!/bin/bash
# Build 28 lab: drive to the fort cliff (Steve's flat picture 2026-11-28) and dump the left eye with each test toggle.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-28/bis
mkdir -p $E
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L pad "ls:0,1:3000" >/dev/null; $L pad "ls:0,1:4000" >/dev/null; $L pad "ls:-1,0.3:1200 ls:0,1:2500" >/dev/null; $L pad "ls:0,-1:2500 ls:1,-0.3:1200" >/dev/null; sleep 2
shot() { $L cmd "eyes $E/$1" >/dev/null; sleep 4; }
shot base
for t in "decoupled 0|decoupled 1" "mono 1|mono 0" "hist 0|hist 15" "gpucull 1|gpucull 0" "fix8 0|fix8 30" "cullnarrow 1|cullnarrow 0" "shadowflat 0|shadowflat 1" "lensfields 0|lensfields 1" "fromgame 0|fromgame 1"; do
  on="${t%%|*}"; off="${t##*|}"; $L cmd "$on" >/dev/null; sleep 3; shot "$(echo $on | tr ' ' '_')"; $L cmd "$off" >/dev/null; sleep 2
done
shot base2
grep -c "EXCEPTION c0" $G/WoLongVR.log
