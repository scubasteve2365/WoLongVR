#!/bin/bash
# Unattended Theater runs: run.sh <tag> <dll path or "flat"> <first> <last> [already_in_theater]
# Relaunches after a game exit and continues with the next entry. Mod runs: the log of each launch is kept as mod_<first entry>.log.
cd /c/VRLab/games/WoLongVR_theater; L="py -3.12 C:/VRLab/tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty
tag=$1; dll=$2; n=$3; last=$4; inth=${5:-0}; E=/c/VRLab/evidence/WoLongVR/$(date +%Y-%m-%d)/theater_$tag; mkdir -p $E
if [ "$inth" = 0 ]; then
  $L stop >/dev/null 2>&1; sleep 5
  if [ "$dll" = flat ]; then [ -f $G/xinput1_4.dll ] && mv -f $G/xinput1_4.dll $G/xinput1_4.dll.off
  else rm -f $G/xinput1_4.dll.off; cp "$dll" $G/xinput1_4.dll; fi
fi
for tries in 1 2 3 4; do
  first=$n
  [ "$inth" = 0 ] && { bash tools/theater_start.sh 3 >/dev/null 2>&1 || exit 1; }
  inth=0
  py -3.12 tools/theater_all.py $tag $n $last $((n-1)) >> $E/run.txt 2>&1
  [ "$dll" != flat ] && cp $G/WoLongVR.log $E/mod_$first.log
  done_n=$(grep '"entry"' $E/run.txt | grep -v error | tail -1 | sed 's/.*"entry": \([0-9]*\).*/\1/')
  [ -z "$done_n" ] && done_n=$((n-1))
  [ "$done_n" -ge "$last" ] && break
  n=$((done_n+1)); echo "restart at $n" >> $E/run.txt
  $L stop >/dev/null 2>&1; sleep 5
done
$L stop >/dev/null 2>&1; sleep 3
