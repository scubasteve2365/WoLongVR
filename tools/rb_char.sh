#!/bin/bash
# rb_char.sh <modeA> <modeB> [setup cmds]: Rift Apart method: in native stereo at 72 Hz, DLSS Performance, the right eye rebuilt from the
# left against the real right eye, while spinning the game camera (and running), scored whole picture and character box.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/char; mkdir -p $E; rm -f $E/c*_*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
sed -i 's/^Dlss=.*/Dlss=3.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild $1;${3:-stats}" >/dev/null; sleep 6; k=0
for r in 1 2; do for mv in "rs:0.35,0:6000" "rs:-0.35,0:6000" "rs:0.7,0:6000" "ls:0,0.7:6000"; do
  k=$((k+1)); ($L pad "$mv" >/dev/null &); sleep 3; $L cmd "rbpair $E/c$k $1 $2" >/dev/null; sleep 5
done; done
sleep 4; $L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
for k in 1 2 3 4 5 6 7 8; do echo "== c$k $(py -3.12 -I games/WoLongVR/tools/rb_score.py $E/c$k | grep -E "rebuilt A|box A" | sed "s/  */ /g" | cut -c1-80 | tr "
" " ")"; done
