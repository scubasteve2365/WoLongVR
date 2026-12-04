#!/bin/bash
# Build 69 lab at 72 Hz, Rebuilt + Ultra Performance: Game's (0) against Matched-for-the-rebuild-only (5): source view and sharpness, head sway and stick turn.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/m5; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=4.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
for r in a b; do for m in 0 5; do for v in 1 0; do n=m${m}v$v$r
  $L cmd "rbmvfix $m;rbviz $v" >/dev/null; sleep 2
  $L cmd "headsway 6 0.5" >/dev/null; sleep 2; $L cmd "eyes $E/sway_$n" >/dev/null; sleep 4; $L cmd "headsway 0" >/dev/null; sleep 1
  ($L pad "rs:0.3,0:3000" >/dev/null &); sleep 1.5; $L cmd "eyes $E/turn_$n" >/dev/null; sleep 4
done; done; done
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
cd $E && py -3.12 -c "
from PIL import Image; import numpy as np, glob
for f in sorted(glob.glob('*_[LR].bmp')):
    a=np.asarray(Image.open(f).convert('RGB')).astype(int); r,g,b=a[...,0],a[...,1],a[...,2]
    if 'v1' in f:
        G=((g>150)&(r<40)&(b<40)).mean(); R=((r>200)&(g<40)&(b<40)).mean()
        if G+R>0.5: print(f, 'own %.1f%% drawn %.2f%%'%(G*100,R*100))
    else:
        l=a.mean(2); h,w=l.shape; c=l[h//3:2*h//3,w//3:2*w//3]; print(f, 'sharpness %.2f'%np.abs(np.diff(c,axis=1)).mean())"
