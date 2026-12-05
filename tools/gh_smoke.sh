#!/bin/bash
# gh_smoke.sh: 74g6 smoke, one launch, guarded (gh_guard.sh). The game folder's WoLongVR.ini is copied aside and put back after.
# Ini for the run: no RbClose key (must start On), StereoMode 1 (Rebuilt Stereo from the ini), DLSS as it is.
# Checks: RBCLOSE / RBTIME lines (hair fill on, its GPU cost), menu Test > Rebuilt hair fill Off and On (menu shots, MENU
# lines), RBTIME without it, native stereo (rebuild 0, alteye 0) with the row On (the pass must not run: 0 closed rebuilds),
# General > Cutscenes toggled both ways (Phase 2's row), exceptions.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_smoke74g6; mkdir -p $E; rm -f $E/*
cp $G/WoLongVR.ini $E/ini_before.txt
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  cp $G/WoLongVR.ini $E/ini_after_run.txt; cp $E/ini_before.txt $G/WoLongVR.ini
  rm -f $GH_PIDF; bash games/WoLongVR_ghost/tools/gh_restore.sh; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
sed -i '/^RbClose=/d; s/^StereoMode=.*/StereoMode=1/' $G/WoLongVR.ini
bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
sleep 12
spin() { gh_mine || gh_bail; ($GH_L pad "rs:$1,0:$2" >/dev/null &); }
key() { gh_mine || gh_bail; $GH_L key insert 120 >/dev/null; }
spin 1.0 4000; sleep 8
key; sleep 1.5; gp "rb:100 wait:500 rb:100 wait:500 rb:100 wait:700 down:100 wait:700"; gc "eyes $E/menu_on"; sleep 4
gp "a:100 wait:800"; gc "eyes $E/menu_off"; sleep 4; key; sleep 2
spin -1.0 4000; sleep 10
key; sleep 1.5; gp "a:100 wait:800"; gc "eyes $E/menu_on2"; sleep 4; key; sleep 2
spin 1.0 4000; sleep 8
gc "rebuild 0;alteye 0"; sleep 12
key; sleep 1.5; gp "rb:100 wait:500 rb:100 wait:700 down:100 wait:300 down:100 wait:300 down:100 wait:300 down:100 wait:700"; gc "eyes $E/menu_cut"; sleep 4
gp "a:100 wait:1000"; gc "eyes $E/menu_cut3d"; sleep 4; gp "a:100 wait:1000"; key; sleep 6
finish; trap - EXIT
echo "== log"; grep -E "WoLongVR build|STEREO|Stereo|RBCLOSE|RBTIME|MENU|EXCEPTION|exception|crash|FAULT|REBUILD rebuilt" $E/WoLongVR.log | grep -v "^ *[0-9.]* CMD" | cut -c1-200 | tail -40
echo "== RbClose in the ini after the run:"; grep -E "RbClose|StereoMode|CutsceneView" $E/ini_after_run.txt
py -3.12 -c "
from PIL import Image; import glob
for f in glob.glob('$E/menu_*_menu.bmp'): Image.open(f).convert('RGB').save(f[:-9] + '.png')
import os; [os.remove(f) for f in glob.glob('$E/*.bmp')]"
ls $E
