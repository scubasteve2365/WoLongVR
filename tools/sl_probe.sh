#!/bin/bash
# Build 43: Streamline tags at start and evaluate inputs in play, for the rebuild's inputs.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "sllog 40;retag0" >/dev/null; sleep 3
grep -E "SLTAG|LAB DLSS" $G/WoLongVR.log | cut -c1-230 | head -90
grep -E "HIST bits" $G/WoLongVR.log | tail -1 | cut -c1-200
$L stop >/dev/null; $L release >/dev/null; sed -i '/^SlLog=/d' $G/WoLongVR.ini
