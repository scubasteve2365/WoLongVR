#!/bin/bash
# c95.sh: culling probe (build 95L, lab only, 2026-12-09). Steve's RigA ini + CullProbe=1, 72 Hz null, fort start, native.
# Per step: eye dump + 10 s of STAT/GPU/CULLSTAT lines. Steps: model_lod LOW/NORMAL/HIGH, lodplane 1.5 / 2 on HIGH,
# cullwide 1.05 vs 1.6 (does a wider culling lens add anything visible?), head sway for CULLSTAT frustum drops.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-09/c95; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
{ tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-08/riga_20261208_131926_WoLongVR.ini; echo "CullProbe=1"; } | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/c95.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
sleep 4
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
step() { c "LOG-STEP $1"; c "lodinfo"; sleep 3; c "eyes $E/$1"; sleep 11; }
c "stereo 0"; sleep 3
c "modellod 2"; step low
c "modellod 1"; step normal
c "modellod 0"; step high
c "lodplane 1.5"; step plane15
c "lodplane 2"; step plane2
c "lodplane 4"; step plane4
c "lodplane 1"; c "modellod 1"
c "cullwide 1.05"; step wide105
c "cullwide 1.6"; step wide160
c "cullwide 1.05"
c "headsway 8 1.0"; sleep 16; c "headsway 0"
echo C95-DONE
