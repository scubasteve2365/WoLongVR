#!/bin/bash
# Build 67: paired score, bilinear (A) against Catmull-Rom (B) colour fetch in the rebuild, same frames: still, head turning,
# head sliding, stick turning. rb_filter.sh <Dlss ini value>
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-03/filt$1; mkdir -p $E; rm -f $E/*
sed -i "s/^Dlss=.*/Dlss=$1.000/" $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;rbfilter 0;rbpairf 1" >/dev/null; sleep 6
sc() { $L cmd "rbpair $E/$1 6 6" >/dev/null; sleep 6; }
sc still1
$L cmd "headsway 8 1.0" >/dev/null; sleep 2; sc sway1; sc sway2; sc sway3; $L cmd "headsway 0" >/dev/null
$L cmd "headslide 5 1.0" >/dev/null; sleep 2; sc slide1; sc slide2; $L cmd "headslide 0" >/dev/null
($L pad "rs:0.35,0:14000" >/dev/null &); sleep 2; sc turn1; sc turn2; sleep 3
grep -E 'REBUILD shader|REBUILD pipeline' $G/WoLongVR.log
$L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
for n in still1 sway1 sway2 sway3 slide1 slide2 turn1 turn2; do echo "== $n"; [ -f $E/${n}_real.txt ] && py -3.12 -I games/WoLongVR/tools/rb_score.py $E/$n | grep -E 'rebuilt'; done
