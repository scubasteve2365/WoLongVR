#!/bin/bash
# b99b.sh: build 99, second launch. Steve's RigA ini of 2026-12-10 with WorldScale=5.000 (as the menu saved it): the
# first RBGAP line must say eyes 31.50 apart (ini load of 5). Rebuilt: still 10 s at 5, then full right-stick spins
# right and left with eyesnc 16 (character box) at 5, 3, 4, 5 (A/B/A); Native: still 10 s each at 3, 5, 3, 5, same view.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-10/b99b; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-10/riga_20261210_124806_WoLongVR.ini | sed 's/^WorldScale=.*/WorldScale=5.000/; s/$/\r/' > $INI
grep -a WorldScale $INI | tr -d '\r'
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b99b.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
sleep 4; c "stereo 1"; sleep 2; sleep 10
k=0
for w in 5 3 4 5; do k=$((k+1)); c "ws $w"; sleep 2
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; ($L pad "rs:$s,0:2600" >/dev/null &); sleep 1.4; c "eyesnc 16 $E/w${w}${dir}$k"; sleep 6; done
done
c "stereo 0"; sleep 3
for w in 3 5 3 5; do c "ws $w"; sleep 10; done
echo B99B-DONE
