#!/bin/bash
# Rest screen filter draw (pixel shader a7684d2416cff1a1) on and skipped: GPU ms and eye pictures. 2026-12-04.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/rest; mkdir -p "$E"
m() { sleep 1.2; $L cmd "gpunow" >/dev/null; sleep 1.5; $L cmd "gpunow" >/dev/null; }
bash games/WoLongVR/tools/start2.sh || { $L stop >/dev/null; exit 1; }
c=$(grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers [0-9]*" | grep -o "[0-9]*$"); [ "${c:-100}" -gt 50 ] && { echo "stuck on a card ($c%)"; $L stop >/dev/null; exit 1; }
$L pad "wait:800 ls:0,0.6:1000 wait:1200 rt:300 wait:2500" >/dev/null
$L cmd "freezevr 1" >/dev/null; m; $L cmd "eyes $E/f_on" >/dev/null; sleep 1
$L cmd "psskip a7684d2416cff1a1" >/dev/null; m; $L cmd "eyes $E/f_off" >/dev/null; sleep 1
$L cmd "psskip 0" >/dev/null; m
grep -E "LAB gpunow|LAB psskip" $G/WoLongVR.log | tail -8 | sed -E 's/^ *[0-9.]+ //' | tr '\n' '|'; echo
