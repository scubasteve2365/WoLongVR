#!/bin/bash
# Title > Theater > entry N (1 = first), eye dumps every 6 s. Native stereo. Usage: theater.sh N tag [shots]
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-12-04/theater; mkdir -p "$E"
N=${1:-2}; T=${2:-th}; S=${3:-6}
$L steamvr_off >/dev/null; sleep 3; $L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null                      # autosave notice
$L pad "wait:500 a:150 wait:5000" >/dev/null                      # press any button -> title menu
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
$L cmd "eyes $E/list" >/dev/null; sleep 4
