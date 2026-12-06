#!/bin/bash
# b90.sh: build 90 edge colour scoring. Game already running from scout90.sh (Steve's RigA ini, Sharp, fort start), camera
# pitched up one 200 ms step so bare trees with thin branches stand against the sky and the character is in the middle.
# For DLSS Balanced and Ultra Performance (live), World scale 1 and 3:
#  1 native lab pair (rebuild 6, rbpair 6 6, B Sharp): control B = A first, then B = + edge colour; still, sway 8 deg 1 Hz,
#    full spins right and left twice. Scores: whole, character box, branch box, edge pixels of each.
#  2 real Rebuilt Stereo, eyesnc 16 of the branch box, edge colour off then on: sway, spin right, spin left.
#  3 cost: rbtime 1, full spin, edge colour off / on / off / on (Balanced, World scale 3).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-06/b90; mkdir -p $E; rm -f $E/*.raw $E/*.bmp
export B90_CHAR="0.42 0.38 0.62 0.72" B90_BRANCH="0.50 0.15 0.95 0.45"
S="py -3.12 -I games/WoLongVR/tools/b90_score.py"
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/b90.log; cp C:/VRLab/evidence/WoLongVR/2026-12-06/scout/ini.before $G/WoLongVR.ini
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
waitf() { for i in $(seq 1 40); do [ -f "$1" ] && return 0; sleep 1; done; return 1; }
motion() { case $1 in
  sway) c "headsway 8 1.0"; sleep 2 ;;
  spinr) ($L pad "rs:1,0:3200" >/dev/null &); sleep 1.4 ;; spinl) ($L pad "rs:-1,0:3200" >/dev/null &); sleep 1.4 ;;
  still) sleep 1 ;; esac; }
unmotion() { c "headsway 0"; sleep 2.5; }
c "rbpairf 3"; c "eyesbox 0.50 0.15 0.45 0.30"
for dl in bal up; do
  [ $dl = up ] && { c "dlsslive 4"; sleep 8; }
  for ws in 1 3; do
    c "ws $ws"; sleep 2
    c "stereo 0"; c "rebuild 6"; c "rbedgecol 0"; sleep 5
    k=0
    for m in ctl still sway spinr spinl spinr spinl; do
      k=$((k+1)); t=$E/p_${dl}_w${ws}_${k}_$m; x=""
      if [ $m = ctl ]; then c "rbedgecolb 0"; mm=still; else c "rbedgecolb 1"; mm=$m; fi
      [ $m = still ] && x=keep; sleep 0.5
      motion $mm; c "rbpair $t 6 6"; sleep 5; unmotion
      waitf ${t}_rebuiltB.txt && ( sleep 2; $S pair $t $E/scores.jsonl "$dl w$ws $m" $x >> $E/score.txt 2>&1 ) &
    done
    c "rbedgecolb -1"
    c "stereo 1"; c "rebuild 6"; sleep 5
    for ec in 0 1; do
      c "rbedgecol $ec"; sleep 1.5
      for m in sway spinr spinl; do
        t=$E/s_${dl}_w${ws}_e${ec}_$m; x=""; [ $dl = up ] && [ $ws = 3 ] && x=flip
        motion $m; c "eyesnc 16 $t"; waitf ${t}_yaw.txt; unmotion
        ( sleep 1; $S seq $t $E/scores.jsonl "$dl w$ws e$ec $m" $x >> $E/score.txt 2>&1 ) &
      done
    done
    c "rbedgecol 0"
  done
done
c "dlsslive 2"; sleep 8; c "ws 3"; c "stereo 1"; c "rebuild 6"; sleep 5; c "rbtime 1"
for ec in 0 1 0 1; do c "rbedgecol $ec"; ($L pad "rs:1,0:16000" >/dev/null &); sleep 17; done
c "rbtime 0"; c "rbedgecol 0"; sleep 1
wait
echo B90-DONE
