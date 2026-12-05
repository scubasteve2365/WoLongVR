#!/bin/bash
# Theater entry N, length of the scene from window shots: list shot before A, then a shot every 2 s until the list is back.
# $2 = flat: the mod's xinput1_4.dll moved aside for this run (restored after). Lock must be held by the caller.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; N=${1:-5}; M=${2:-mod}
E=C:/VRLab/evidence/WoLongVR/2026-12-04/ttime_${M}_$N; mkdir -p $E
[ "$M" = flat ] && mv $G/xinput1_4.dll $G/xinput1_4.dll.off
$L steamvr_off >/dev/null; sleep 3; $L launch >/dev/null || { [ "$M" = flat ] && mv $G/xinput1_4.dll.off $G/xinput1_4.dll; exit 1; }; sleep 20
$L pad "wait:800 a:150 wait:6000" >/dev/null
$L pad "wait:500 a:150 wait:5000" >/dev/null
"/c/Program Files (x86)/Steam/steamapps/common/SteamVR/bin/win64/vrcmd.exe" --hidedashboard >/dev/null 2>&1
$L pad "down:100 wait:400 down:100 wait:400 down:100 wait:600 a:150 wait:9000" >/dev/null
for i in $(seq 2 $N); do $L pad "down:100 wait:500" >/dev/null; done
sleep 2; cp "$($L shot list | tail -1)" $E/list.png
$L pad "a:150 wait:1500" >/dev/null; sleep 1; $L pad "a:150" >/dev/null; t0=$(date +%s.%N)
for i in $(seq 1 90); do sleep 1.5; p=$($L shot s | tail -1); t=$(echo "$(date +%s.%N) - $t0" | bc); cp "$p" "$E/s_$(printf %03d $i)_${t}.png"; done
$L stop >/dev/null; sleep 3
[ "$M" = flat ] && mv $G/xinput1_4.dll.off $G/xinput1_4.dll
py -3.12 -I - "$E" <<'PY'
import sys, glob, numpy as np
from PIL import Image
E = sys.argv[1]
def im(p): a = Image.open(p).convert('L'); a = a.resize((320, 180)); return np.asarray(a).astype(float)
ref = im(E + '/list.png'); out = []
for p in sorted(glob.glob(E + '/s_*.png')):
    t = float(p.split('_')[-1][:-4]); d = np.abs(im(p) - ref).mean(); out.append((t, d))
print(' '.join('%.0f:%.0f' % x for x in out))
PY
