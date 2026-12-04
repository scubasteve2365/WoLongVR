#!/bin/bash
# gh_both.sh <dlss 3|4> <tag> "<paired B edges>" "<e2e edges>": one launch, 72 Hz null, fort start, full-speed spins.
# Part 1 (native lab, paired on the same frame): A = edge 2 (build 74), each B: 4 frames spinning right, 4 left.
# Part 2 (real Rebuilt Stereo, alternate eye on): per edge value one run each way of 16 shown frames (eyesnc).
# Every command and pad input goes through gh_guard.sh: the script ends, sending nothing more, as soon as the lock is
# not ghost's or the game is not the one it launched. Run it in the foreground or as a tracked background task, never
# with a bare & (a killed parent leaves the loop running).
D=${1:-3}; T=${2:-both}; PV=${3:-"2 34 66"}; EV=${4:-"2 66"}
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-04/ghost_$T; mkdir -p $E; rm -f $E/*
OLD=$(grep '^Dlss=' $G/WoLongVR.ini)
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini; rm -f $GH_PIDF; bash games/WoLongVR_ghost/tools/gh_restore.sh
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
sed -i "s/^Dlss=.*/Dlss=$D.000/" $G/WoLongVR.ini
bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
gc "rebuild 6;rbpairf 0;rbedge 2"; sleep 6
for e in $PV; do
  gc "rbpairp 0 0 0 $e"; sleep 1
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    for k in 1 2 3 4; do gh_mine || gh_bail; ($GH_L pad "rs:$s,0:2600" >/dev/null &); sleep 1.6; gc "rbpair $E/e${e}${dir}_$k 6 6"; sleep 3.4; done
  done
done
for e in $EV; do gc "rebuild 6;alteye 1;rbedge $e"; sleep 5
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    gh_mine || gh_bail; ($GH_L pad "rs:$s,0:2600" >/dev/null &); sleep 1.6; gc "eyesnc 16 $E/a$e${dir}1"; sleep 6; done
done
gc "rbedge 2;alteye 0;rebuild 0"; sleep 3
finish; trap - EXIT
grep -E "LAB |exception|REBUILD shader" $E/WoLongVR.log | tail -30 | grep -v "LAB paired\|rbedge\|rebuild mode\|alternate eye" | head
py -3.12 games/WoLongVR_ghost/tools/gh_score.py $E
