#!/bin/bash
# Build 62: in Rebuilt Stereo, do the game's motion vectors follow each eye's own previous camera (two ticks back)? Turning and head sway.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-12-01/mva; mkdir -p $E
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;alteye 1;rbmvfix 0;rbothercam ${1:-1}" >/dev/null; sleep 4
($L pad "rs:0.4,0:5000" >/dev/null &); sleep 2.5; $L cmd "rbdump $E/turn" >/dev/null; sleep 6
$L cmd "headsway 3 1.0" >/dev/null; sleep 2; $L cmd "rbdump $E/sway" >/dev/null; sleep 6; $L cmd "headsway 0" >/dev/null
$L cmd "alteye 0" >/dev/null; sleep 2; $L cmd "headsway 3 1.0" >/dev/null; sleep 2; $L cmd "rbdump $E/natsway" >/dev/null; sleep 6
$L stop >/dev/null; $L release >/dev/null
for n in turn sway natsway; do for e in 0 1; do echo "== $n eye $e"; py -3.12 -I games/WoLongVR/tools/mv_probe.py $E/$n $e | tail -2; done; done
