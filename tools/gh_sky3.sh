#!/bin/bash
# gh_sky3.sh: ghost 74g9, one launch. Steve's RigA ini, camera pitched up at the sky. Native lab paired on the same
# frame (real eye vs rebuilt from the other eye + held picture one tick old): A = sky fetch as now (rbsky 0), B = rbskyb
# 2 (nearest texel), then B = rbskyb 1 (Catmull-Rom). Head sway and fast spins, 6 frames per case.
# Scored by gh_sky3_score.py: sky crop error against the real eye, and fine-detail energy against the real eye.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_sky3${SKY_TAG}; mkdir -p $E; rm -f $E/*
cp $G/WoLongVR.ini $E/ini_before.txt
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  cp $E/ini_before.txt $G/WoLongVR.ini; rm -f $GH_PIDF; bash games/WoLongVR_ghost/tools/gh_restore.sh
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
GH_INI_SET="StereoMode=1" bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
grep "^INI" $E/start.txt
sleep 8
spin() { gh_mine || gh_bail; ($GH_L pad "rs:$1,0:$2" >/dev/null &); }
gp "rs:0,-1.0:500"; sleep 1.5; gc "eyes $E/pitched"; sleep 3
gc "alteye 0;rbpairf 0;rbpairp 0 0 0 -1${SKY_A:+;rbsky $SKY_A}"; sleep 4
for b in ${SKY_BS:-2 1}; do
  gc "rbskyb $b"; sleep 1
  gc "headsway 6 1.0"; sleep 3
  for k in 1 2 3 4 5 6; do gc "rbpair $E/s${b}_$k 6 6"; sleep 4; done
  gc "headsway 0"; sleep 1
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    for k in 1 2 3; do spin $s 2600; sleep 1.4; gc "rbpair $E/f${b}${dir}_$k 6 6"; sleep 3.6; done
  done
done
gc "rbskyb -1;alteye 1"; sleep 2
finish; trap - EXIT
grep -cE "EXCEPTION|exception" $E/WoLongVR.log
grep -E "LAB (rbsky|paired)|RBSCORE" $E/WoLongVR.log | cut -c1-150 | head -12
py -3.12 games/WoLongVR_ghost/tools/gh_sky3_score.py $E
