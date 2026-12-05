#!/bin/bash
# Shared RigB lock with the ghosting thread (C:\VRLab\games\WoLongVR\session_lock.json, stale after 20 min).
# lock.sh take  -> exit 0 only if no fresh lock, no game running, and our lock survives a re-read 3 s later.
# lock.sh drop  -> remove our own lock only.
cd /c/VRLab; K=games/WoLongVR/session_lock.json; L="py -3.12 tools/lab.py WoLongVR"
if [ "$1" = "drop" ]; then grep -q '"phase2"' $K 2>/dev/null && rm -f $K; exit 0; fi
if [ -f $K ]; then
  age=$(( $(date +%s) - $(stat -c %Y $K) )); grep -q '"phase2"' $K || { [ $age -lt 1200 ] && { echo "locked: $(cat $K)"; exit 1; }; }
fi
[ "$($L running)" = "yes" ] && { echo "a game is running"; exit 1; }
$L rigb | head -1 | grep -q "free" || { echo "rigb busy"; exit 1; }
echo "{\"owner\":\"phase2\",\"since\":\"$(date -u +%Y-%m-%dT%H:%M:%SZ)\"}" > $K; sleep 3
grep -q '"phase2"' $K || { echo "lost the race: $(cat $K)"; exit 1; }
[ "$($L running)" = "yes" ] && { rm -f $K; echo "a game started"; exit 1; }
exit 0
