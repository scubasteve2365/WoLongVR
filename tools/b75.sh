#!/bin/bash
# Build 75 smoke: fort start (native, 72 Hz), Rebuilt Stereo on with a full spin (UI dual pass), back to native, GPU and log lines.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/b75; mkdir -p "$E"
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || { echo "start failed"; exit 1; }
sleep 12
$L cmd "rebuild 6;alteye 1" >/dev/null; sleep 3; $L pad "rs:1.0,0:3000" >/dev/null; sleep 6; $L cmd "alteye 0;rebuild 0" >/dev/null; sleep 6
$L stop >/dev/null; sleep 2; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
