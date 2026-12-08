#!/bin/bash
# b93.sh: build 93 symmetric lens, one launch. Steve's RigA ini of 2026-12-08 (Rebuilt, DLSS Perf., World scale 3),
# 72 Hz null, fort start, camera tilted up. For a Pimax-like lens and Steve's Quest 3 lens (lab fakelens), SymLens 0/1/2,
# Rebuilt and native: eye dumps for b93_sky.py, then GPU cost 0/1 alternating (11 s each, THREADS lines).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-08/b93; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-08/riga_20261208_131926_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/' | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b93.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
sleep 4; $L pad "rs:0,-1:300" >/dev/null; sleep 2
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
for st in rb nat; do
  if [ $st = rb ]; then c "stereo 1"; c "rebuild 6"; else c "stereo 0"; fi; sleep 4
  for lens in pim q3; do
    if [ $lens = pim ]; then c "fakelens -1.25 1.08 1.15 -1.15"; else c "fakelens -1.376 0.839 0.966 -1.428"; fi
    for s in 0 1 2; do c "symlens $s"; sleep 3; c "eyes $E/${st}_${lens}_s$s"; sleep 6; done
  done
done
c "stereo 1"; c "rebuild 6"; c "fakelens -1.25 1.08 1.15 -1.15"; c "headsway 8 1.0"; sleep 4
for s in 0 1 0 1; do c "symlens $s"; sleep 11; done
c "headsway 0"; c "symlens 1"; c "fakelens off"; sleep 2; c "eyes $E/rb_null_s1"; sleep 6
echo B93-DONE
