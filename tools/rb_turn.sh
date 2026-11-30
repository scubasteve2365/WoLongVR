#!/bin/bash
# Score the rebuilt right eye against the real one while turning and while walking, rebuild modes in turn (2 drawn eye only, 3 own image first).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb; mkdir -p $E
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 2" >/dev/null; sleep 6
k=0
for mv in "rs:0.35,0:7000" "ls:0,0.7:7000" "rs:-0.35,0:7000" "ls:0,-0.7:7000"; do
  for m in ${MODES:-2 3}; do
    k=$((k+1)); $L cmd "rebuild $m" >/dev/null; ($L pad "$mv" >/dev/null &); sleep 3; $L cmd "rbscore $E/t${k}_m$m" >/dev/null; sleep 6
  done
done
grep -E "REBUILD rebuilt|EXCEPTION" $G | tail -2 | cut -c1-160; $L stop >/dev/null; $L release >/dev/null
for f in $E/t*_m*_real.txt; do b=${f%_real.txt}; echo "== $(basename $b)"; py -3.12 -I games/WoLongVR/tools/rb_score.py $b | head -1; done
