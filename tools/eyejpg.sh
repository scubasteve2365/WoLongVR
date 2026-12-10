#!/bin/bash
# eyejpg.sh <path-without-ext>: lab `eyes` dump, keep the left eye as a small JPEG, delete the BMPs (lab tool)
L="py -3.12 C:/VRLab/tools/lab.py WoLongVR"
$L cmd "eyes $1" >/dev/null; touch C:/VRLab/games/WoLongVR/session_lock.json; sleep 5
py -3.12 -c "
from PIL import Image;import sys
Image.open(sys.argv[1]+'_L.bmp').convert('RGB').resize((749,609)).save(sys.argv[1]+'.jpg',quality=88)" "$1" && rm -f "$1"_*.bmp
