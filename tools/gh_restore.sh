#!/bin/bash
# gh_restore.sh: after a ghost run (game closed): the other session's whole save folder back (set aside by gh_start.sh), then the lock dropped.
SD=/c/Users/vrlab/Documents/KoeiTecmo/Wolong/Savedata/242422380; AS=/c/VRLab/backups/ghost_aside_242422380
if tasklist | grep -qi '^WoLong.exe'; then echo "game still running: saves not restored"; exit 1; fi
if [ -d $AS ]; then rm -rf $SD && mv $AS $SD; fi
SYS=$SD/SYSTEMSAVEDATA00/SAVEDATA.BIN   # older runs set aside only the system save
[ -f /c/VRLab/backups/ghost_sys_aside.BIN ] && mv -f /c/VRLab/backups/ghost_sys_aside.BIN "$SYS"
bash /c/VRLab/games/WoLongVR_ghost/tools/gh_lock.sh drop
