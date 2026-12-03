#!/bin/bash
# Build 67: in Rebuilt Stereo, does each eye's game motion vector span that eye's own two ticks? Stick turn and head sway, both eyes, two dumps each.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-12-03/mv67oc0; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;alteye 1;rbmvfix 0;rbothercam 0" >/dev/null; sleep 4
for r in a b; do ($L pad "rs:0.4,0:4000" >/dev/null &); sleep 2; $L cmd "rbdump $E/turn$r" >/dev/null; sleep 5; done
$L cmd "headsway 6 1.0" >/dev/null; sleep 2
for r in a b; do $L cmd "rbdump $E/sway$r" >/dev/null; sleep 4; done
$L cmd "headsway 0" >/dev/null; sleep 2; $L cmd "headslide 3 1.0" >/dev/null; sleep 2
for r in a b; do $L cmd "rbdump $E/slide$r" >/dev/null; sleep 4; done
$L cmd "headslide 0" >/dev/null
$L stop >/dev/null
for n in turna turnb swaya swayb slidea slideb; do for e in 0 1; do echo "== $n eye $e $(py -3.12 -I games/WoLongVR/tools/mv_probe.py $E/$n $e 2>&1 | grep 'axis 0' | cut -c1-60)"; done; done
