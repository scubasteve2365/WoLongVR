"""gh_ini_steve.py [KEY=VALUE ...]: writes the game folder's WoLongVR.ini on RigB from Steve's newest RigA ini (the newest
riga_*_WoLongVR.ini that lab.py riga_logs fetched into C:\\VRLab\\evidence\\WoLongVR\\<date>), keeping RigB's [Probe] VR=1,
then applies the overrides given (a test's own settings) and prints every setting that differs from Steve's, so a setting
such as World scale can no longer hide a fault in lab runs (2026-12-05: the lab ran World scale 1, Steve 3).
"""
import glob, os, sys

G = r"D:\SteamLibrary\steamapps\common\WoLongFallenDynasty\WoLongVR.ini"
src = sorted(glob.glob(r"C:\VRLab\evidence\WoLongVR\*\riga_*_WoLongVR.ini"), key=lambda p: os.path.basename(p))
if not src:
    print("INI no RigA ini fetched yet: run lab.py WoLongVR riga_logs"); sys.exit(1)
src = src[-1]


def read(p):
    d = {}
    if not os.path.exists(p): return d
    sec = ""
    for l in open(p, encoding="utf-8", errors="replace").read().splitlines():
        l = l.strip()
        if l.startswith("["): sec = l; continue
        if "=" in l and sec == "[Settings]":
            k, v = l.split("=", 1); d[k.strip()] = v.strip()
    return d


steve, before = read(src), read(G)
over = dict(a.split("=", 1) for a in sys.argv[1:] if "=" in a)
out = dict(steve); out.update(over)
with open(G, "w", encoding="utf-8", newline="\r\n") as f:
    f.write("[Probe]\nVR=1\n[Settings]\n")
    for k, v in out.items(): f.write("%s=%s\n" % (k, v))
print("INI from Steve's RigA ini %s" % os.path.basename(src))
for k in sorted(set(steve) | set(over)):
    if k in over and over[k] != steve.get(k):
        print("INI differs from Steve: %s=%s (Steve %s), set by this test" % (k, over[k], steve.get(k, "unset")))
for k in sorted(set(before) - set(out)):
    print("INI RigB had %s=%s, not in Steve's ini: dropped" % (k, before[k]))
print("INI note: eye size follows RigB's null driver when EyeW/EyeH are not its recommended size")
