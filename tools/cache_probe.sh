#!/bin/bash
# Build 33 probe: at the fort boulder, step back and forth; per stop print the freezes logged during the step and the ground brightness.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; T=games/WoLongVR/tools; E=evidence/WoLongVR/2026-11-29/look; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log
bash $T/fort_start.sh >/dev/null || exit 1
$L cmd "fakepitch -25;cachefix ${1:-1};cachelog 100000" >/dev/null
$L pad "ls:0,1:3000 ls:0,1:4000 wait:500" >/dev/null; $L pad "rs:-1,0:700 wait:300 ls:0,1:2000 wait:500" >/dev/null
n=$(wc -l < $G)
for i in $(seq 1 14); do
  bash $T/look.sh p_a "ls:0,-1:900 wait:400" >/dev/null; bash $T/look.sh p_$i "ls:0,1:900 wait:400" >/dev/null
  b=$(python $T/br.py $E/p_$i.jpg); m=$(wc -l < $G)
  echo "== stop $i brightness $b"; sed -n "$((n+1)),${m}p" $G | grep -E "CACHESTEP|FREEZE" | cut -c1-200 | awk '{$1=""; print}' | sort | uniq -c | sort -rn | head -12; n=$m
done
grep CACHE $G | grep "shadow cache fix" | tail -2 | cut -c1-260
