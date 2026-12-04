#!/bin/bash
# Rest screen GPU, quick windows: rest base, then with node vtables skipped ($1, default the fog node). One pad call only
# (two virtual pads at once make the game ignore input: lab 2026-12-04).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/rest; mkdir -p "$E"
SK=${1:-29353a0}; T=${2:-fog}
q() { $L cmd "gpunow" >/dev/null; }
if [ "$($L running)" != "yes" ]; then
  bash games/WoLongVR/tools/start2.sh || { $L stop >/dev/null; exit 1; }
  c=$(grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers [0-9]*" | grep -o "[0-9]*$"); [ "${c:-100}" -gt 50 ] && { echo "stuck on a card ($c%)"; $L stop >/dev/null; exit 1; }
  $L cmd "nodelog" >/dev/null
fi
q; sleep 1.5; q
$L pad "wait:800 ls:0,0.6:1000 wait:1200 rt:300 wait:14000" >/dev/null &
sleep 6.3; q; sleep 1.2; q; $L cmd "nodeskip $SK" >/dev/null; sleep 0.3; q; sleep 1.2; q; $L cmd "eyes $E/sk_$T" >/dev/null; $L cmd "nodeskip 0" >/dev/null; sleep 0.3; q; sleep 1.2; q
wait
grep "LAB gpunow" $G/WoLongVR.log | tail -8 | sed -E 's/.*gpunow ([0-9.]+).*/\1/' | tr '\n' ' '; echo " (normal, -, rest, -, skipped $T, -, rest again)"
