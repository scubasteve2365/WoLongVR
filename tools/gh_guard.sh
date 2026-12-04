#!/bin/bash
# gh_guard.sh: sourced by the ghost scripts. Every command and pad input goes through gc / gp, which first check that
# the shared lock (C:\VRLab\games\WoLongVR\session_lock.json) is still owned by "ghost" and that WoLong.exe is the
# process this run launched (pid saved in /c/VRLab/backups/ghost_pid.txt by gh_start.sh). Otherwise the script ends
# at once without sending anything (lab.py cmd appends to the game's shared command file, which the next game
# reads: 2026-12-04 a ghost run whose game was gone queued commands that Phase 2's build 75 then ran).
GH_LOCK=/c/VRLab/games/WoLongVR/session_lock.json
GH_PIDF=/c/VRLab/backups/ghost_pid.txt
GH_L="py -3.12 /c/VRLab/tools/lab.py WoLongVR"
gh_pid_now() { tasklist //FI "IMAGENAME eq WoLong.exe" //FO CSV //NH 2>/dev/null | grep -i '^"WoLong.exe"' | head -1 | cut -d'"' -f4; }
gh_mine() {
  grep -q '"owner": *"ghost"' $GH_LOCK 2>/dev/null || { echo "GUARD: lock not ghost's"; return 1; }
  [ -s $GH_PIDF ] || { echo "GUARD: no launched pid"; return 1; }
  [ "$(gh_pid_now)" = "$(cat $GH_PIDF)" ] || { echo "GUARD: game $(gh_pid_now) is not the one launched ($(cat $GH_PIDF))"; return 1; }
}
gh_bail() { echo "GUARD: stopping this script, nothing more sent"; rm -f $GH_PIDF; exit 3; }
gc() { gh_mine || gh_bail; $GH_L cmd "$1" >/dev/null; }
gp() { gh_mine || gh_bail; $GH_L pad "$1" >/dev/null; }
