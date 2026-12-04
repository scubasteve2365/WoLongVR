#!/bin/bash
# gh_restore.sh: after a ghost run (game closed): the other session's system save back, then the lock dropped.
SYS=/c/Users/vrlab/Documents/KoeiTecmo/Wolong/Savedata/242422380/SYSTEMSAVEDATA00/SAVEDATA.BIN
if tasklist | grep -qi '^WoLong.exe'; then echo "game still running: system save not restored"; exit 1; fi
[ -f /c/VRLab/backups/ghost_sys_aside.BIN ] && mv -f /c/VRLab/backups/ghost_sys_aside.BIN "$SYS"
bash /c/VRLab/games/WoLongVR_ghost/tools/gh_lock.sh drop
