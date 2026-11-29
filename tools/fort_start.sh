#!/bin/bash
# Launch VR and walk the usual route toward the fort; leaves the game running for interactive moves.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"
$L steamvr_off >/dev/null; sleep 3
$L deploy | grep -v OK; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L shot start
