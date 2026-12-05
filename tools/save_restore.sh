#!/bin/bash
# Put the 16:55 save backup back (drops slots made by lab runs). Only when no WoLong game runs and no foreign lock or aside folder.
D=/c/Users/vrlab/Documents/KoeiTecmo/Wolong/Savedata/242422380; B=/c/VRLab/backups/WoLongVR_saves_20261204_1655/Savedata/242422380
[ -d /c/VRLab/backups/ghost_aside_242422380 ] && { echo "ghost aside folder present: wait"; exit 9; }
[ -f /c/VRLab/games/WoLongVR/session_lock.json ] && grep -q ghost /c/VRLab/games/WoLongVR/session_lock.json && { echo "ghost lock: wait"; exit 9; }
[ "$(py -3.12 /c/VRLab/tools/lab.py WoLongVR running)" = "no" ] || { echo "game running: wait"; exit 9; }
rm -rf "$D/SAVEDATA01" && cp -f "$B/SAVEDATA00/"* "$D/SAVEDATA00/" && cp -f "$B/SYSTEMSAVEDATA00/"* "$D/SYSTEMSAVEDATA00/" && ls -la "$D" "$D/SAVEDATA00" && echo RESTORED
