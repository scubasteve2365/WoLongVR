#!/bin/bash
# Build 59: aim pitch from the head (Decoupled pitch, HUD Follows head). Angles before/after, a faked head tilt, and a shot with the fix off/on.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-30/aim; mkdir -p $E
sed -i 's/^HudMode=.*/HudMode=1.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
for fix in 0 1; do
  $L cmd "aimpitchabs $fix;fakepitch 0" >/dev/null
  ($L pad "lt:9000" >/dev/null &); sleep 2.5; $L cmd "aimlog 2" >/dev/null; sleep 1
  $L cmd "fakepitch 15" >/dev/null; sleep 1.5; $L cmd "aimlog 2" >/dev/null; sleep 1
  $L pad "rt:150 wait:350" >/dev/null; $L cmd "eyes $E/shot$fix" >/dev/null; sleep 4
done
$L cmd "fakepitch 0" >/dev/null
grep -E "AIM tick|HEADAIM" $G/WoLongVR.log | tail -12 | cut -c1-160
$L stop >/dev/null; sed -i 's/^HudMode=.*/HudMode=0.000/' $G/WoLongVR.ini; $L release >/dev/null
python -c "
from PIL import Image, ImageDraw
o=Image.new('RGB',(2100,913))
for i,n in enumerate(['shot0','shot1']):
    im=Image.open('$E/'+n+'_L.bmp').convert('RGB').resize((1050,913)); d=ImageDraw.Draw(im); d.line((515,456,535,456),fill=(0,255,0),width=2); d.line((525,446,525,466),fill=(0,255,0),width=2); o.paste(im,(i*1050,0))
o.save('$E/shots.jpg',quality=85)"
