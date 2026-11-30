#!/bin/bash
# Build 47: Performance > Stereo row from the menu, then a launch that starts in Rebuilt Stereo from the ini.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb
show() { grep -E "CPU pair|REBUILD rebuilt|STEREO|EXCEPTION" $G/WoLongVR.log | tail -3 | sed -E 's/^ *[0-9.]+ //' | cut -c1-120; }
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L key insert 120 >/dev/null; sleep 1.5; $L pad "rb:100 wait:500 right:100 wait:800" >/dev/null; $L cmd "eyes $E/menu47" >/dev/null; sleep 4; $L key insert 120 >/dev/null
sleep 10; echo "== after the menu row"; show
$L key insert 120 >/dev/null; sleep 1.5; $L pad "right:100 wait:800" >/dev/null; $L key insert 120 >/dev/null; sleep 10; echo "== back to native"; show
$L key insert 120 >/dev/null; sleep 1.5; $L pad "right:100 wait:800" >/dev/null; $L key insert 120 >/dev/null; sleep 2
$L stop >/dev/null; grep StereoMode $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1; sleep 10; echo "== new launch from the ini"; show; grep -E "STEREO|HIST Streamline" $G/WoLongVR.log | head -3 | cut -c1-140
echo "running $($L running) exceptions $(grep -c 'EXCEPTION c0' $G/WoLongVR.log)"
$L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/' $G/WoLongVR.ini; $L release >/dev/null
python -c "from PIL import Image; Image.open('$E/menu47_menu.bmp').convert('RGB').save('$E/menu47.png')"
