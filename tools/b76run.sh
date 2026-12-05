#!/bin/bash
# Lock, deploy build 76, lab run, drop. Exit 9 when RigB or the lock is busy.
cd /c/VRLab; bash games/WoLongVR/tools/lock.sh take || exit 9
py -3.12 tools/lab.py WoLongVR deploy 2>&1 | grep -c "OK"
bash games/WoLongVR/tools/b76b.sh
bash games/WoLongVR/tools/lock.sh drop; echo B76-DONE
