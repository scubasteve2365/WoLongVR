#!/bin/bash
# Build 79 sky check with Steve's ini (Rebuilt Stereo from the ini): fort start, look up, eye dumps over time.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/b79; VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before; tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-05/riga_20261205_073256_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null; : > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; if ! $L launch >/dev/null; then cp $E/ini.before $INI; bash games/WoLongVR/tools/lock.sh drop; exit 9; fi
sleep 20; $L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" >/dev/null
"$VRC" --hidedashboard >/dev/null 2>&1; sleep 15; $L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L pad "rs:0,0.9:700 wait:1500" >/dev/null
for t in 1 2 3; do $L cmd "eyes $E/skyS_$t" >/dev/null; sleep 5; done
$L cmd "alteye 0" >/dev/null; sleep 3; $L cmd "eyes $E/skyS_nat" >/dev/null; sleep 5
cp $G/WoLongVR.log $E/sky_steveini.log
$L stop >/dev/null; sleep 3; cp $E/ini.before $INI; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo SKY-DONE
