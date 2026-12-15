#!/bin/bash
# Lab 106 re-time: entries 22-28 and 44-51 on lab 106, flat re-run of 22 and 44 with traces. Needs the RigB lock (lock.sh take) first.
cd /c/VRLab/games/WoLongVR_theater; K=/c/VRLab/games/WoLongVR/session_lock.json
touchl() { touch $K; }
bash tools/theater_night.sh b106 C:/VRLab/games/WoLongVR_theater/build/xinput1_4_106.dll 22 28; touchl
bash tools/theater_night.sh b106 C:/VRLab/games/WoLongVR_theater/build/xinput1_4_106.dll 44 51; touchl
bash tools/theater_night.sh flat2 flat 22 22; touchl
bash tools/theater_night.sh flat2 flat 44 44; touchl
echo done106
