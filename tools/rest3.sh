#!/bin/bash
# Rest screen GPU with game time stopped (freezevr 1, so the bandit cannot close it), then each node vtable group in $@ skipped.
# One pad call only. Output: gpunow ms for rest base and each skip.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/rest; mkdir -p "$E"
m() { sleep 1.2; $L cmd "gpunow" >/dev/null; sleep 1.2; $L cmd "gpunow" >/dev/null; }
if [ "$($L running)" != "yes" ]; then
  bash games/WoLongVR/tools/start2.sh || { $L stop >/dev/null; exit 1; }
  c=$(grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers [0-9]*" | grep -o "[0-9]*$"); [ "${c:-100}" -gt 50 ] && { echo "stuck on a card ($c%)"; $L stop >/dev/null; exit 1; }
  m; echo "normal: $(grep 'LAB gpunow' $G/WoLongVR.log | tail -2 | sed -E 's/.*gpunow ([0-9.]+).*/\1/' | tr '\n' ' ')"
  $L pad "wait:800 ls:0,0.6:1000 wait:1200 rt:300 wait:2500" >/dev/null
  $L cmd "freezevr 1" >/dev/null; sleep 1
fi
$L cmd "eyes $E/rest_frozen" >/dev/null
m; echo "rest: $(grep 'LAB gpunow' $G/WoLongVR.log | tail -2 | sed -E 's/.*gpunow ([0-9.]+).*/\1/' | tr '\n' ' ')"
for g in "$@"; do
  $L cmd "nodeskip ${g//,/ }" >/dev/null; m; $L cmd "eyes $E/sk_${g//,/_}" >/dev/null; sleep 0.5
  echo "skip $g: $(grep 'LAB gpunow' $G/WoLongVR.log | tail -2 | sed -E 's/.*gpunow ([0-9.]+).*/\1/' | tr '\n' ' ')"
  $L cmd "nodeskip 0" >/dev/null
done
m; echo "rest again: $(grep 'LAB gpunow' $G/WoLongVR.log | tail -2 | sed -E 's/.*gpunow ([0-9.]+).*/\1/' | tr '\n' ' ')"
