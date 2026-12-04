#!/bin/bash
# Slower start to the world at the start flag (2026-12-04: boot is slower with Steam's sign-in window up). Each pad call
# waits for the last to end. Ends standing near the flag; exit 1 if the picture is still a card.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
$L steamvr_off >/dev/null; sleep 3
$L launch >/dev/null || exit 1
for i in $(seq 1 30); do sleep 2; grep -q "VOID on" $G/WoLongVR.log && break; done; sleep 8
$L pad "wait:1000 a:200 wait:1500" >/dev/null                       # autosave notice
for i in $(seq 1 40); do sleep 2; grep -q "VOID off" $G/WoLongVR.log && break; done; sleep 3   # title screen
$L pad "wait:1000 a:200 wait:4000 a:250 wait:1500" >/dev/null        # press any button, Continue
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null
sleep 35; $L pad "wait:1000 a:200 wait:3000" >/dev/null; sleep 5     # loading card -> world
c=$(grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers [0-9]*" | grep -o "[0-9]*$"); [ "${c:-100}" -gt 50 ] && { echo "still a card ($c%)"; exit 1; }
exit 0
