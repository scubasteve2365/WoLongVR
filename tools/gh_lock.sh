#!/bin/bash
# gh_lock.sh take|drop: the two Wo Long sessions share RigB; lab.py's claim cannot tell them apart.
# take: refuses while WoLong.exe runs, or the lock is someone else's and younger than 20 minutes.
F=/c/VRLab/games/WoLongVR/session_lock.json
if [ "$1" = drop ]; then grep -q '"ghost"' $F 2>/dev/null && rm -f $F; exit 0; fi
if tasklist | grep -qi '^WoLong.exe'; then echo "WoLong.exe is running: not ours"; exit 1; fi
if [ -f $F ] && ! grep -q '"ghost"' $F; then
  age=$(( $(date +%s) - $(stat -c %Y $F) ))
  if [ $age -lt 1200 ]; then echo "lock held: $(cat $F) ($age s old)"; exit 1; fi
fi
echo "{\"owner\":\"ghost\",\"since\":\"$(date -u +%Y-%m-%dT%H:%M:%SZ)\"}" > $F
# both sessions can write within the same second: read it back after a pause and give way if it is not ours any more
sleep 4
if ! grep -q '"ghost"' $F 2>/dev/null || tasklist | grep -qi '^WoLong.exe'; then echo "lost the lock: $(cat $F 2>/dev/null)"; exit 1; fi
