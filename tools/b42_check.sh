#!/bin/bash
# Build 42: pair time at the fort boulder (compare build 36: 17.27..18.09 ms at 4200x3652, 144 Hz) and the Performance tab.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "fakepitch -25" >/dev/null; $L pad "ls:0,1:3000 ls:0,1:4000 wait:500" >/dev/null; $L pad "rs:-1,0:700 wait:300 ls:0,1:2000 wait:500" >/dev/null; sleep 40
grep -E "THREADS|CPU pair|XRSTAT|STAT 5" $G | tail -12 | sed -E 's/^ *[0-9.]+ //' | cut -c1-120
E=C:/VRLab/evidence/WoLongVR/2026-11-29/menu; $L key insert 120 >/dev/null; sleep 1.5; $L pad "rb:100 wait:600" >/dev/null; $L cmd "eyes $E/tab1" >/dev/null; sleep 4; $L key insert 120 >/dev/null
python -c "from PIL import Image; Image.open('$E/tab1_menu.bmp').convert('RGB').save('$E/tab1.png')"; $L stop >/dev/null; $L release | tail -1
