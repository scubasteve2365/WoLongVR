#!/bin/bash
# Build 67: how often the rebuilt eye flips to the drawn eye everywhere while the head turns; histb 1 against 0.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-03/flip; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;headsway 4 1.0" >/dev/null; sleep 4
for hb in 1 0; do $L cmd "histb $hb" >/dev/null; sleep 1; for k in 1 2 3 4 5 6 7 8 9 10; do $L cmd "rbpair $E/b${hb}_$k 6 6" >/dev/null; sleep 4.5; done; done
$L stop >/dev/null
grep RBPAIR $G/WoLongVR.log | sed 's/.*flip\///'
for f in $E/b*_rebuiltB.txt; do n=${f%_rebuiltB.txt}; echo -n "$(basename $n): "; py -3.12 -I - $n <<'PY'
import sys, numpy as np
P=sys.argv[1]
w,h,p,f=map(int,open(P+'_rebuiltB.txt').read().split()); raw=np.fromfile(P+'_rebuiltB.raw',dtype=np.uint8); raw=np.pad(raw,(0,max(0,h*p-raw.size)))[:h*p].reshape(h,p)[:,:w*4].reshape(h,w,4)[:,:,:3]
a=raw.astype(int); r,g=a[:,:,2],a[:,:,1]; n=w*h
print('drawn eye %.1f%%' % (((r>200)&(g<50)).sum()*100/n))
PY
done
