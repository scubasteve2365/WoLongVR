#!/bin/bash
# docs_shots.sh: README menu pictures with default settings (fresh ini), one per tab, second row selected.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-05/docs; mkdir -p $E
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before; printf '[Settings]\r\nBaselineDone=1\r\nEyeW=4200\r\nEyeH=3652\r\n' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || { cp $E/ini.before $INI; bash games/WoLongVR/tools/lock.sh drop; exit 1; }
$L key insert 120 >/dev/null; sleep 1.5
for t in general performance hud experimental modmenu; do
  $L pad "down:100 wait:600" >/dev/null; $L cmd "eyes $E/$t" >/dev/null; sleep 4; $L pad "up:100 wait:300 rb:100 wait:700" >/dev/null
done
$L key insert 120 >/dev/null
cp $G/WoLongVR.log $E/docs.log
$L stop >/dev/null; sleep 3; cp $E/ini.before $INI; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop
py -3.12 -c "
from PIL import Image
for n in ('general','performance','hud','experimental','modmenu'): Image.open('$E/'+n+'_menu.bmp').convert('RGB').save('$E/menu_'+n+'.png')"
rm -f $E/*.bmp; echo DOCS-DONE
