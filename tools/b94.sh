#!/bin/bash
# b94.sh G: build 94 wider eye for the symmetric lens, one launch with ini SymGrow=G. Steve's RigA ini of 2026-12-08,
# 72 Hz null, fort start, camera tilted up, Pimax-like lens (fakelens), Rebuilt: eye size from the log, GPU per draw
# over 30 s of head sway, an eye dump for b93_sky.py; then native 20 s.
G1=$1; cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-08/b94_$G1; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
{ tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-08/riga_20261208_131926_WoLongVR.ini; echo "SymGrow=$G1"; } | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b94.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
sleep 4; $L pad "rs:0,-1:300" >/dev/null; sleep 2
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
c "fakelens -1.25 1.08 1.15 -1.15"; c "stereo 1"; c "rebuild 6"; sleep 4
c "eyes $E/rb"; sleep 6
c "headsway 8 1.0"; c "symlens 1"; sleep 31; c "headsway 0"
c "stereo 0"; sleep 4; c "headsway 8 1.0"; c "symlens 1"; sleep 21; c "headsway 0"
echo B94-DONE
