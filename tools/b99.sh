#!/bin/bash
# b99.sh: build 99 World scale up to 500 %. Steve's RigA ini of 2026-12-10 (Rebuilt, WorldScale 3), 72 Hz null, fort start.
# 1 menu: General > World scale, right x45 from 300 % (must stop at 500 %), menu shots, ini saved value.
# 2 for Rebuilt then Native, World scale 3 / 4 / 5 (lab ws): still eye pair, 12 s still (GPU, RBGAP), full right-stick spin
#   with an eye pair mid-spin, 8 s after.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-10/b99; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-10/riga_20261210_124806_WoLongVR.ini | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b99.log; cp $INI $E/ini.after; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
sleep 4
# 1 menu
$L key insert 120 >/dev/null; sleep 1.5; c "eyes $E/menu_open"; sleep 4
$L pad "down:100 wait:300 down:100 wait:400" >/dev/null
for i in $(seq 1 45); do $L pad "right:60 wait:90" >/dev/null; done
sleep 1; c "eyes $E/menu_max"; sleep 4
$L key insert 120 >/dev/null; sleep 2
grep -a WorldScale $INI | tr -d '\r'
# 2 sweep
for m in 1 0; do c "stereo $m"; sleep 3
  for w in 3 4 5; do c "ws $w"; c "eyes $E/s${m}_w${w}_still"; sleep 12
    ($L pad "rs:1,0:2600" >/dev/null &); sleep 1.3; c "eyes $E/s${m}_w${w}_spin"; sleep 8; done; done
echo B99-DONE
