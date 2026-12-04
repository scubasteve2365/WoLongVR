#!/bin/bash
# Build 68 lab: source view of the rebuilt eye at 72 Hz (green own held, red drawn eye, blue own past the edge, yellow drawn with no own): still, head sway, head slide, stick turn.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/viz72; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
sed -i 's/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=4.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rbmvfix 0;rbviz 1" >/dev/null; sleep 3
for r in a b; do
  $L cmd "eyes $E/still$r" >/dev/null; sleep 4
  $L cmd "headsway 6 0.5" >/dev/null; sleep 2; $L cmd "eyes $E/sway$r" >/dev/null; sleep 4; $L cmd "headsway 0" >/dev/null; sleep 1
  $L cmd "headslide 3 0.5" >/dev/null; sleep 2; $L cmd "eyes $E/slide$r" >/dev/null; sleep 4; $L cmd "headslide 0" >/dev/null; sleep 1
  ($L pad "rs:0.3,0:3000" >/dev/null &); sleep 1.5; $L cmd "eyes $E/turn$r" >/dev/null; sleep 4
done
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
cd $E && py -3.12 -c "
from PIL import Image; import numpy as np, glob
for f in sorted(glob.glob('*_[LR].bmp')):
    a=np.asarray(Image.open(f).convert('RGB')).astype(int); r,g,b=a[...,0],a[...,1],a[...,2]
    G=((g>150)&(r<40)&(b<40)).mean(); R=((r>200)&(g<40)&(b<40)).mean(); B=((b>200)&(r<40)&(g<40)).mean(); Y=((r>200)&(g>200)&(b<40)).mean()
    print(f, 'own %.1f%% drawn %.2f%% edge %.2f%% drawn-only %.2f%%'%(G*100,R*100,B*100,Y*100))"
