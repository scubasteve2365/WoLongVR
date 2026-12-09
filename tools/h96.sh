#!/bin/bash
# h96.sh: build 96 Vignette row. Default (no key) must be Off; menu row to Game's and back; cost Off/Game's 15 s each; menu shot.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-09/h96; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-08/riga_20261208_131926_WoLongVR.ini | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/h96.log; cp $G/WoLongVR.ini $E/ini.after; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
c "fakelens -1.25 1.08 1.15 -1.15"; sleep 3; $L pad "rs:0,-1:300 wait:800" >/dev/null; sleep 2
c "eyes $E/a_default"; sleep 4
$L key insert 120 >/dev/null; sleep 1.5
for i in 1 2 3 4 5; do $L pad "down:100 wait:300" >/dev/null; done
sleep 1; c "eyes $E/m_row"; sleep 4
$L pad "right:100 wait:800" >/dev/null; c "eyes $E/m_game"; sleep 4
$L key insert 120 >/dev/null; sleep 2; c "eyes $E/b_game"; sleep 4
sleep 15
$L key insert 120 >/dev/null; sleep 1.5; $L pad "right:100 wait:800" >/dev/null; $L key insert 120 >/dev/null; sleep 2
c "eyes $E/c_off"; sleep 4
sleep 15
echo H96-DONE
