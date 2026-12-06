#!/bin/bash
# b92.sh: build 92 look match, one launch. Steve's RigA ini of 2026-12-06 (Sharp), 72 Hz null, fort start, camera tilted
# up one 200 ms step (trees, sky, character, camp fire). For DLSS Balanced and Ultra Performance (live), World scale 1, 3:
#  1 real Rebuilt Stereo, lookprobe 1, lookmatch 0 then 1: still, head sway 8 deg 1 Hz, full spin right (10 s each).
#  2 native lab pair (rbpair 6 6, B Sharp): control B = A, then B = look match; still, sway, spin right, spin left.
#  3 cost (Balanced, scale 3, real Rebuilt Stereo, head sway, probe off): rbtime 1, look match 0 / 1 / 0 / 1, 11 s each.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-06/b92; mkdir -p $E; rm -f $E/*
export B90_CHAR="0.42 0.38 0.62 0.72" B90_BRANCH="0.50 0.15 0.95 0.45"
S="py -3.12 -I games/WoLongVR/tools/b90_score.py"
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-06/riga_20261206_133153_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/; s/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=2.000/' | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b92.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
sleep 4; $L pad "rs:0,-1:200" >/dev/null; sleep 2
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
waitf() { for i in $(seq 1 40); do [ -f "$1" ] && return 0; sleep 1; done; return 1; }
motion() { case $1 in
  sway) c "headsway 8 1.0"; sleep 2 ;;
  spinr) ($L pad "rs:1,0:3200" >/dev/null &); sleep 1.4 ;; spinl) ($L pad "rs:-1,0:3200" >/dev/null &); sleep 1.4 ;;
  still) sleep 1 ;; esac; }
unmotion() { c "headsway 0"; sleep 2.5; }
c "rbpairf 3"
for dl in bal up; do
  [ $dl = up ] && { c "dlsslive 4"; sleep 8; }
  for ws in 1 3; do
    c "ws $ws"; sleep 2
    # 1
    c "stereo 1"; c "rebuild 6"; sleep 4; c "lookprobe 1"
    for lm in 0 1; do
      c "lookmatch $lm"; sleep 1
      c "rbtime 1"; sleep 10.5
      c "rbtime 1"; c "headsway 8 1.0"; sleep 10.5; c "headsway 0"
      c "rbtime 1"; $L pad "rs:1,0:10500" >/dev/null
      c "rbtime 1"; $L pad "rs:-1,0:10500" >/dev/null; sleep 1
    done
    c "lookprobe 0"; c "lookmatch 0"
    # 2
    c "stereo 0"; c "rebuild 6"; sleep 5
    k=0
    for m in ctl still sway spinr spinl; do
      k=$((k+1)); t=$E/p_${dl}_w${ws}_${k}_$m; x=""
      if [ $m = ctl ]; then c "lookmatchb 0"; mm=still; else c "lookmatchb 1"; mm=$m; fi
      [ $m = still ] && x=keep; sleep 0.5
      motion $mm; c "rbpair $t 6 6"; sleep 5; unmotion
      waitf ${t}_rebuiltB.txt && ( sleep 2; $S pair $t $E/scores.jsonl "$dl w$ws $m" $x >> $E/score.txt 2>&1 ) &
    done
    c "lookmatchb -1"
  done
done
# 3
c "dlsslive 2"; sleep 8; c "ws 3"; c "stereo 1"; c "rebuild 6"; sleep 5; c "headsway 8 1.0"; c "rbtime 1"
for lm in 0 1 0 1; do c "lookmatch $lm"; sleep 11; done
c "rbtime 0"; c "lookmatch 0"; c "headsway 0"; sleep 1
wait
echo B92-DONE
