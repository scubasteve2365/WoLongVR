#!/bin/bash
# rb_sweep.sh: paired A/B on the same frame (native lab, 72 Hz, DLSS Performance, fast camera spins): rebuild thresholds for B
# ("nearer move", 0 = same as A). First variant "0 0" must score exactly equal.
cd /c/VRLab; L="py -3.12 tools/lab.py WoLongVR"; G=/d/SteamLibrary/steamapps/common/WoLongFallenDynasty; E=C:/VRLab/evidence/WoLongVR/2026-12-04/sweepfull; mkdir -p $E; rm -f $E/*
py -3.12 games/WoLongVR/tools/nullhz.py 72 >/dev/null
sed -i 's/^Dlss=.*/Dlss=3.000/' $G/WoLongVR.ini
bash games/WoLongVR/tools/fort_start.sh >/dev/null 2>&1 || exit 1
$L cmd "rebuild 6;rbpairf 0" >/dev/null; sleep 6
$L cmd "rbedge 0" >/dev/null; sleep 1
for v in "0 0 0 0" "0 0 0 2" "0 0 0 6"; do set -- $v; t=n$1m$2l$3e$4
  $L cmd "rbpairp $1 $2 $3 $4" >/dev/null; sleep 1
  for k in 1 2 3; do ($L pad "rs:1.0,0:4000" >/dev/null &); sleep 2; $L cmd "rbpair $E/${t}_$k 6 6" >/dev/null; sleep 4; done
  ($L pad "rs:-1.0,0:4000" >/dev/null &); sleep 2; $L cmd "rbpair $E/${t}_4 6 6" >/dev/null; sleep 4
done
sleep 3; $L stop >/dev/null; sed -i 's/^Dlss=.*/Dlss=2.000/' $G/WoLongVR.ini
py -3.12 games/WoLongVR/tools/nullhz.py 144 >/dev/null
cd $E; for t in $(ls *_rebuilt.txt | sed 's/_[0-9]_rebuilt.txt//' | sort -u); do
  py -3.12 -I - $t <<'PY'
import sys, glob, numpy as np
t = sys.argv[1]; out = []
def load(P, n):
    w, h, p, f = map(int, open(P + n + '.txt').read().split()); raw = np.fromfile(P + n + '.raw', dtype=np.uint8); raw = np.pad(raw, (0, max(0, h * p - raw.size)))[:h * p]
    return raw.reshape(h, p)[:, :w * 4].reshape(h, w, 4)[:, :, :3].astype(np.float32)
for P in sorted(glob.glob(t + '_[0-9]_rebuilt.txt')):
    P = P[:-12]; a, b, r = load(P, '_rebuilt'), load(P, '_rebuiltB'), load(P, '_real')
    h, w = r.shape[:2]; s = (slice(int(h * .40), int(h * .95)), slice(int(w * .35), int(w * .65)))
    f = lambda x: ((np.abs(x - r).max(2) > 24)[s].mean() * 100, (np.abs(x - r).max(2) > 24).mean() * 100)
    out.append(f(a) + f(b))
o = np.array(out)
print('%-14s box A %.2f%% B %.2f%% (B-A %+.2f) | whole A %.2f%% B %.2f%% (B-A %+.2f)  [%d frames]' % (t, o[:, 0].mean(), o[:, 2].mean(), (o[:, 2] - o[:, 0]).mean(), o[:, 1].mean(), o[:, 3].mean(), (o[:, 3] - o[:, 1]).mean(), len(o)))
PY
done
