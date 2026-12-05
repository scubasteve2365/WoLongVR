#!/bin/bash
# Build 84 lab run (entry 2: a video that turns in-engine): Theater entry 5 on the Screen with cutscene smoothing: in-between dumps (Motion, Blend), stats; the
# menu's new Experimental tab (menu panel dumps); then the scene end, title, Continue, world at 72. Steve's ini.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/b86; mkdir -p $E
VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"; HS="py -3.12 games/WoLongVR/tools/headset_shot.py"
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before; tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-05/riga_20261205_164545_WoLongVR.ini | sed 's/^Picture=.*/Picture=1.000/; s/^CutsceneView=.*/CutsceneView=0.000/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null; : > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; if ! $L launch >/dev/null; then cp $E/ini.before $INI; bash games/WoLongVR/tools/lock.sh drop; exit 9; fi
for i in $(seq 1 30); do sleep 2; grep -q "VOID on" $G/WoLongVR.log && break; done; sleep 8
$L pad "wait:1000 a:200 wait:1500" >/dev/null
for i in $(seq 1 40); do sleep 2; grep -q "VOID off" $G/WoLongVR.log && break; done; sleep 3
$L pad "wait:1000 a:200 wait:4000" >/dev/null; "$VRC" --hidedashboard >/dev/null 2>&1
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
$L pad "down:100 wait:500" >/dev/null
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null
for t in 3 6 9 12 16 20 25; do sleep 3; $HS $E/e2_$t.png >/dev/null 2>&1; done; $L cmd "eyes $E/e2d" >/dev/null; sleep 4
$L key insert 120 >/dev/null; sleep 1.5; for i in 1 2 3; do $L pad "rb:100 wait:500" >/dev/null; done; $L cmd "eyes $E/menu" >/dev/null; sleep 4
$L pad "lb:100 wait:500" >/dev/null; $L cmd "eyes $E/menu_b" >/dev/null; sleep 4; $L key insert 120 >/dev/null
for i in $(seq 1 60); do sleep 2; tail -3 $G/WoLongVR.log | grep -q "cutscene over" && break; done; sleep 4
$L pad "b:150 wait:3000" >/dev/null
for i in $(seq 1 40); do sleep 2; tail -2 $G/WoLongVR.log | grep -q "VOID off" && break; done; sleep 4
$L pad "a:150 wait:4000" >/dev/null; $L pad "a:200" >/dev/null; sleep 40; $L pad "wait:500 a:300 wait:3000" >/dev/null; sleep 8
$L cmd "eyes $E/world" >/dev/null; sleep 5
cp $G/WoLongVR.log $E/b86.log
$L stop >/dev/null; sleep 3; taskkill //im WoLong.exe //f >/dev/null 2>&1
cp $E/ini.before $INI; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo B86-DONE
grep -E "RATE cut|CUTSCENE|WATCHDOG|EXCEPTION|LAB cut" $E/b86.log | cut -c1-160 | tail -20; grep STAT $E/b86.log | tail -1 | cut -c1-110
