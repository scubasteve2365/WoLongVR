#!/bin/bash
# Eye-mismatch hunt: spirit attacks at the fort start, native stereo; right eye rebuilt from the left only (mode 1)
# and the real right eye dumped at the same frame, so effects drawn differently per eye show as blobs, not edges.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-12-04/spirit; mkdir -p "$E"
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;rbpairf 0" >/dev/null; sleep 4
$L cmd "rbpair $E/idle 1 1" >/dev/null; sleep 4
for k in 1 2 3 4; do ($L pad "y:700 wait:1500" >/dev/null &); sleep 0.9; $L cmd "rbpair $E/sp$k 1 1" >/dev/null; sleep 4; done
for k in 1 2; do ($L pad "rb:100 wait:100 y:300 wait:1500" >/dev/null &); sleep 0.8; $L cmd "rbpair $E/ma$k 1 1" >/dev/null; sleep 4; done
for k in 1 2; do ($L pad "x:150 wait:250 x:150 wait:250 x:150 wait:1000" >/dev/null &); sleep 0.6; $L cmd "rbpair $E/at$k 1 1" >/dev/null; sleep 4; done
$L cmd "eyes $E/end" >/dev/null; sleep 4; $L stop >/dev/null
