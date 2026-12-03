#!/bin/bash
# Build 67: rebuild score (native stereo, right eye rebuilt from left + its own last picture) standing still, head sliding,
# head turning (sway) and stick turning; the paired second picture shows where each pixel came from (green own, red drawn eye,
# blue own past the drawn eye's edge, yellow drawn eye without own). rb_head.sh <Dlss ini value> <tag> [lab commands first]
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-03/head_$2; mkdir -p $E; rm -f $E/*
sed -i "s/^Dlss=.*/Dlss=$1.000/" $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;${3:-histb 0}" >/dev/null; sleep 6
sc() { $L cmd "rbpair $E/$1 6 6" >/dev/null; sleep 8; }
sc still1
$L cmd "headsway 4 1.0" >/dev/null; sleep 2; sc sway1; sc sway2; $L cmd "headsway 0" >/dev/null
$L cmd "headslide 4 1.0" >/dev/null; sleep 2; sc slide1; sc slide2; $L cmd "headslide 0" >/dev/null
($L pad "rs:0.35,0:14000" >/dev/null &); sleep 2; sc turn1; sleep 5
$L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
for n in still1 sway1 sway2 slide1 slide2 turn1; do echo "== $n"; [ -f $E/${n}_real.txt ] || continue
  py -3.12 -I games/WoLongVR/tools/rb_score.py $E/$n | grep -E 'rebuilt A'; py -3.12 -I games/WoLongVR/tools/rb_shift.py $E/$n | head -1
  py -3.12 -I - "$E/$n" <<'PY'
import sys, numpy as np
P=sys.argv[1]
w,h,p,f=map(int,open(P+'_rebuiltB.txt').read().split()); raw=np.fromfile(P+'_rebuiltB.raw',dtype=np.uint8)[:h*p].reshape(h,p)[:,:w*4].reshape(h,w,4)[:,:,:3].astype(int)
b,g,r=raw[:,:,0],raw[:,:,1],raw[:,:,2]
n=w*h; own=((g>100)&(r<50)).sum(); drawn=((r>200)&(g<50)).sum(); edge=((b>200)&(r<50)&(g<50)).sum(); yel=((r>200)&(g>200)).sum()
print('source: own %.1f%% drawn eye %.1f%% own past edge %.1f%% drawn only %.1f%%'%(own*100/n,drawn*100/n,edge*100/n,yel*100/n))
PY
done
