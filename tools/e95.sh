#!/bin/bash
# e95.sh: LOD pick distance lever (lodscale) proof, same view as d95. A/B/A: lodscale 0.1 (far LOD), 1, 3.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-09/e95; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
{ tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-08/riga_20261208_131926_WoLongVR.ini; } | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/e95.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
c "stereo 0"; c "modellod 0"; sleep 3
for i in 1 2 3; do $L pad "rs:1,0:700 wait:600" >/dev/null; done
$L pad "rs:-1,0:700 wait:600" >/dev/null; $L pad "rs:0,1:250 wait:500" >/dev/null; $L pad "rs:0,-1:450 wait:1500" >/dev/null
d() { c "eyes $E/$1"; sleep 2.5; }
c "lodscale 1"; d n1; c "lodscale 0.1"; sleep 2; d s1; c "lodscale 1"; sleep 2; d n2; c "lodscale 0.1"; sleep 2; d s2; c "lodscale 1"; sleep 2; d n3
c "lodscale 3"; sleep 2; d f1; c "lodscale 1"; sleep 2; d n4
c "lodscale 3"; sleep 12; c "lodscale 1"; sleep 12; c "lodscale 3"; sleep 12; c "lodscale 1"; sleep 6
echo E95-DONE
