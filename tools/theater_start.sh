#!/bin/bash
# Launch, title menu, open Theater (title cursor on the first row). Usage: theater_start.sh [downs_to_theater=3]
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; D=${1:-3}
touch games/WoLongVR/session_lock.json
$L steamvr_off >/dev/null; sleep 3; $L launch || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null
$L pad "wait:500 a:150 wait:5000" >/dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null 2>&1
s=""; for i in $(seq 1 $D); do s="$s down:100 wait:400"; done
$L pad "$s wait:300" >/dev/null; $L shot title
$L pad "a:150 wait:9000" >/dev/null; $L shot theater
