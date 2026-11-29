#!/bin/bash
# Build 36: mod load with the shadow probes (ShadowProbes=1, build 35's hook set) and without, at the fort boulder, 40 s standing.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; T=games/WoLongVR/tools; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; INI=$G/WoLongVR.ini
for P in 1 0 1 0; do
  python - "$INI" $P <<'PY'
import sys, configparser
p, v = sys.argv[1], sys.argv[2]
t = open(p, encoding='utf-8', errors='ignore').read().splitlines()
t = [l for l in t if not l.startswith('ShadowProbes=')]
i = t.index('[Settings]') + 1 if '[Settings]' in t else len(t)
t.insert(i, 'ShadowProbes=' + v); open(p, 'w').write('\n'.join(t) + '\n')
PY
  bash $T/fort_start.sh >/dev/null || exit 1
  $L cmd "fakepitch -25" >/dev/null
  $L pad "ls:0,1:3000 ls:0,1:4000 wait:500" >/dev/null; $L pad "rs:-1,0:700 wait:300 ls:0,1:2000 wait:500" >/dev/null
  sleep 42
  echo "== ShadowProbes=$P"; grep -m1 "HOOKED CASTER_CASCADE\|HOOK CASTER" $G/WoLongVR.log | cut -c1-80
  grep -E "THREADS|CPU pair" $G/WoLongVR.log | tail -12 | cut -c1-150
  $L stop >/dev/null; sleep 5
done
