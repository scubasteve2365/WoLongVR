#!/bin/bash
# Build 67 probe: in Rebuilt Stereo, which camera does view data A (the velocity pass's previous camera) hold for each eye's draw?
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;alteye 1;rbmvfix 0;rbothercam 1" >/dev/null; sleep 4
($L pad "rs:0.4,0:4000" >/dev/null &); sleep 2; $L cmd "vdlog 10" >/dev/null; sleep 4
$L cmd "headsway 3 1.0" >/dev/null; sleep 2; $L cmd "vdlog 10" >/dev/null; sleep 2; $L cmd "headsway 0" >/dev/null
$L cmd "rbothercam 0" >/dev/null; sleep 1; $L cmd "headsway 3 1.0" >/dev/null; sleep 2; $L cmd "vdlog 10" >/dev/null; sleep 2; $L cmd "headsway 0" >/dev/null
$L cmd "alteye 0;rebuild 0" >/dev/null; sleep 2; $L cmd "headsway 3 1.0" >/dev/null; sleep 2; $L cmd "vdlog 10" >/dev/null; sleep 2; $L cmd "headsway 0" >/dev/null
$L stop >/dev/null
