#!/bin/bash
# scout90.sh: look for trees with thin branches against the sky near the fort start. Steve's RigA ini, fort start, then
# camera turns in steps (shots), then the same with the camera pitched up. Leaves the game running (lock held).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-06/scout; mkdir -p $E
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; [ -f $E/ini.before ] || cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-06/riga_20261206_133153_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/' | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
sleep 4
for k in 0 1 2 3 4 5 6 7; do $L shot scout_y$k; $L pad "rs:1,0:350" >/dev/null; sleep 1; done
$L pad "rs:0,-1:500" >/dev/null; sleep 1
for k in 0 1 2 3 4 5 6 7; do $L shot scout_u$k; $L pad "rs:1,0:350" >/dev/null; sleep 1; done
grep -E "SETTINGS Rebuilt|REBUILD shader|REBUILD close" $G/WoLongVR.log
ls $E
