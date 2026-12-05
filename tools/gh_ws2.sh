#!/bin/bash
# gh_ws2.sh <tag>: ghost 74g7b smoke, one launch. Steve's RigA ini of 2026-12-05 (WorldScale 3, DLSS Balanced, 4336x3772,
# edge margin 0, pitch locked, Rebuilt Stereo) on RigB, 72 Hz null, fort start. Guarded (gh_guard.sh); ini restored after.
# 1 menu Test > Rebuilt outline to Fill gaps (shot), spins both ways eyesnc 16; back to Character only (shot), spins.
# 2 cost: rbtime 1, standing, outline 2 / 18 alternating 11 s, twice.
# 3 Ghost capture by the menu (shots before / after), full stick spin, then play on (XRSTAT pairs, no slot).
T=${1:-ws2}
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
. games/WoLongVR_ghost/tools/gh_guard.sh
E=C:/VRLab/evidence/WoLongVR/2026-12-05/ghost_$T; mkdir -p $E; rm -f $E/*
cp $G/WoLongVR.ini $E/ini_before.txt
ls $G/vrlab_snaps > $E/snaps_before.txt 2>/dev/null
finish() { gh_mine && { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/WoLongVR.log; }
  cp $E/ini_before.txt $G/WoLongVR.ini; rm -f $GH_PIDF; bash games/WoLongVR_ghost/tools/gh_restore.sh
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; }
trap finish EXIT
{ printf '[Probe]\r\nVR=1\r\n'; tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-05/riga_20261205_073256_WoLongVR.ini | sed 's/$/\r/'; } > $G/WoLongVR.ini
grep -E "WorldScale|StereoMode|Dlss|EyeW|RbEdge|Decoupled" $G/WoLongVR.ini | tr -d '\r' | tr '\n' ' '; echo
bash games/WoLongVR_ghost/tools/gh_start.sh > $E/start.txt 2>&1 || { echo start failed; cat $E/start.txt; exit 1; }
sleep 8
spin() { gh_mine || gh_bail; ($GH_L pad "rs:$1,0:$2" >/dev/null &); }
key() { gh_mine || gh_bail; $GH_L key insert 120 >/dev/null; }
# 1
key; sleep 1.5; gp "rb:100 wait:500 rb:100 wait:500 rb:100 wait:700 down:100 wait:300 down:100 wait:700"
gc "eyes $E/menu_outline"; sleep 4
gp "a:100 wait:600 a:100 wait:800"; gc "eyes $E/menu_fill"; sleep 4; key; sleep 2
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc 16 $E/f$dir"; sleep 6; done
key; sleep 1.5; gp "a:100 wait:600 a:100 wait:800"; gc "eyes $E/menu_charonly"; sleep 4; key; sleep 2
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc 16 $E/c$dir"; sleep 6; done
# 2
gc "rbtime 1"; sleep 1
for e in 2 18 2 18; do gc "rbedge $e"; sleep 11; done
gc "rbedge 2;rbtime 0"; sleep 2
# 3
key; sleep 1.5; gp "down:100 wait:700"; gc "eyes $E/menu_row"; sleep 4
gp "a:100 wait:800"; gc "eyes $E/menu_armed"; sleep 4; key; sleep 2
spin 1.0 3000; sleep 6
key; sleep 1.5; gc "eyes $E/menu_after"; sleep 4; key; sleep 2
spin -1.0 3000; sleep 8
finish; trap - EXIT
grep -E "WoLongVR build|STEREO|EXCEPTION|exception|GHOSTCAP|MENU|CMD rbedge|RBTIME" $E/WoLongVR.log | grep -v "RBTIME GPU per rebuild: without hair fill 0 x" | cut -c1-200 | tail -60
echo "== new snaps"; ls $G/vrlab_snaps | grep -vxF -f $E/snaps_before.txt
grep -E "XRSTAT" $E/WoLongVR.log | tail -5 | cut -c1-200
py -3.12 -c "
from PIL import Image; import glob
for f in glob.glob('$E/menu_*_menu.bmp'): Image.open(f).convert('RGB').save(f[:-9] + '.png')"
