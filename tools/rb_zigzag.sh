#!/bin/bash
# Build 67: frame-to-frame image steps of each eye while the head turns (headsway 8 deg, 1 Hz), native against Rebuilt Stereo.
# In Rebuilt Stereo each eye alternates drawn and rebuilt; a rebuilt frame that lands off by an amount that grows with head
# speed shows as a zigzag in the steps. DLSS as the ini says.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-12-03/zig; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "headsway ${1:-8} 1.0" >/dev/null; sleep 2
run() { $L cmd "$2" >/dev/null; sleep 4; for k in 1 2 3; do $L cmd "eyesn 16 $E/$1$k" >/dev/null; sleep 5; done; }
run nat "alteye 0;rebuild 0"
run rb "rebuild 6;alteye 1;rbmvfix 0"
$L cmd "headsway 0" >/dev/null; $L stop >/dev/null
