#!/bin/bash
# Build 58: head aiming with a faked head turn while aiming (HUD Follows head): does the aim mode's yaw follow the head?
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-30/aim; mkdir -p $E
sed -i 's/^HudMode=.*/HudMode=1.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
($L pad "lt:14000" >/dev/null &); sleep 2
$L cmd "aimlog 3" >/dev/null; sleep 1
$L cmd "eyes $E/a0" >/dev/null; sleep 3
$L cmd "fakeyaw 20" >/dev/null; sleep 1; $L cmd "aimlog 3" >/dev/null; sleep 1; $L cmd "eyes $E/a20" >/dev/null; sleep 3
$L cmd "fakeyaw 0" >/dev/null; sleep 1; $L cmd "aimlog 3" >/dev/null; sleep 4
grep -E "AIM tick|HEADAIM" $G/WoLongVR.log | tail -12 | cut -c1-200
$L stop >/dev/null; sed -i 's/^HudMode=.*/HudMode=0.000/' $G/WoLongVR.ini; $L release >/dev/null
