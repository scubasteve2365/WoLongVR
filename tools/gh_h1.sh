#!/bin/bash
# gh_h1.sh <dlss 3|4> <tag> "<B edge values>": paired A/B on the same frame (native lab, 72 Hz null, full-speed stick spins
# at the fort start). A = rebuild mode 6 with edge 2 (build 74 default). For each B edge value: 4 frames spinning right
# (rs +1.0) and 4 spinning left (rs -1.0), scored separately. Last: 2 + 2 source-view frames of the final B (rbpairf -1).
D=${1:-3}; T=${2:-p}; VARS=${3:-"2 18"}
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-04/ghost_$T; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
OLD=$(grep '^Dlss=' $G/WoLongVR.ini); sed -i "s/^Dlss=.*/Dlss=$D.000/" $G/WoLongVR.ini
bash games/WoLongVR_ghost/tools/gh_start.sh >/dev/null 2>&1 || { echo start failed; sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini; exit 1; }
$L cmd "rebuild 6;rbpairf 0;rbedge 2" >/dev/null; sleep 6
last=2
for e in $VARS; do last=$e
  $L cmd "rbpairp 0 0 0 $e" >/dev/null; sleep 1
  for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
    for k in 1 2 3 4; do ($L pad "rs:$s,0:2600" >/dev/null &); sleep 1.6; $L cmd "rbpair $E/e${e}${dir}_$k 6 6" >/dev/null; sleep 3.4; done
  done
done
$L cmd "rbpairp 0 0 0 $last;rbpairf -1" >/dev/null; sleep 1
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0
  for k in 1 2; do ($L pad "rs:$s,0:2600" >/dev/null &); sleep 1.6; $L cmd "rbpair $E/viz${dir}_$k 6 6" >/dev/null; sleep 3.4; done
done
sleep 2; $L stop >/dev/null; sed -i "s/^Dlss=.*/$OLD/" $G/WoLongVR.ini
cp $G/WoLongVR.log $E/WoLongVR.log; bash games/WoLongVR_ghost/tools/gh_lock.sh drop
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
grep -E "REBUILD|RBPAIR|exception|crash" $G/WoLongVR.log | grep -v "score pictures" | tail -8
py -3.12 games/WoLongVR_ghost/tools/gh_score.py $E
