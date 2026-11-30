#!/bin/bash
# Build 58: can RigB's save aim a ranged weapon? Try likely inputs, count aim mode ticks. HUD Follows head (head aiming on).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-30/aim; mkdir -p $E
sed -i 's/^HudMode=.*/HudMode=1.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "aimlog 20" >/dev/null
for p in "lt:3000" "lb:3000" "lt+rb:3000" "lb+lt:3000" "up:200 wait:800 lt:3000" "rb+lt:3000"; do
  n0=$(grep -c "^ *[0-9.]* AIM tick" $G/WoLongVR.log); $L pad "$p" >/dev/null; sleep 1; n1=$(grep -c "^ *[0-9.]* AIM tick" $G/WoLongVR.log)
  echo "$p -> aim log lines $((n1-n0))"
done
sleep 5; grep HEADAIM $G/WoLongVR.log | tail -3 | cut -c1-120
$L stop >/dev/null; sed -i 's/^HudMode=.*/HudMode=0.000/' $G/WoLongVR.ini; $L release >/dev/null
