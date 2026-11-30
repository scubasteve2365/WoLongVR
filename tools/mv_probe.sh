#!/bin/bash
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 2" >/dev/null; sleep 5
($L pad "rs:0.4,0:5000" >/dev/null &); sleep 2.5; $L cmd "rbdump $E/mvt" >/dev/null; sleep 6
($L pad "rs:0,0.4:5000" >/dev/null &); sleep 2.5; $L cmd "rbdump $E/mvp" >/dev/null; sleep 6
$L stop >/dev/null; $L release >/dev/null
for n in mvt mvp; do echo "== $n"; py -3.12 -I games/WoLongVR/tools/mv_probe.py $E/$n 0; done
