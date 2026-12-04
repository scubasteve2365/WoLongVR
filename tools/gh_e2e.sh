#!/bin/bash
# gh_e2e.sh <dlss 3|4> <tag> "<edge values>": the real Rebuilt Stereo path (alternate eye on) during full-speed stick spins
# at the fort start, 72 Hz null. For native and for each outline value: 2 runs spinning right and 2 left, each 16
# consecutive frames as sent to the headset (character box, full size). Scored by gh_e2e.py.
D=${1:-3}; T=${2:-e2e}; VARS=${3:-"2 18"}
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-04/ghost_$T; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
OLD=$(grep '^Dlss=' $G/WoLongVR.ini); sed -i "s/^Dlss=.*/Dlss=$D.000/" $G/WoLongVR.ini
bash games/WoLongVR_ghost/tools/gh_start.sh >/dev/null 2>&1 || { echo start failed; sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini; exit 1; }
spin() { for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
  for k in 1; do ($L pad "rs:$s,0:2600" >/dev/null &); sleep 1.6; $L cmd "eyesnc 16 $E/$1${dir}$k" >/dev/null; sleep 6; done; done; }
$L cmd "rebuild 0;alteye 0" >/dev/null; sleep 4; spin nat
for e in $VARS; do $L cmd "rebuild 6;alteye 1;rbedge $e" >/dev/null; sleep 5; spin e$e; done
$L cmd "rbedge 2" >/dev/null; sleep 6
sleep 2; $L stop >/dev/null; sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini
cp $G/WoLongVR.log $E/WoLongVR.log; bash games/WoLongVR_ghost/tools/gh_lock.sh drop
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
grep -E "RBRING|REBUILD rebuilt|VIEWS eye|DUMPSEQ|exception" $G/WoLongVR.log | tail -12
py -3.12 games/WoLongVR_ghost/tools/gh_e2e.py $E nat $(for e in $VARS; do echo -n "e$e "; done)
