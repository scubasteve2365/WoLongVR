#!/bin/bash
# Build 75: Rebuilt Stereo HUD pictures with uidual 0 and 1 at the start flag (RT Rest prompt, enemy bars). Lock owner phase2.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; K=games/WoLongVR/session_lock.json
E=C:/VRLab/evidence/WoLongVR/2026-12-04/ui75c; mkdir -p $E
bash games/WoLongVR/tools/start2.sh || { $L stop >/dev/null; exit 1; }
$L cmd "rebuild 6;alteye 1" >/dev/null; sleep 4
$L pad "wait:500 ls:0,0.6:900 wait:1500" >/dev/null; sleep 1
for d in 0 1 0 1; do $L cmd "uidual $d" >/dev/null; sleep 1.5; $L pad "rs:1.0,0:3000" >/dev/null & sleep 1.6; $L cmd "eyes $E/d${d}_$RANDOM" >/dev/null; wait; sleep 2; done
sleep 4; grep -E "UIDUAL|ALTUI|uidual|FAULT" $G/WoLongVR.log | tail -6 | cut -c1-150
$L stop >/dev/null
