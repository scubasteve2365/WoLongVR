#!/bin/bash
# jit.sh: build 87 DLSS jitter probe. Steve's ini (World scale 1), fort start. Per DLSS (Balanced, then Ultra Performance
# live) and per stereo mode: probe off 12 s standing, probe on 12 s standing, 12 s full-speed right-stick spin.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-06/jit; mkdir -p $E
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-05/riga_20261205_164545_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/; s/^WorldScale=.*/WorldScale=1.000/; s/^StereoMode=.*/StereoMode=0/; s/^Dlss=.*/Dlss=2.000/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || { cp $E/ini.before $INI; bash games/WoLongVR/tools/lock.sh drop; exit 1; }
mark() { $L cmd "jitprobe 0" >/dev/null; echo "$(date +%T) $1" >> $E/marks.txt; }
for dl in bal up; do
  [ $dl = up ] && { $L cmd "dlsslive 4" >/dev/null; sleep 6; }
  for st in 0 1; do
    $L cmd "stereo $st" >/dev/null; sleep 6
    $L cmd "lab mark $dl stereo $st probe off" >/dev/null; sleep 12
    $L cmd "jitprobe 1" >/dev/null; sleep 12
    $L pad "rs:1,0:12000" >/dev/null; sleep 1
    $L cmd "jitprobe 0" >/dev/null; sleep 2
  done
done
cp $G/WoLongVR.log $E/jit.log
$L stop >/dev/null; sleep 3; cp $E/ini.before $INI; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo JIT-DONE
