#!/bin/bash
# Build 63: DLSS constants per eye, native and Rebuilt Stereo, turning.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
($L pad "rs:0.4,0:4000" >/dev/null &); sleep 1.5; $L cmd "slconst 6" >/dev/null; sleep 3
$L cmd "rebuild 6;alteye 1" >/dev/null; sleep 3; ($L pad "rs:0.4,0:4000" >/dev/null &); sleep 1.5; $L cmd "slconst 6" >/dev/null; sleep 3
grep SLCONST $G/WoLongVR.log | cut -c1-260
$L stop >/dev/null; $L release >/dev/null
