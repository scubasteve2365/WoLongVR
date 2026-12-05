#!/bin/bash
# Build 76 second lab run (caller holds the lock): Theater entry 5 with Cutscenes Screen (headset window shots), 3D for a
# moment, back to Screen; then title, Continue, rest menu and level up screen coverage, effect lists after Theater.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/b76b; mkdir -p $E
VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"; HS="py -3.12 games/WoLongVR/tools/headset_shot.py"
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
: > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; $L launch >/dev/null || exit 1
for i in $(seq 1 30); do sleep 2; grep -q "VOID on" $G/WoLongVR.log && break; done; sleep 8
$L pad "wait:1000 a:200 wait:1500" >/dev/null
for i in $(seq 1 40); do sleep 2; grep -q "VOID off" $G/WoLongVR.log && break; done; sleep 3
$L pad "wait:1000 a:200 wait:4000" >/dev/null; "$VRC" --hidedashboard >/dev/null 2>&1
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
for i in 2 3 4 5; do $L pad "down:100 wait:500" >/dev/null; done
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null; T0=$(date +%s)
sleep 10; $HS $E/scr_1.png >/dev/null 2>&1; sleep 8; $HS $E/scr_2.png >/dev/null 2>&1
$L cmd "cutview 1" >/dev/null; sleep 4; $HS $E/3d_1.png >/dev/null 2>&1
$L cmd "cutview 0" >/dev/null; sleep 4; $HS $E/scr_3.png >/dev/null 2>&1
while [ $(( $(date +%s) - T0 )) -lt 85 ]; do sleep 2; done
cp $G/WoLongVR.log $E/theater.log
$L pad "b:150 wait:1500 b:150 wait:1500 b:150 wait:3000" >/dev/null
echo "title Continue after Theater is not automated (cursor position unknown): stop"; $L stop >/dev/null; exit 0
sleep 45; $L pad "wait:1000 a:200 wait:3000" >/dev/null; sleep 20
$HS $E/world.png >/dev/null 2>&1
step() { sleep 3; $HS $E/$1.png >/dev/null 2>&1; sleep 5; grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers.*" | sed "s/^/$1: /"; }
$L pad "wait:500 ls:0,0.6:900 wait:1500" >/dev/null
$L pad "rt:300 wait:5000" >/dev/null; step lv1_rest
$L pad "a:200 wait:4000" >/dev/null; step lv2_a
$L pad "b:200 wait:2500 down:150 wait:800 a:200 wait:4000" >/dev/null; step lv3_down_a
$L pad "b:200 wait:2000 b:200 wait:2000 b:200 wait:3000" >/dev/null; step lv4_back
cp $G/WoLongVR.log $E/after.log
$L stop >/dev/null; sleep 2; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
grep -E "CUTSCENE|MENU|LAB|RATE cutscene|VOID" $E/after.log | cut -c1-140 | tail -20
grep -E "FIX8" $E/after.log | sed -E 's/\| effect list begins.*//; s/FIX8 bits.*effect camera/FIX8 effect camera/' | tail -3
