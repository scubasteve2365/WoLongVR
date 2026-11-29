#!/bin/bash
# hudlook.sh <name> ["pad steps"]: optional pad, then save the HUD layer at a third size.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-11-29/menu
[ -n "$2" ] && $L pad "$2" >/dev/null
sleep 1; $L cmd "eyes $E/$1" >/dev/null; sleep 4
python -c "
from PIL import Image; im=Image.open('$E/$1_hud.bmp').convert('RGB'); im.resize((im.size[0]//3,im.size[1]//3)).save('$E/$1.jpg')"
echo $E/$1.jpg
