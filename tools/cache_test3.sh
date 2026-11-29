#!/bin/bash
# Build 35: which slot bytes the second draw changes; then gone counts with cachefix 3 (20 stops) and 0 (12 stops).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; T=games/WoLongVR/tools; E=evidence/WoLongVR/2026-11-29/look; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log
bash $T/fort_start.sh >/dev/null || exit 1
$L cmd "fakepitch -25" >/dev/null
$L pad "ls:0,1:3000 ls:0,1:4000 wait:500" >/dev/null; $L pad "rs:-1,0:700 wait:300 ls:0,1:2000 wait:500" >/dev/null
$L cmd "cachefix 0" >/dev/null; sleep 1; $L cmd "cachediff" >/dev/null; sleep 1; $L cmd "cachediff" >/dev/null; sleep 1
run() { local gone=0; for i in $(seq 1 $2); do bash $T/look.sh c_a "ls:0,-1:900 wait:400" >/dev/null; bash $T/look.sh c_$1_$i "ls:0,1:900 wait:400" >/dev/null; b=$(python $T/br.py $E/c_$1_$i.jpg); [ $b -gt 100 ] && gone=$((gone+1)); echo -n "$b "; done; echo; echo "$1: gone $gone of $2"; }
$L cmd "cachefix 3" >/dev/null; sleep 1; run m3 20
grep "CACHE shadow" $G | tail -1 | cut -c1-330
$L cmd "cachefix 0" >/dev/null; run m0 12
$L cmd "cachefix 3" >/dev/null; run m3b 10
grep -E "CACHEDIFF" $G | tail -2 | cut -c1-400; grep "CPU pair" $G | tail -1 | cut -c1-90; grep -c "EXCEPTION c0" $G
grep "CACHE mapper" $G | head -16 | cut -c1-80
