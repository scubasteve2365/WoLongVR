#!/bin/bash
# Build 57: Rebuilt Stereo with and without the DLSS vector fix while strafing; timing and pictures of the drawn eyes.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;alteye 1" >/dev/null; sleep 8
for f in 1 0 1 0; do
  $L cmd "rbmvfix $f" >/dev/null; ($L pad "ls:1,0:4000" >/dev/null &); sleep 2.5; $L cmd "eyes $E/mvf${f}_$RANDOM" >/dev/null; sleep 3
  ($L pad "ls:-1,0:4000" >/dev/null &); sleep 4.5
done
grep -E "REBUILD rebuilt|CPU pair|REBUILD shader|EXCEPTION" $G | tail -4 | cut -c1-170; echo "running $($L running)"
$L stop >/dev/null; $L release >/dev/null
