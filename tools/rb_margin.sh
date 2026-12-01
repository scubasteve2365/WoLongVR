#!/bin/bash
# Build 66: a launch in Rebuilt Stereo with edge margin Small: eye size +2 %, lens +2 %, timing, menu row.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-01
grep -q "^StereoMode" $G/WoLongVR.ini && sed -i 's/^StereoMode=.*/StereoMode=1/' $G/WoLongVR.ini || sed -i 's/^\[Settings\]/[Settings]\nStereoMode=1/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || { echo launch failed; exit 1; }
sleep 10; grep -E "WoLongVR build|STEREO|RENDERSIZE|XR ring" $G/WoLongVR.log | head -8 | cut -c1-150; grep -E "REBUILD rebuilt|CPU pair|EXCEPTION" $G/WoLongVR.log | tail -2 | cut -c1-120
$L key insert 120 >/dev/null; sleep 1.5; $L pad "rb:100 wait:500 down:100 wait:600" >/dev/null; $L cmd "eyes $E/margin66" >/dev/null; sleep 4; $L key insert 120 >/dev/null
echo "running $($L running)"; $L stop >/dev/null; sed -i 's/^StereoMode=.*/StereoMode=0/' $G/WoLongVR.ini; $L release >/dev/null
python -c "from PIL import Image; Image.open('$E/margin66_menu.bmp').convert('RGB').save('$E/margin66.png')"
