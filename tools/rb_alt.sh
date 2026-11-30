#!/bin/bash
# Build 46: Rebuilt Stereo (alternate eye + rebuilt other eye) against native and plain alternate eye: timing and pictures.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb; mkdir -p $E
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
show() { grep -E "STAT 5|GPU per draw,|CPU pair|REBUILD rebuilt|XRSTAT" $G | tail -5 | sed -E 's/^ *[0-9.]+ //' | cut -c1-150; }
sleep 8; echo "== native"; show
$L cmd "rebuild 2;alteye 1" >/dev/null; sleep 12; echo "== rebuilt stereo"; show; $L cmd "eyes $E/rs_still" >/dev/null; sleep 4
$L pad "rs:1,0:1500" >/dev/null; $L cmd "eyes $E/rs_turn" >/dev/null; sleep 4
$L pad "ls:0,1:2500" >/dev/null; sleep 6; echo "== rebuilt stereo after moving"; show
$L cmd "rebuild 1" >/dev/null; sleep 12; echo "== plain alternate eye"; show
$L cmd "alteye 0" >/dev/null; sleep 10; echo "== native again"; show
echo "running $($L running) exceptions $(grep -c 'EXCEPTION c0' $G)"; $L stop >/dev/null; $L release >/dev/null
python -c "
from PIL import Image
for n in ('rs_still','rs_turn'):
    a=Image.open('$E/'+n+'_L.bmp').convert('RGB'); b=Image.open('$E/'+n+'_R.bmp').convert('RGB'); w,h=a.size
    o=Image.new('RGB',(w,h//2)); o.paste(a.resize((w//2,h//2)),(0,0)); o.paste(b.resize((w//2,h//2)),(w//2,0)); o.save('$E/'+n+'.jpg',quality=85)"
