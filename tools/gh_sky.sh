#!/bin/bash
# gh_sky.sh: ghost 74g9, one launch. Steve's sky (snapshot 20261205_072253: fine dither in one eye, smoother in the other).
# Steve's RigA ini (gh_start.sh), Rebuilt Stereo. Camera pitched up, sky crop at full size (eyesbox), eyesnc 16 per case:
#   still, head sway 6 deg 1 Hz, slow spin (0.3), fast spin (1.0)  with the sky fetch as now (rbsky 0);
#   head sway and fast spin with rbsky 1 (Catmull-Rom), 2 (nearest texel), 4 (drawn eye first);
#   native (rebuild 0, alteye 0): still and head sway (L and R of the same frame).
# Scored by gh_sky_score.py: fine-detail energy of the sky crop, drawn vs rebuilt frames per eye, and native L vs R.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_sky; mkdir -p $E; rm -f $E/*
cp $G/WoLongVR.ini $E/ini_before.txt
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  cp $E/ini_before.txt $G/WoLongVR.ini; rm -f $GH_PIDF; bash games/WoLongVR_ghost/tools/gh_restore.sh
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
GH_INI_SET="StereoMode=1" bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
grep "^INI" $E/start.txt
sleep 8
spin() { gh_mine || gh_bail; ($GH_L pad "rs:$1,0:$2" >/dev/null &); }
gc "eyes $E/level"; sleep 3
gp "rs:0,-1.0:500"; sleep 1.5; gc "eyes $E/pitched"; sleep 3
gc "eyesbox 0.20 0.03 0.60 0.30"; sleep 1
cap() { gc "eyesnc 16 $E/$1"; sleep 5; }
run_set() {  # $1 tag prefix
  gc "headsway 0"; sleep 2; cap ${1}still
  gc "headsway 6 1.0"; sleep 3; cap ${1}sway; gc "headsway 0"; sleep 1
  spin 0.3 2600; sleep 1.2; cap ${1}slow; sleep 1
  spin 1.0 2600; sleep 1.2; cap ${1}fast; sleep 1
}
gc "rbsky 0"; sleep 1; run_set a
for k in 1 2 4; do
  gc "rbsky $k"; sleep 1
  gc "headsway 6 1.0"; sleep 3; cap k${k}sway; gc "headsway 0"; sleep 1
  spin 1.0 2600; sleep 1.2; cap k${k}fast; sleep 1
done
gc "rbsky 0;rbfilter 1"; sleep 1
gc "headsway 6 1.0"; sleep 3; cap f1sway; gc "headsway 0"; sleep 1
spin 1.0 2600; sleep 1.2; cap f1fast; sleep 1
gc "rbfilter 0;rbviz 1"; sleep 1; gc "headsway 6 1.0"; sleep 3; gc "eyesnc 6 $E/vsway"; sleep 4; gc "headsway 0"; sleep 1
spin 1.0 2600; sleep 1.2; gc "eyesnc 6 $E/vfast"; sleep 5; gc "rbviz 0"; sleep 1
gc "rbsky 0;rebuild 0;alteye 0"; sleep 4
cap nstill; gc "headsway 6 1.0"; sleep 3; cap nsway; gc "headsway 0"
gc "alteye 1;rebuild 1"; sleep 2
finish; trap - EXIT
grep -cE "EXCEPTION|exception" $E/WoLongVR.log
grep -E "WoLongVR build|REBUILD shader|LAB (eyesbox|rbsky)|DUMPSEQ" $E/WoLongVR.log | cut -c1-150 | head -30
py -3.12 games/WoLongVR_ghost/tools/gh_sky_score.py $E
