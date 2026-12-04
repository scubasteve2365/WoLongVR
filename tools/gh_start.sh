#!/bin/bash
# gh_start.sh: the fort start walk (as tools/fort_start.sh) but deploying the ghost worktree's own build
# (C:\VRLab\games\WoLongVR_ghost\build) through lab.py's own deploy, read from the worktree's lab.json.
# Takes the shared session lock C:\VRLab\games\WoLongVR\session_lock.json as owner "ghost" (see gh_lock.sh).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"
bash games/WoLongVR_ghost/tools/gh_lock.sh take || exit 1
$L steamvr_off >/dev/null; sleep 3
py -3.12 games/WoLongVR_ghost/tools/gh_deploy.py || { echo "deploy failed"; bash games/WoLongVR_ghost/tools/gh_lock.sh drop; exit 1; }
$L launch >/dev/null || exit 1; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L shot start
