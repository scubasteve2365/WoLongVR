#!/bin/bash
# gh_checks.sh <dlss 3|4> <tag>: one launch, 72 Hz null, fort start. Guarded (gh_guard.sh), raw dumps deleted after scoring.
# 1a: Rebuilt Stereo (alternate eye, default Rebuilt motion), full-speed spin: slconst (SLC2P game vs mod per eye) and
#     rbdump (depth, vectors, cameras) for mv_probe.py; one rbdump standing still with head sway.
# 1b: shown frames (eyesnc 16) spinning right and left in Rebuilt Stereo and in native stereo: drawn-frame sharpness per eye.
# 2:  native lab paired, B jitter sign per axis (rbjitb): 11 = +1 +1 (control), 99 = -1 -1, 00 = none, 19 = x+ y-, 91 = x- y+.
#     6 frames standing with head sway (s) and 6 during a slow spin rs 0.4 (t).
D=${1:-4}; T=${2:-chk}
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
# 1a
gc "rebuild 6;alteye 1"; sleep 5
for k in 1 2; do spin 1.0 2600; sleep 1.2; gc "slconst 8;rbdump $E/mvspin_$k"; sleep 5; done
gc "headsway 6 1.0"; sleep 2; gc "rbdump $E/mvsway_1"; sleep 4; gc "headsway 0"; sleep 2
# 1b
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.6; gc "eyesnc 16 $E/alt$dir"; sleep 6; done
gc "alteye 0;rebuild 0"; sleep 4
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.6; gc "eyesnc 16 $E/nat$dir"; sleep 6; done
# 2
gc "rebuild 6;rbpairf 0;rbedge 2;rbpairp 0 0 0 -1"; sleep 5
for v in "1 1 11" "-1 -1 99" "0 0 00" "1 -1 19" "-1 1 91"; do set -- $v
  gc "rbjitb $1 $2"; sleep 1
  gc "headsway 6 1.0"; sleep 2
  for k in 1 2 3 4 5 6; do gc "rbpair $E/j$3s_$k 6 6"; sleep 4; done
  gc "headsway 0"; sleep 1
  for k in 1 2 3 4 5 6; do spin 0.4 3000; sleep 1.6; gc "rbpair $E/j$3t_$k 6 6"; sleep 3.4; done
done
gc "rbjitb off;rebuild 0"; sleep 2
finish; trap - EXIT
grep -E "exception|REBUILD dump|LAB paired B jitter" $E/WoLongVR.log | tail -8
py -3.12 games/WoLongVR_ghost/tools/gh_chk_score.py $E
