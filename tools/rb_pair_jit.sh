#!/bin/bash
# rb_pair.sh <modeA> <modeB>: paired scores of two rebuild modes on the same frame while turning and walking.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb; mkdir -p $E
rm -f $E/p*_*
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild $1;rbjit 0;jitlog" >/dev/null; sleep 6; $L cmd "jitlog" >/dev/null; k=0
for mv in "rs:0.35,0:6000" "ls:0,0.7:6000" "rs:-0.35,0:6000" "ls:0,-0.7:6000" "ls:0.7,0:6000" "ls:-0.7,0:6000"; do
  k=$((k+1)); ($L pad "$mv" >/dev/null &); sleep 3; $L cmd "rbpair $E/p$k $1 $2" >/dev/null; sleep 5
done
sleep 4; $L stop >/dev/null; $L release >/dev/null
for k in 1 2 3 4 5 6; do echo "== p$k"; py -3.12 -I games/WoLongVR/tools/rb_score.py $E/p$k | grep rebuilt; done
