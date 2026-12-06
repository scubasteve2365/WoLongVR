#!/bin/bash
# b88.sh: build 88 Rebuilt sharpness scoring, one launch. Steve's RigA ini of 2026-12-05 (EyeW/H 4200x3652 on RigB),
# 72 Hz null, fort start. For DLSS Balanced and Ultra Performance (live), World scale 1 and 3:
#  1 real Rebuilt Stereo, eyesnc 16 full-res crops (box .30 .15 .35 .80), filters 0 3 1, under head sway 8 deg 1 Hz,
#    head slide 5 cm 1 Hz, full stick spin right, full stick spin left: pulse, steadiness, foliage shimmer.
#  2 native lab pair (rebuild 6, rbpair path 6 6): A Soft against B filter 0 (control), 3, 1; still, sway, spin.
#  3 cost: rbtime 1, full stick spin 14 s per filter (Balanced, World scale 3 only).
# Scoring: tools/b88_score.py into $E/scores.jsonl; captures deleted as soon as they are scored.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-06/b88; mkdir -p $E; rm -f $E/*
S="py -3.12 -I games/WoLongVR/tools/b88_score.py"
bash games/WoLongVR/tools/lock.sh take || exit 9
$L deploy 2>&1 | grep -c OK
INI=$G/WoLongVR.ini; cp $INI $E/ini.before
tr -d '\r' < C:/VRLab/evidence/WoLongVR/2026-12-05/riga_20261205_164545_WoLongVR.ini | sed 's/^EyeW=.*/EyeW=4200/; s/^EyeH=.*/EyeH=3652/; s/^WorldScale=.*/WorldScale=1.000/; s/^StereoMode=.*/StereoMode=1/; s/^Dlss=.*/Dlss=2.000/; /^RbFilter=/d' | sed 's/$/\r/' > $INI
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b88.log; cp $E/ini.before $INI
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
sleep 6
c() { $L cmd "$1" >/dev/null; }
room() { while [ $(df --output=avail -k /c | tail -1) -lt 3000000 ]; do sleep 3; done; }
waitf() { for i in $(seq 1 40); do [ -f "$1" ] && return 0; sleep 1; done; return 1; }
motion() { case $1 in
  sway) c "headsway 8 1.0"; sleep 2 ;; slide) c "headslide 5 1.0"; sleep 2 ;;
  spinr) ($L pad "rs:1,0:3200" >/dev/null &); sleep 1.4 ;; spinl) ($L pad "rs:-1,0:3200" >/dev/null &); sleep 1.4 ;;
  still) sleep 1 ;; esac; }
unmotion() { c "headsway 0"; c "headslide 0"; sleep 2.5; }
for dl in bal up; do
  [ $dl = up ] && { c "dlsslive 4"; sleep 8; }
  for ws in 1 3; do
    c "ws $ws"; sleep 2
    # 1 real Rebuilt Stereo
    c "stereo 1"; c "rebuild 6"; sleep 5; c "eyesbox 0.30 0.15 0.35 0.80"
    for f in 0 3 1; do
      c "rbfilter $f"; sleep 1.5
      for m in sway slide spinr spinl; do
        room; t=$E/s_${dl}_w${ws}_f${f}_$m
        motion $m; c "eyesnc 16 $t"
        waitf ${t}_yaw.txt; unmotion
        ( sleep 1; $S seq $t $E/scores.jsonl "$dl w$ws f$f $m" >> $E/score.txt 2>&1 ) &
      done
    done
    # 2 native lab pair
    c "stereo 0"; c "rebuild 6"; c "rbfilter 0"; sleep 5
    for f in 0 3 1; do
      c "rbpairf $f"; sleep 1
      for m in still sway spinr; do
        room; t=$E/p_${dl}_w${ws}_f${f}_$m; k=""; [ $m = still ] && [ $ws = 3 ] && k=keep
        motion $m; c "rbpair $t 6 6"; sleep 5; unmotion
        waitf ${t}_rebuiltB.txt && ( sleep 2; $S pair $t $E/scores.jsonl "$dl w$ws f$f $m" $k >> $E/score.txt 2>&1 ) &
      done
    done
    c "rbpairf 0"
  done
done
# 3 cost, Balanced World scale 3, real Rebuilt Stereo
c "dlsslive 2"; sleep 8; c "ws 3"; c "stereo 1"; c "rebuild 6"; sleep 5; c "rbtime 1"
for f in 0 3 1 0; do c "rbfilter $f"; ($L pad "rs:1,0:16000" >/dev/null &); sleep 17; done
c "rbtime 0"; sleep 1
$L shot end >/dev/null
wait
echo B88-DONE
