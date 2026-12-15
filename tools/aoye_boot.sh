#!/bin/bash
# aoye_boot.sh: launch VR to the title only (no presses beyond the logos), for the Aoye save check (2026-12-12).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"
$L steamvr_off >/dev/null; sleep 3
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null
$L pad "wait:800 a:150 wait:6000" >/dev/null
