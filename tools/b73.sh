#!/bin/bash
# Build 73: Load best VR performance, GPU per draw before and after at the fort start (native, 72 Hz, the ini's DLSS).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/b73; mkdir -p "$E"
J=/c/Users/vrlab/Documents/KoeiTecmo/Wolong/Savedata/graphics_option.json; cp "$J" "$E/graphics_option_before.json"; cp "$G/WoLongVR.ini" "$E/ini_before.ini"
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
gpu() { sleep 25; grep "GPU busy per draw" $G/WoLongVR.log | tail -4 | sed -E 's/.*GPU busy per draw ([0-9.]+).*/\1/' | tr '\n' ' '; echo; }
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1; echo -n "before: "; gpu
$L stop >/dev/null; sleep 3
sed -i 's/^LoadPreset=.*//' $G/WoLongVR.ini; sed -i 's/^\[Settings\]/[Settings]\nLoadPreset=2/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1; echo -n "after:  "; gpu
grep -E "BASELINE" $G/WoLongVR.log | cut -c1-200
$L key insert 120 >/dev/null; sleep 1.5; $L pad "rb:100 wait:700" >/dev/null
for i in 1 2 3 4 5; do $L pad "down:100 wait:400" >/dev/null; done; $L pad "a:100 wait:800" >/dev/null
$L cmd "eyes $E/menu_set" >/dev/null; sleep 4; $L pad "a:100 wait:800" >/dev/null; $L key insert 120 >/dev/null; sleep 2
grep -E "MENU (pressed|Load)" $G/WoLongVR.log | cut -c1-160; grep LoadPreset $G/WoLongVR.ini
$L stop >/dev/null; sleep 3
cp "$J" "$E/graphics_option_after.json"; cat "$J"; echo
cp "$E/graphics_option_before.json" "$J"; cp "$E/ini_before.ini" "$G/WoLongVR.ini"
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
py -3.12 -c "from PIL import Image; Image.open('$E/menu_set_menu.bmp').convert('RGB').save('$E/menu_set.png')"
