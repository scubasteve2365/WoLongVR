#!/bin/bash
# gh_both.sh <dlss 3|4> <tag> "<paired B edges>" "<e2e edges>": one launch, 72 Hz null, fort start, full-speed spins.
# Part 1 (native lab, paired on the same frame): A = edge 2 (build 74), each B: 4 frames spinning right, 4 left.
# Part 2 (real Rebuilt Stereo, alternate eye on): per edge value one run each way of 16 shown frames (eyesnc).
D=${1:-3}; T=${2:-both}; PV=${3:-"2 34 66"}; EV=${4:-"2 66"}
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-04/ghost_$T; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
OLD=$(grep '^Dlss=' $G/WoLongVR.ini); sed -i "s/^Dlss=.*/Dlss=$D.000/" $G/WoLongVR.ini
bash games/WoLongVR_ghost/tools/gh_start.sh >/dev/null 2>&1 || { echo start failed; sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini; exit 1; }
$L cmd "rebuild 6;rbpairf 0;rbedge 2" >/dev/null; sleep 6
for e in $PV; do
  $L cmd "rbpairp 0 0 0 $e" >/dev/null; sleep 1
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    for k in 1 2 3 4; do ($L pad "rs:$s,0:2600" >/dev/null &); sleep 1.6; $L cmd "rbpair $E/e${e}${dir}_$k 6 6" >/dev/null; sleep 3.4; done
  done
done
for e in $EV; do $L cmd "rebuild 6;alteye 1;rbedge $e" >/dev/null; sleep 5
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    ($L pad "rs:$s,0:2600" >/dev/null &); sleep 1.6; $L cmd "eyesnc 16 $E/a$e${dir}1" >/dev/null; sleep 6; done
done
$L cmd "rbedge 2;alteye 0;rebuild 0" >/dev/null; sleep 3
$L stop >/dev/null; sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini
cp $G/WoLongVR.log $E/WoLongVR.log; bash games/WoLongVR_ghost/tools/gh_lock.sh drop
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
grep -E "LAB |exception|REBUILD shader" $E/WoLongVR.log | tail -30 | grep -v "LAB paired\|rbedge\|rebuild mode\|alternate eye" | head
py -3.12 games/WoLongVR_ghost/tools/gh_score.py $E
