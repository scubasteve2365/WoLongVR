#!/bin/bash
# gh_start.sh: the fort start walk (as tools/fort_start.sh) but deploying the ghost worktree's own build
# (C:\VRLab\games\WoLongVR_ghost\build) with gh_deploy.py (lab.py's deploy and sha256 check, files from the worktree).
# Takes the shared session lock C:\VRLab\games\WoLongVR\session_lock.json as owner "ghost" (see gh_lock.sh).
# The title menu remembers its cursor in the system save (RE_NOTES 2026-12-04: after the Theater it opens the Theater),
# so the other session's system save is set aside and the known fort one (backup 2026-12-04 12:38) put in;
# gh_restore.sh puts the other session's back after the run.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"
bash games/WoLongVR_ghost/tools/gh_lock.sh take || exit 1
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
SYS=/c/Users/vrlab/Documents/KoeiTecmo/Wolong/Savedata/242422380/SYSTEMSAVEDATA00/SAVEDATA.BIN
[ -f /c/VRLab/backups/ghost_sys_aside.BIN ] || cp "$SYS" /c/VRLab/backups/ghost_sys_aside.BIN
cp /c/VRLab/backups/WoLongVR_saves_20261204_1238/Savedata/242422380/SYSTEMSAVEDATA00/SAVEDATA.BIN "$SYS"
$L steamvr_off >/dev/null; sleep 3
py -3.12 games/WoLongVR_ghost/tools/gh_deploy.py || { echo "deploy failed"; bash games/WoLongVR_ghost/tools/gh_restore.sh; exit 1; }
$L launch >/dev/null || { bash games/WoLongVR_ghost/tools/gh_restore.sh; exit 1; }
sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null; $L pad "wait:800 start:200 wait:1500 a:250 wait:20000" > /dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null; sleep 15
$L pad "wait:1000 a:300 wait:12000 a:200 wait:4000" >/dev/null; sleep 2
$L shot start || true
