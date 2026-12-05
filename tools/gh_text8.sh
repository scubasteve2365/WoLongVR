#!/bin/bash
# gh_text8.sh (menu text check only; copy of gh_smoke8.sh): ghost 74g8 smoke, one launch, Steve's RigA ini as it is (World scale 3, DLSS Balanced), Rebuilt Stereo.
# Menu Test > Rebuilt outline: Fill gaps at start (shot), cycles Off / Character only / Full / Fill gaps (MENU lines, shot);
# spins both ways eyesnc 16 (default); Ghost capture by the menu (shots), full spin, play on; native (rebuild 0, alteye 0)
# 12 s; exceptions; files listed.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_text74g8; mkdir -p $E; rm -f $E/*
cp $G/WoLongVR.ini $E/ini_before.txt; ls $G/vrlab_snaps > $E/snaps_before.txt 2>/dev/null
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  cp $G/WoLongVR.ini $E/ini_after_run.txt; cp $E/ini_before.txt $G/WoLongVR.ini; rm -f $GH_PIDF
  bash games/WoLongVR_ghost/tools/gh_restore.sh; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
GH_INI_SET="StereoMode=1" bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
grep "^INI" $E/start.txt
sleep 8
spin() { gh_mine || gh_bail; ($GH_L pad "rs:$1,0:$2" >/dev/null &); }
key() { gh_mine || gh_bail; $GH_L key insert 120 >/dev/null; }
key; sleep 1.5; gp "rb:100 wait:500 rb:100 wait:500 rb:100 wait:700 down:100 wait:300 down:100 wait:700"
gc "eyes $E/menu_text"; sleep 4; key; sleep 2
finish; trap - EXIT
grep -cE "EXCEPTION|exception" $E/WoLongVR.log
py -3.12 -c "
from PIL import Image; import glob
for f in glob.glob('$E/menu_*_menu.bmp'): Image.open(f).convert('RGB').save(f[:-9] + '.png')
import os; [os.remove(f) for f in glob.glob('$E/*.bmp')]"
