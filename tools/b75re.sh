#!/bin/bash
# Build 75 recheck after the shared command-file clash: lock, deploy, smoke, label shots, drop. Log copies under b75re.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=evidence/WoLongVR/2026-12-04/b75re; mkdir -p $E
bash games/WoLongVR/tools/lock.sh take || exit 9
: > $G/vrlab_command.txt
$L deploy 2>&1 | grep -c OK
bash games/WoLongVR/tools/b75.sh; cp $G/WoLongVR.log $E/smoke.log
: > $G/vrlab_command.txt
bash games/WoLongVR/tools/ui75c.sh; cp $G/WoLongVR.log $E/ui.log
$L stop >/dev/null 2>&1; py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
bash games/WoLongVR/tools/lock.sh drop; echo RECHECK-DONE
