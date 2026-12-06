#!/bin/bash
# b91.sh: build 91 look probe (lab lookprobe 1, log only), one launch. Steve's RigA ini of 2026-12-06 (Sharp), 72 Hz
# null, fort start (daylight), camera tilted up one 200 ms step (trees, sky, character, the camp fire nearby).
# Real Rebuilt Stereo. For DLSS Balanced and Ultra Performance (live), World scale 1 and 3: 12 s standing still (the
# character idles), 12 s head sway 8 deg 1 Hz, 12 s full stick spin right, 12 s head slide 5 cm 1 Hz. LOOKPROBE every 5 s.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-06/b91; mkdir -p $E
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-06/riga_20261206_133153_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/; s/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=2.000/' | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b91.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
sleep 4; $L pad "rs:0,-1:200" >/dev/null; sleep 2
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
c "stereo 1"; sleep 5; c "rbtime 1"; c "lookprobe 1"
for dl in bal up; do
  [ $dl = up ] && { c "dlsslive 4"; sleep 8; }
  for ws in 1 3; do
    c "ws $ws"; sleep 3
    c "rbtime 1"; echo "$(date +%T) $dl w$ws still" >> $E/marks.txt; sleep 12
    echo "$(date +%T) $dl w$ws sway" >> $E/marks.txt; c "rbtime 1"; c "headsway 8 1.0"; sleep 12; c "headsway 0"
    echo "$(date +%T) $dl w$ws spin" >> $E/marks.txt; c "rbtime 1"; $L pad "rs:1,0:12000" >/dev/null
    echo "$(date +%T) $dl w$ws slide" >> $E/marks.txt; c "rbtime 1"; c "headslide 5 1.0"; sleep 12; c "headslide 0"
    sleep 2
  done
done
c "lookprobe 0"; sleep 11
echo "$(date +%T) probe off" >> $E/marks.txt
$L shot b91_end >/dev/null
echo B91-DONE
