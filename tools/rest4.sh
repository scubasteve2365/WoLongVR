#!/bin/bash
# GPU ms per render node (left eye), normal play and the rest screen (game time stopped). 2026-12-04.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
ng() { for k in 1 2 3; do $L cmd "nodegpu" >/dev/null; sleep 1.5; $L cmd "nodegpuread" >/dev/null; sleep 0.5; done; }
bash games/WoLongVR/tools/start2.sh || { $L stop >/dev/null; exit 1; }
c=$(grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers [0-9]*" | grep -o "[0-9]*$"); [ "${c:-100}" -gt 50 ] && { echo "stuck on a card ($c%)"; $L stop >/dev/null; exit 1; }
$L cmd "drawgpu 290" >/dev/null; $L cmd "freezevr 1" >/dev/null; sleep 1; echo "== normal"; ng; $L cmd "freezevr 0" >/dev/null
$L pad "wait:800 ls:0,0.6:1000 wait:1200 rt:300 wait:2500" >/dev/null
$L cmd "freezevr 1" >/dev/null; sleep 1; $L cmd "gpunow" >/dev/null; sleep 1.5; $L cmd "gpunow" >/dev/null; echo "== rest"; ng
grep -E "LAB nodegpuread|LAB gpunow|LAB drawgpu" $G/WoLongVR.log | tail -40 | cut -c1-1700
