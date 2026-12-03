#!/bin/bash
# Build 67: cost of Matched (rbmvfix 4) against the game's vectors (rbmvfix 0) in Rebuilt Stereo, standing still.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;alteye 1;rbmvfix 4" >/dev/null; sleep 12
for m in 0 4 0 4; do $L cmd "rbmvfix $m" >/dev/null; sleep 11; done
$L stop >/dev/null
grep -E "CMD rbmvfix|STAT 5|GPU per draw|CPU pair" /d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log | awk '$1>95' | cut -c1-100
