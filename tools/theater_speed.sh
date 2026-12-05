#!/bin/bash
# Theater entry N with lab command(s) $2 sent after launch (e.g. "mono 1"); prints the scene's VOID off -> VOID on span.
# Session lock (shared with the ghosting thread): owner phase2.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; K=games/WoLongVR/session_lock.json
N=${1:-5}; C=${2:-}; T=${3:-sp}
$L steamvr_off >/dev/null; sleep 3; $L launch >/dev/null || { exit 1; }; sleep 8
[ -n "$C" ] && $L cmd "$C" >/dev/null; sleep 12
$L pad "wait:800 a:150 wait:6000" >/dev/null
$L pad "wait:500 a:150 wait:5000" >/dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
for i in $(seq 2 $N); do $L pad "down:100 wait:500" >/dev/null; done
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null
for i in $(seq 1 40); do sleep 3; [ $i = 3 ] && $L cmd "eyes C:/VRLab/evidence/WoLongVR/2026-12-04/theater/${T}" >/dev/null; [ $(grep -c "VOID" $G/WoLongVR.log) -ge 1 ] && tail -3 $G/WoLongVR.log | grep -q "VOID on" && break; done
sleep 2; $L stop >/dev/null
cp $G/WoLongVR.log evidence/WoLongVR/2026-12-04/theater/$T.log
grep -E "VOID|LAB|CMD|STAT 5" evidence/WoLongVR/2026-12-04/theater/$T.log | awk '$1>60' | sed -E 's/\| per frame.*//' | cut -c1-150 | tail -12
