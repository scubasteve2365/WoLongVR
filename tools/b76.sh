#!/bin/bash
# Build 76 lab run (caller holds the phase2 lock): Theater entry 5 (in-engine) with eye pairs every 6 s and a scene clock scan,
# then back to the title, Continue, and the effect list counts in the world (fires after Theater).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/b76; mkdir -p $E
VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"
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
sleep 8; py -3.12 games/WoLongVR/tools/clockscan.py $E 4 6 > $E/clockscan.log 2>&1 &
for t in $(seq 1 9); do sleep 6; $L cmd "eyes $E/th5_$t" >/dev/null; done
wait; echo "scene + scan $(( $(date +%s) - T0 )) s"
while [ $(( $(date +%s) - T0 )) -lt 85 ]; do sleep 2; done
cp $G/WoLongVR.log $E/theater.log
$L pad "b:150 wait:1500 b:150 wait:1500 b:150 wait:3000" >/dev/null
echo "title Continue after Theater is not automated (cursor position unknown): stop"; $L stop >/dev/null; exit 0
sleep 40; $L pad "wait:1000 a:200 wait:3000" >/dev/null; sleep 25
cp $G/WoLongVR.log $E/after.log
$L stop >/dev/null; sleep 2; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
grep -E "FIX8|RATE|UI covers" $E/after.log | sed -E 's/\| effect list begins.*//; s/FIX8 bits.*effect camera/FIX8 effect camera/' | tail -14 | cut -c1-160
