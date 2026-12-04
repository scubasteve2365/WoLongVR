#!/bin/bash
# Build 74 smoke: fort start (native, 72 Hz), menu row Rest screen filter toggled both ways, Rebuilt Stereo on for a spin, GPU lines.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/b74; mkdir -p "$E"
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || { echo "start failed"; exit 1; }
sleep 12
$L key insert 120 >/dev/null; sleep 1.5; $L pad "rb:100 wait:700" >/dev/null
for i in 1 2 3 4 5; do $L pad "down:100 wait:400" >/dev/null; done; $L pad "a:100 wait:800" >/dev/null
$L cmd "eyes $E/menu_rest" >/dev/null; sleep 4; $L pad "a:100 wait:800" >/dev/null; $L key insert 120 >/dev/null; sleep 2
$L cmd "rebuild 6" >/dev/null; sleep 3; $L pad "rs:1.0,0:3000" >/dev/null; sleep 6; $L cmd "rebuild 0" >/dev/null; sleep 6
$L stop >/dev/null; sleep 2; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
grep -E "build 74|MENU rest|MENU Stereo|rebuild|GPU busy per draw|FAULT|crash|EXCEPTION" $G/WoLongVR.log | sed -E 's/THREADS.*GPU busy/GPU busy/' | cut -c1-160 | tail -14; grep RestFilter $G/WoLongVR.ini
py -3.12 -c "from PIL import Image; Image.open('$E/menu_rest_menu.bmp').convert('RGB').save('$E/menu_rest.png')"
