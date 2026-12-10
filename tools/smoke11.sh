#!/bin/bash
# smoke11.sh: 1.1 release smoke test. Launch at the fort, log must say 1.1, one Native eye pair checked by eye_check.py.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
E=C:/VRLab/evidence/WoLongVR/2026-12-10/smoke11; mkdir -p $E; rm -f $E/*
bash games/WoLongVR/tools/lock.sh take || exit 9
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
finish() { $L stop >/dev/null; sleep 3; cp $G/WoLongVR.log $E/smoke.log
  py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; bash games/WoLongVR/tools/lock.sh drop; }
trap finish EXIT
bash games/WoLongVR/tools/fort_start.sh > $E/start.txt 2>&1 || { echo start failed; exit 1; }
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
sleep 4; c "stereo 0"; sleep 10
c "eyes $E/n"; sleep 8
py -3.12 -I games/WoLongVR/tools/eye_check.py $E/n_L.bmp $E/n_R.bmp > $E/eyecheck.txt 2>&1
py -3.12 -c "
from PIL import Image;import sys
for s in 'LR': Image.open(sys.argv[1]+'_'+s+'.bmp').convert('RGB').resize((749,609)).save(sys.argv[1]+'_'+s+'.jpg',quality=88)" $E/n
rm -f $E/*.bmp
$L fps smoke11 10 > $E/fps.txt 2>&1
echo SMOKE-DONE
