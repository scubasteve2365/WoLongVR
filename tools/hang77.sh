#!/bin/bash
# Build 77 start hang on RigA: launch with Rebuilt Stereo from the ini (StereoMode=1), see whether ticks go on after "VR eyes on".
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/hang; mkdir -p $E
bash games/WoLongVR/tools/lock.sh take || exit 9
py -3.12 tools/lab.py WoLongVR deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before; tr -d '' < C:/VRLab/evidence/WoLongVR/2026-12-04/riga_20261204_232400_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/' > $INI; [ -n "$EXTRA" ] && echo "$EXTRA" >> $INI; grep -E 'StereoMode|RbClose' $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null; : > $G/vrlab_command.txt
$L steamvr_off >/dev/null; sleep 3; if ! $L launch >/dev/null; then cp $E/ini.before $INI; bash games/WoLongVR/tools/lock.sh drop; echo "launch refused"; exit 9; fi; sleep 60
cp $G/WoLongVR.log $E/rb_ini${TAG}.log; tasklist //fi "imagename eq WoLong.exe" //v //fo csv | tail -1 | cut -c1-200
$L stop >/dev/null; sleep 3; taskkill //im WoLong.exe //f >/dev/null 2>&1; sleep 2
cp $E/ini.before $INI; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop
grep -n "VR eyes on\|STAT 5\|REBUILD" $E/rb_ini${TAG}.log | head -5 | cut -c1-120; tail -3 $E/rb_ini${TAG}.log | cut -c1-160
