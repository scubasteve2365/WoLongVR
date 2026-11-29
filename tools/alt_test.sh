#!/bin/bash
# Build 39: native against plain alternate eye at the fort boulder: GPU, pair time, game speed, both eyes present.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; T=games/WoLongVR/tools; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty/WoLongVR.log; E=C:/VRLab/evidence/WoLongVR/2026-11-29/alt
mkdir -p $E
bash $T/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "fakepitch -25" >/dev/null
$L pad "ls:0,1:3000 ls:0,1:4000 wait:500" >/dev/null; $L pad "rs:-1,0:700 wait:300 ls:0,1:2000 wait:500" >/dev/null
show() { grep -E "STAT 5|GPU per draw,|CPU pair|XRSTAT|LAB alt" $G | tail -5 | sed -E 's/^ *[0-9.]+ //' | cut -c1-170; }
sleep 12; echo "== native"; show; $L cmd "eyes $E/nat" >/dev/null; sleep 4
$L cmd "alteye 1" >/dev/null; sleep 12; echo "== alternate eye"; show; $L cmd "eyes $E/alt" >/dev/null; sleep 4
$L pad "rs:1,0:1500" >/dev/null; $L cmd "eyes $E/altturn" >/dev/null; sleep 4
$L cmd "alteye 0" >/dev/null; sleep 12; echo "== native again"; show
echo "running $($L running), exceptions $(grep -c 'EXCEPTION c0' $G)"; $L stop >/dev/null
