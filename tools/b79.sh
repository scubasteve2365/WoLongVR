#!/bin/bash
# Build 79 lab run (takes the lock): launch 1 Theater entry 1 (video) then entry 5 (in-engine) with headset shots;
# launch 2 Continue at the fort, look up, eye dumps native then Rebuilt (alteye 1) for the sky check.
cd /c/VRLab; bash games/WoLongVR/tools/lock.sh take || exit 9
L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/b79
VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"; HS="py -3.12 games/WoLongVR/tools/headset_shot.py"
$L deploy 2>&1 | grep -c OK
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null; : > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; $L launch >/dev/null || { bash games/WoLongVR/tools/lock.sh drop; exit 9; }
for i in $(seq 1 30); do sleep 2; grep -q "VOID on" $G/WoLongVR.log && break; done; sleep 8
$L pad "wait:1000 a:200 wait:1500" >/dev/null
for i in $(seq 1 40); do sleep 2; grep -q "VOID off" $G/WoLongVR.log && break; done; sleep 3
$L pad "wait:1000 a:200 wait:4000" >/dev/null; "$VRC" --hidedashboard >/dev/null 2>&1
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null
sleep 8; $HS $E/v1.png >/dev/null 2>&1; sleep 6; $HS $E/v2.png >/dev/null 2>&1; sleep 10; $HS $E/v3.png >/dev/null 2>&1
cp $G/WoLongVR.log $E/video.log
$L pad "b:150 wait:2500" >/dev/null; sleep 2; $HS $E/after_b.png >/dev/null 2>&1
$L pad "b:150 wait:2500" >/dev/null; $HS $E/after_b2.png >/dev/null 2>&1
cp $G/WoLongVR.log $E/theater.log
$L stop >/dev/null; sleep 5
# launch 2: world
$L launch >/dev/null || { bash games/WoLongVR/tools/lock.sh drop; exit 9; }
sleep 20; $L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" >/dev/null
"$VRC" --hidedashboard >/dev/null 2>&1; sleep 15; $L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L pad "rs:0,0.9:500 wait:1500" >/dev/null
$L cmd "eyes $E/sky_nat" >/dev/null; sleep 4; $HS $E/sky_nat_hs.png >/dev/null 2>&1
$L cmd "alteye 1" >/dev/null; sleep 3; $L cmd "eyes $E/sky_rb" >/dev/null; sleep 4; $HS $E/sky_rb_hs.png >/dev/null 2>&1
$L pad "rs:0,-0.9:1000 wait:1500" >/dev/null
$L cmd "eyes $E/sky_rb2" >/dev/null; sleep 4; $L cmd "alteye 0" >/dev/null; sleep 3; $L cmd "eyes $E/sky_nat2" >/dev/null; sleep 4
cp $G/WoLongVR.log $E/world.log
$L stop >/dev/null; sleep 2; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo B79-DONE
grep -E "CUTSCENE|RATE cutscene|VOID|WATCHDOG" $E/theater.log | cut -c1-140 | tail -20
