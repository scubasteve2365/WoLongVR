#!/bin/bash
# gh_ws.sh <tag>: ghost 74g7, one launch. Steve's RigA ini of 2026-12-05 (WorldScale 3, DLSS Balanced, 4336x3772,
# edge margin 0, pitch locked, Rebuilt Stereo) on RigB, 72 Hz null, fort start. Guarded (gh_guard.sh); ini restored after.
# 1 real Rebuilt Stereo, standing still, full-speed right-stick spins both ways, eyesnc 16 (character box, full size):
#   world scale 1 (lab so far), then 3 (Steve) twice; then 3 with Resolve2 (rbedge 18); then 3 with head sway 4 deg 1.5 Hz + slide 3 cm 1.2 Hz; then still.
# 2 native lab paired (rebuild from the other eye on the same frame, against the real eye): world scale 1 and 3,
#   full-speed spin right, 4 frames each.
# 3 Ghost capture row: menu Test > Ghost capture, Armed (menu shot), close, full stick spin -> 8 pairs written as JPEG,
#   menu shot (Off, capture taken), then a spin after it (smooth play: XRSTAT), files listed.
T=${1:-ws}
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
gc "ws 1"; sleep 2
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc 16 $E/w1$dir"; sleep 6; done
gc "ws 3"; sleep 2
for k in 1 2; do for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc 16 $E/w3$dir$k"; sleep 6; done; done
gc "rbedge 18"; sleep 2   # Resolve2: holes neither picture sees filled from nearby background, never from a far guess
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc 16 $E/r2$dir"; sleep 6; done
gc "rbedge 2"; sleep 2
gc "headsway 4 1.5;headslide 3 1.2"; sleep 2
for dir in r l; do s=1.0; [ $dir = l ] && s=-1.0; spin $s 2600; sleep 1.4; gc "eyesnc 16 $E/hm$dir"; sleep 6; done
gc "headsway 0;headslide 0"; sleep 2
gc "eyesnc 16 $E/still"; sleep 6
# 2
gc "alteye 0;rbpairf 0;rbedge 2;rbpairp 0 0 0 -1"; sleep 5
for w in 1 3; do gc "ws $w"; sleep 2
  for k in 1 2 3 4; do spin 1.0 2600; sleep 1.6; gc "rbpair $E/p${w}_$k 6 6"; sleep 3.4; done
done
gc "alteye 1"; sleep 5
# 3
key; sleep 1.5; gp "rb:100 wait:500 rb:100 wait:500 rb:100 wait:700 down:100 wait:300 down:100 wait:300 down:100 wait:700"
gc "eyes $E/menu_row"; sleep 4
gp "a:100 wait:800"; gc "eyes $E/menu_armed"; sleep 4; key; sleep 2
spin 1.0 3000; sleep 6
key; sleep 1.5; gc "eyes $E/menu_after"; sleep 4; key; sleep 2
spin -1.0 3000; sleep 8
finish; trap - EXIT
grep -E "WoLongVR build|STEREO|EXCEPTION|exception|GHOSTCAP|MENU Ghost|CMD world" $E/WoLongVR.log | cut -c1-220 | tail -50
echo "== new snaps"; ls $G/vrlab_snaps | grep -vxF -f $E/snaps_before.txt; tail -18 $G/vrlab_snaps/index.txt
grep -E "XRSTAT" $E/WoLongVR.log | tail -4 | cut -c1-200
py -3.12 -c "
from PIL import Image; import glob
for f in glob.glob('$E/menu_*_menu.bmp'): Image.open(f).convert('RGB').save(f[:-9] + '.png')"
