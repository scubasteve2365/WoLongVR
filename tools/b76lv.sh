#!/bin/bash
# Build 76: rest menu and level up screen at the start flag: HUD pictures and coverage at each step (caller holds the lock).
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/b76lv; mkdir -p $E
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
bash games/WoLongVR/tools/start2.sh || { $L stop >/dev/null; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null; echo "start failed"; exit 1; }
$L pad "wait:500 ls:0,0.6:900 wait:1500" >/dev/null
step() { sleep 3; $L cmd "eyes $E/$1" >/dev/null; sleep 6; grep "UI covers" $G/WoLongVR.log | tail -1 | grep -o "UI covers.*" | sed "s/^/$1: /"; }
step s0_world
$L pad "rt:300 wait:4000" >/dev/null; step s1_rest
$L pad "a:200 wait:3000" >/dev/null; step s2_a
$L pad "b:200 wait:2000 down:150 wait:800 a:200 wait:3000" >/dev/null; step s3_down_a
$L cmd "voidsoft 80" >/dev/null; step s4_voidsoft80
$L pad "b:200 wait:2000 b:200 wait:2000 b:200 wait:3000" >/dev/null; step s5_back
cp $G/WoLongVR.log $E/lv.log
$L stop >/dev/null; sleep 2; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
