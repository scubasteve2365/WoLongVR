#!/bin/bash
# Find the in-engine scene's fixed 1/30 step (Theater entry 5): snap before, new during the scene, clock address,
# then cinerate 0 (72 ticks) and poke 1/72 into the new hits; the clock must run at 1.0 per second again.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/step; mkdir -p $E
S="py -3.12 games/WoLongVR/tools/stepscan.py"; VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null; : > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; $L launch >/dev/null || { bash games/WoLongVR/tools/lock.sh drop; exit 9; }
for i in $(seq 1 30); do sleep 2; grep -q "VOID on" $G/WoLongVR.log && break; done; sleep 8
$L pad "wait:1000 a:200 wait:1500" >/dev/null
for i in $(seq 1 40); do sleep 2; grep -q "VOID off" $G/WoLongVR.log && break; done; sleep 3
$L pad "wait:1000 a:200 wait:4000" >/dev/null; "$VRC" --hidedashboard >/dev/null 2>&1
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
for i in 2 3 4 5; do $L pad "down:100 wait:500" >/dev/null; done
$S snap $E/before.npy
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null; T0=$(date +%s)
sleep 4; $S new $E/before.npy $E/new.txt
py -3.12 games/WoLongVR/tools/clockscan.py $E 3 3 | head -30 > $E/clock30.txt
echo "t $(( $(date +%s) - T0 )) s"; $S rate $E/clockscan.txt 2 > $E/rate30.txt
$L cmd "cinerate 0" >/dev/null; sleep 2; $S rate $E/clockscan.txt 2 > $E/rate72.txt
$S poke $E/new.txt 0.013888889; sleep 1; $S rate $E/clockscan.txt 2 > $E/rate72poke.txt
echo "t $(( $(date +%s) - T0 )) s"
cp $G/WoLongVR.log $E/step.log; tasklist //fi "imagename eq WoLong.exe" | tail -1
$L stop >/dev/null; sleep 3; taskkill //im WoLong.exe //f >/dev/null 2>&1; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo STEP-DONE
head -5 $E/rate30.txt; echo; head -5 $E/rate72.txt; echo; head -5 $E/rate72poke.txt; wc -l $E/new.txt
