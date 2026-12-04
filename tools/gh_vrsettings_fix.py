"""Puts back RigB's SteamVR null-driver lab settings after steamvr.vrsettings was cut down to defaults (2026-12-04 about
23:19Z, while C: had 0 bytes free): the driver_null section, forcedDriver null, the per-app sections and the lab values
are gone, so SteamVR runs the null driver at its defaults (90 Hz, 2064x2208 render, recommended 2528x2704) instead of
144 Hz with 3432x2984 render (recommended 4200x3652, as every SteamVR log before 23:19Z shows).
Base: C:\\VRLab\\backup\\steamvr.vrsettings.ailvr_bak (2026-11-20, the newest full copy), with displayFrequency 144 and
secondsFromVsyncToPhotons 1/144 (TESTING.md: other sessions expect 144). Keys present in the current file win over the
backup except the restored ones. Only run with SteamVR closed and no game running. The cut-down file is kept as
C:\\VRLab\\backup\\steamvr.vrsettings.cut_20261204."""
import json, shutil, subprocess, sys, os

SET = r"C:\Program Files (x86)\Steam\config\steamvr.vrsettings"
BAK = r"C:\VRLab\backup\steamvr.vrsettings.ailvr_bak"
tl = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
if any(e in tl for e in ("vrserver.exe", "vrcompositor.exe", "vrmonitor.exe", "wolong.exe")):
    sys.exit("SteamVR or the game is running: not touching the settings")
cur = json.load(open(SET, encoding="utf-8"))
if "driver_null" in cur and "forcedDriver" in cur.get("steamvr", {}):
    sys.exit("settings already have driver_null and forcedDriver: nothing to do")
if not os.path.exists(r"C:\VRLab\backup\steamvr.vrsettings.cut_20261204"):
    shutil.copy2(SET, r"C:\VRLab\backup\steamvr.vrsettings.cut_20261204")
out = json.load(open(BAK, encoding="utf-8"))
for sec, vals in cur.items():
    if isinstance(vals, dict):
        out.setdefault(sec, {}).update(vals)
    else:
        out[sec] = vals
out["driver_null"]["displayFrequency"] = 144
out["driver_null"]["secondsFromVsyncToPhotons"] = 1.0 / 144
out["steamvr"].update({"activateMultipleDrivers": True, "forcedDriver": "null", "requireHmd": False, "startDashboardFromAppLaunch": False})
json.dump(out, open(SET, "w", encoding="utf-8"), indent=3)
print("restored: driver_null", out["driver_null"], "| steamvr forcedDriver", out["steamvr"]["forcedDriver"])
