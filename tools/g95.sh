#!/bin/bash
# g95.sh: build 95 Draw distance row, cost on/off at 72 Hz (Game's x1, 2x default, Max x8, A/B/A 15 s each) and menu shot.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-09/g95; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
{ tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-08/riga_20261208_131926_WoLongVR.ini; printf "[Probe]\nCullProbe=1\n"; } | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/g95.log; cp $G/WoLongVR.ini $E/ini.after; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
c "stereo 0"; c "modellod 0"; sleep 3
for i in 1 2 3; do $L pad "rs:1,0:700 wait:600" >/dev/null; done
$L pad "rs:-1,0:700 wait:600" >/dev/null; $L pad "rs:0,1:250 wait:500" >/dev/null; $L pad "rs:0,-1:450 wait:1500" >/dev/null
for k in 1 2 8 1 2 8 1; do c "drawdist $k"; sleep 15; done
c "drawdist 2"

echo G95-DONE
