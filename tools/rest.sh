#!/bin/bash
# Rest screen at the start flag (Steve build 73: GPU 8.5 -> 15.5 ms a draw). Node list normal vs rest, GPU per draw,
# then optional node skips while resting: rest.sh "<rva> <rva>" ...
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/rest; mkdir -p "$E"
gpu() { sleep 11; grep "GPU busy per draw" $G/WoLongVR.log | tail -2 | sed -E 's/.*GPU busy per draw ([0-9.]+).*/\1/' | tr '\n' ' '; }
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
c=$(grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers [0-9]*" | grep -o "[0-9]*$"); [ "${c:-100}" -gt 50 ] && { echo "stuck on a card ($c%), stopping"; $L stop >/dev/null; exit 1; }
$L cmd "nodelog" >/dev/null; echo "normal: $(gpu)"
($L pad "wait:800 ls:0,0.6:1200 wait:1500 rt:300 wait:150000" >/dev/null &); sleep 10
$L cmd "nodelog" >/dev/null; $L cmd "eyes $E/rest" >/dev/null; echo "rest: $(gpu)"
for s in "$@"; do $L cmd "nodeskip $s" >/dev/null; echo "skip $s: $(gpu)"; $L cmd "eyes $E/skip_${s// /_}" >/dev/null; sleep 3; done
$L cmd "nodeskip 0" >/dev/null; echo "after: $(gpu)"
$L stop >/dev/null
