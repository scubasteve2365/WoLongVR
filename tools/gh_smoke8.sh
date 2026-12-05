#!/bin/bash
# gh_smoke8.sh: ghost 74g8 smoke, one launch, Steve's RigA ini as it is (World scale 3, DLSS Balanced), Rebuilt Stereo.
# Menu Test > Rebuilt outline: Fill gaps at start (shot), cycles Off / Character only / Full / Fill gaps (MENU lines, shot);
# spins both ways eyesnc 16 (default); Ghost capture by the menu (shots), full spin, play on; native (rebuild 0, alteye 0)
# 12 s; exceptions; files listed.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_smoke74g8; mkdir -p $E; rm -f $E/*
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
gc "eyes $E/menu_default"; sleep 4
gp "a:100 wait:600 a:100 wait:600 a:100 wait:600 a:100 wait:800"; gc "eyes $E/menu_cycled"; sleep 4; key; sleep 2
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc 16 $E/s$dir"; sleep 6; done
key; sleep 1.5; gp "down:100 wait:700 a:100 wait:800"; gc "eyes $E/menu_armed"; sleep 4; key; sleep 2
spin 1.0 3000; sleep 6
key; sleep 1.5; gc "eyes $E/menu_after"; sleep 4; key; sleep 2
spin -1.0 3000; sleep 8
gc "rebuild 0;alteye 0"; sleep 12
finish; trap - EXIT
grep -E "WoLongVR build|STEREO|EXCEPTION|exception|GHOSTCAP (armed|started|done|stick)|MENU (Rebuilt outline|Ghost)|RBGAP" $E/WoLongVR.log | cut -c1-200 | tail -30
echo "== new snaps"; ls $G/vrlab_snaps | grep -vxF -f $E/snaps_before.txt | wc -l
grep -E "XRSTAT" $E/WoLongVR.log | tail -8 | cut -c1-150
py -3.12 -c "
from PIL import Image; import glob
for f in glob.glob('$E/menu_*_menu.bmp'): Image.open(f).convert('RGB').save(f[:-9] + '.png')"
py -3.12 games/WoLongVR_ghost/tools/gh_ws_score.py $E | head -12
