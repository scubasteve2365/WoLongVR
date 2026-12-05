#!/bin/bash
# gh_scale.sh <dlss 3|4> <tag>: ghost 74g8, one launch. Steve's RigA ini (gh_start.sh, gh_ini_steve.py) with DLSS set here.
# Real Rebuilt Stereo, standing, full-speed right-stick spins both ways, at World scale 1, 2 and 3 (3 = the menu's largest):
#   outline 2 (Character only, default) eyesnc 16 per direction; outline 18 (Fill gaps) eyesnc 16; outline 18 with viz
#   (rbviz 1: magenta = last resort, blue = gap walk) eyesnc 8.
# Foliage shimmer at World scale 1: head sway 6 deg 1 Hz, no spin, outline 2 and 18, eyesnc 16 each.
# Cost: rbtime 1, World scale 1 and 3, outline 2 / 18, during a 10 s spin each.
# Native lab paired at each scale: A outline 2, B outline 18, spins both ways, 3 frames each.
D=${1:-4}; T=${2:-scale$D}
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_$T; mkdir -p $E; rm -f $E/*
cp $G/WoLongVR.ini $E/ini_before.txt
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  cp $E/ini_before.txt $G/WoLongVR.ini; rm -f $GH_PIDF; bash games/WoLongVR_ghost/tools/gh_restore.sh
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
GH_INI_SET="Dlss=$D.000 StereoMode=1" bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
grep "^INI" $E/start.txt
sleep 8
spin() { gh_mine || gh_bail; ($GH_L pad "rs:$1,0:$2" >/dev/null &); }
both() { for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc $2 $E/$1$dir"; sleep 6; done; }
for w in 1 2 3; do
  gc "ws $w;rbedge 2;rbviz 0"; sleep 2; both d$w 16
  gc "rbedge 18"; sleep 2; both f$w 16
  gc "rbviz 1"; sleep 1; both v$w 8
  gc "rbviz 0"; sleep 1
done
gc "ws 1;rbedge 2;headsway 6 1.0"; sleep 3; gc "eyesnc 16 $E/sh2"; sleep 6
gc "rbedge 18"; sleep 2; gc "eyesnc 16 $E/sh18"; sleep 6
gc "headsway 0;rbtime 1"; sleep 2
for w in 1 3; do for e in 2 18; do gc "ws $w;rbedge $e"; sleep 1; spin 1.0 10000; sleep 11; done; done
gc "rbtime 0;rbedge 2;alteye 0;rbpairf 0;rbpairp 0 0 0 18"; sleep 5
for w in 1 2 3; do gc "ws $w"; sleep 2
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    for k in 1 2 3; do spin $s 2600; sleep 1.6; gc "rbpair $E/k${w}${dir}_$k 6 6"; sleep 3.4; done
  done
done
gc "rbpairp 0 0 0 -1;alteye 1;ws 3"; sleep 3
finish; trap - EXIT
grep -cE "EXCEPTION|exception" $E/WoLongVR.log
grep -E "RBGAP|CMD world|REBUILD shader|lab_mark" $E/WoLongVR.log | cut -c1-160 | head -20
py -3.12 games/WoLongVR_ghost/tools/gh_scale_score.py $E
