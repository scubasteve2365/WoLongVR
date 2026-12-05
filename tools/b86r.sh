#!/bin/bash
# Build 84 lab run (entry 2: a video that turns in-engine): Theater entry 5 on the Screen with cutscene smoothing: in-between dumps (Motion, Blend), stats; the
# menu's new Experimental tab (menu panel dumps); then the scene end, title, Continue, world at 72. Steve's ini.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/b86r; mkdir -p $E
VRC="/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe"; HS="py -3.12 games/WoLongVR/tools/headset_shot.py"
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before; tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-05/riga_20261205_164545_WoLongVR.ini | sed 's/^Picture=.*/Picture=1.000/; s/^CutsceneView=.*/CutsceneView=0.000/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null; py -3.12 -c "import json;p=r'C:/Program Files (x86)/Steam/config/steamvr.vrsettings';d=json.load(open(p));d['driver_null']['renderWidth']=2196;d['driver_null']['renderHeight']=2353;json.dump(d,open(p,'w'),indent=3)"; : > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; if ! $L launch >/dev/null; then cp $E/ini.before $INI; bash games/WoLongVR/tools/lock.sh drop; exit 9; fi
for i in $(seq 1 30); do sleep 2; grep -q "VOID on" $G/WoLongVR.log && break; done; sleep 8
$L pad "wait:1000 a:200 wait:1500" >/dev/null
for i in $(seq 1 40); do sleep 2; grep -q "VOID off" $G/WoLongVR.log && break; done; sleep 3
$L pad "wait:1000 a:200 wait:4000" >/dev/null; "$VRC" --hidedashboard >/dev/null 2>&1
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
$L pad "down:100 wait:500" >/dev/null
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null
sleep 6; $L cmd "eyes $E/e2a" >/dev/null; sleep 5; $HS $E/e2a.png >/dev/null 2>&1; sleep 10; $L cmd "eyes $E/e2b" >/dev/null; sleep 5; $HS $E/e2b.png >/dev/null 2>&1; sleep 4
sleep 30
cp $G/WoLongVR.log $E/b86r.log
$L stop >/dev/null; sleep 3; taskkill //im WoLong.exe //f >/dev/null 2>&1
cp $E/ini.before $INI; py -3.12 -c "import json;p=r'C:/Program Files (x86)/Steam/config/steamvr.vrsettings';d=json.load(open(p));d['driver_null']['renderWidth']=3432;d['driver_null']['renderHeight']=2984;json.dump(d,open(p,'w'),indent=3)"; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo B86R-DONE
grep -E "RATE cut|CUTSCENE|WATCHDOG|EXCEPTION|LAB cut" $E/b86r.log | cut -c1-160 | tail -20; grep STAT $E/b86r.log | tail -1 | cut -c1-110
