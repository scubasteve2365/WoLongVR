#!/bin/bash
# Build 82 lab run: Theater entry 5 (in-engine, 30 ticks) for a while, back to the title, Continue, world: does the
# cutscene rate and screen let go? Steve's ini. Shots along the way.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/b82; mkdir -p $E
VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"; HS="py -3.12 games/WoLongVR/tools/headset_shot.py"
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before; tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-05/riga_20261205_110650_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/; s/^CutsceneView=.*/CutsceneView=0.000/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null; : > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; if ! $L launch >/dev/null; then cp $E/ini.before $INI; bash games/WoLongVR/tools/lock.sh drop; exit 9; fi
for i in $(seq 1 30); do sleep 2; grep -q "VOID on" $G/WoLongVR.log && break; done; sleep 8
$L pad "wait:1000 a:200 wait:1500" >/dev/null
for i in $(seq 1 40); do sleep 2; grep -q "VOID off" $G/WoLongVR.log && break; done; sleep 3
$L pad "wait:1000 a:200 wait:4000" >/dev/null; "$VRC" --hidedashboard >/dev/null 2>&1
$L shot b82_title >/dev/null 2>&1
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
for i in 2 3 4 5; do $L pad "down:100 wait:500" >/dev/null; done
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null
sleep 20; $HS $E/scene.png >/dev/null 2>&1
$L pad "b:150 wait:2500" >/dev/null; sleep 2; $L shot b82_b1 >/dev/null 2>&1
$L pad "b:150 wait:3000" >/dev/null; sleep 2; $L shot b82_b2 >/dev/null 2>&1
$L pad "up:100 wait:400 up:100 wait:400 up:100 wait:800" >/dev/null; $L shot b82_cursor >/dev/null 2>&1
$L pad "a:200 wait:25000" >/dev/null; "$VRC" --hidedashboard >/dev/null 2>&1; sleep 10
$L pad "wait:1000 a:300 wait:8000" >/dev/null; sleep 10; $L shot b82_world >/dev/null 2>&1; $HS $E/world.png >/dev/null 2>&1
cp $G/WoLongVR.log $E/b82.log
$L stop >/dev/null; sleep 3; taskkill //im WoLong.exe //f >/dev/null 2>&1
cp $E/ini.before $INI; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo B82-DONE
grep -E "RATE|CUTSCENE|VOID|WATCHDOG" $E/b82.log | cut -c1-140 | tail -30; grep STAT $E/b82.log | tail -1 | cut -c1-120
