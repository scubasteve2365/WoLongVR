#!/bin/bash
# Build 74 check: rest screen with the default Rest screen filter (Fast). GPU ms normal and in the rest screen, eye shot.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/rest; mkdir -p "$E"
m() { sleep 1.2; $L cmd "gpunow" >/dev/null; sleep 1.5; $L cmd "gpunow" >/dev/null; }
bash games/WoLongVR/tools/start2.sh || { $L stop >/dev/null; exit 1; }
c=$(grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers [0-9]*" | grep -o "[0-9]*$"); [ "${c:-100}" -gt 50 ] && { echo "stuck on a card ($c%)"; $L stop >/dev/null; exit 1; }
m
$L pad "wait:800 ls:0,0.6:1000 wait:1200 rt:300 wait:1800" >/dev/null
$L cmd "freezevr 1" >/dev/null; m; $L cmd "eyes $E/b74_rest" >/dev/null; sleep 6
grep -E "LAB gpunow|REST filter|kVersion|build 74" $G/WoLongVR.log | tail -8 | sed -E 's/^ *[0-9.]+ //' | tr '\n' '|'; echo
