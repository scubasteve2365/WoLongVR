#!/bin/bash
# camcopies.sh: lab probe (2026-12-10). Finds the camera controller from the free camera FOV read, then lists which
# game code reads each copy of the camera block (read watches, 2.5 s each). Output: evidence/.../mark/hw.txt
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-10/mark
S=$(cygpath -w /c/Users/vrlab/AppData/Local/Temp/claude/026acda92230d303/6bdfe2f5-01b3-5803-a986-19844b30d605/scratchpad)
c() { $L cmd "$1" >/dev/null; touch games/WoLongVR/session_lock.json; }
FC=$(py -3.12 "$S\cam.py" | head -1 | grep -o "free 0x[0-9a-f]*" | awk '{print $2}')
c "hwbprw $(printf '%X' $((FC + 0x38)))"; sleep 2; c "hwbpoff"; sleep 1
CT=0x$(grep "HWBP off" $G/WoLongVR.log | tail -1 | grep -o "rbx [0-9a-f]*" | awk '{print $2}')
echo "free cam $FC controller $CT" > $E/hw.txt
for o in -0x210 -0x1c0 -0x170 -0xc0 0x40 0x510 0x630 0x730 0xae0 0xf00 0x1010 0x1060 0x10e0 0x12e0 0x17c0 0x19f0 0x1c90 0x2488; do
  A=$(printf '%X' $((CT + o)))
  n0=$(grep -c "HWBP writer" $G/WoLongVR.log)
  c "hwbprw $A"; sleep 2.5; c "hwbpoff"; sleep 0.8
  echo "== ctrl$o $A $(py -3.12 "$S\mem.py" r $A | cut -c1-60)" >> $E/hw.txt
  grep "HWBP writer" $G/WoLongVR.log | tail -n +$((n0 + 1)) >> $E/hw.txt
done
