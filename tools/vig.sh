#!/bin/bash
# vig.sh: edge darkening with the symmetric lens on/off (build 95), fake Pimax lens, Steve's ini, native, fort start.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-09/vig; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-08/riga_20261208_131926_WoLongVR.ini | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/vig.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
c "stereo 0"; c "fakelens -1.25 1.08 1.15 -1.15"; sleep 3
$L pad "rs:0,-1:300 wait:800" >/dev/null
c "symlens 1"; sleep 3; c "eyes $E/s1"; sleep 3; c "symlens 0"; sleep 3; c "eyes $E/s0"; sleep 3; c "symlens 1"; sleep 3; c "eyes $E/s1b"; sleep 3
echo VIG-DONE
