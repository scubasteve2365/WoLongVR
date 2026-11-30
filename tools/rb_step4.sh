#!/bin/bash
# Build 45: right eye rebuilt from the left in native stereo, scored against the real right eye (start area and fort).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log; E=C:/VRLab/evidence/WoLongVR/2026-11-30/rb; mkdir -p $E
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 2" >/dev/null; sleep 10; $L cmd "rbscore $E/${1:-a}" >/dev/null; sleep 8
grep -E "REBUILD|EXCEPTION|CPU pair" $G | tail -8 | cut -c1-200
echo "running $($L running)"; $L stop >/dev/null; $L release >/dev/null
py -3.12 -I games/WoLongVR/tools/rb_score.py $E/${1:-a}
