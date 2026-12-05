#!/bin/bash
# gh_close.sh <dlss 3|4> <tag>: closed depth for the rebuild (74g5, lab rbclose / rbcloseb). One launch, 72 Hz null, fort start.
# Guarded (gh_guard.sh); raw dumps deleted by the scorer.
# 1 Rebuilt Stereo: rbdump during a full-speed spin (dot pattern of depth and vectors).
# 2 Rebuilt Stereo, full-speed spins right and left, eyesnc 16 per close radius 0 1 2 3 (min 3 / 8 / 16).
# 3 Rebuilt Stereo standing still with head sway, eyesnc 16 for radius 0 and 2.
# 4 cost: standing still, radius 0 / 2 alternating 11 s, twice.
# 5 native lab paired (A = no close), full-speed spins both ways, B radius 0 (control) 1 2 3, 6 frames per direction;
#   B radius 2 standing still with head sway, 6 frames.
D=${1:-4}; T=${2:-close}
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_$T; mkdir -p $E; rm -f $E/*
OLD=$(grep '^Dlss=' $G/WoLongVR.ini)
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini; rm -f $GH_PIDF; bash games/WoLongVR_ghost/tools/gh_restore.sh
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
sed -i "s/^Dlss=.*/Dlss=$D.000/" $G/WoLongVR.ini
bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
spin() { gh_mine || gh_bail; ($GH_L pad "rs:$1,0:$2" >/dev/null &); }
mn() { case $1 in 1) echo 3;; 2) echo 8;; 3) echo 16;; *) echo 3;; esac; }
gc "rebuild 6;alteye 1;rbclose 0"; sleep 5
spin 1.0 2600; sleep 1.2; gc "rbdump $E/dots"; sleep 5
for r in 0 1 2 3; do gc "rbclose $r $(mn $r)"; sleep 2
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.6; gc "eyesnc 16 $E/c$r$dir"; sleep 6; done
done
gc "headsway 6 1.0"; sleep 2
for r in 0 2; do gc "rbclose $r $(mn $r)"; sleep 2; gc "eyesnc 16 $E/s${r}x"; sleep 6; done
gc "headsway 0"; sleep 2
for r in 0 2 0 2; do gc "rbclose $r $(mn $r)"; sleep 11; done
gc "rbclose 0;alteye 0;rbpairf 0;rbedge 2;rbpairp 0 0 0 -1"; sleep 5
for r in 0 1 2 3; do gc "rbcloseb $r $(mn $r)"; sleep 1
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    for k in 1 2 3 4 5 6; do spin $s 2600; sleep 1.6; gc "rbpair $E/k$r${dir}_$k 6 6"; sleep 3.4; done
  done
done
gc "rbcloseb 2 8;headsway 6 1.0"; sleep 2
for k in 1 2 3 4 5 6; do gc "rbpair $E/k2s_$k 6 6"; sleep 4; done
gc "headsway 0;rbcloseb -1;rebuild 0"; sleep 2
finish; trap - EXIT
grep -E "exception|REBUILD shader|close pass|close textures|RBCLOSE" $E/WoLongVR.log | tail -6
py -3.12 games/WoLongVR_ghost/tools/gh_close_score.py $E
