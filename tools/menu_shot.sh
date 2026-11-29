#!/bin/bash
# menu_shot.sh <name>: launch, open the mod menu, two rows down, save the menu panel as PNG; log UIART lines.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; E=C:/VRLab/evidence/WoLongVR/2026-11-29/menu
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L key insert 120 >/dev/null; sleep 1.5; $L pad "down:100 wait:250 down:100 wait:600" >/dev/null; $L cmd "eyes $E/$1" >/dev/null; sleep 4
$L pad "rb:100 wait:600" >/dev/null; $L cmd "eyes $E/${1}b" >/dev/null; sleep 4; $L key insert 120 >/dev/null
grep -E "UIART|MENU panel|EXCEPTION" /d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log | head -5
python -c "
from PIL import Image
for n in ('$1','${1}b'): Image.open('$E/'+n+'_menu.bmp').convert('RGB').save('$E/'+n+'.png')"
$L stop >/dev/null; $L release >/dev/null
