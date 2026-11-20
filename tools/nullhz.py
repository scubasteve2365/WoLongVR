"""Set RigB's fake headset for Wo Long VR tests (adapted from Trine5VR tools/nullhz.py, same lab, MIT).

    py -3.12 C:\\VRLab\\games\\WoLongVR\\tools\\nullhz.py <hz> [throttle]

Sets the SteamVR null driver's displayFrequency (and secondsFromVsyncToPhotons) and Wo Long's per-app throttling
(steam.app.1448440: throttling = frames to skip, prediction to match). 144 with throttle 1 gives Steve's 72 Hz on the
144 Hz virtual display (TESTING.md "Making RigB measure like Steve's headset"). Only while RigB is free for WoLongVR:
checks lab.py rigb first, closes SteamVR through lab.py steamvr_off (which checks the claim), edits the file in place.
"""
import json
import re
import subprocess
import sys
import time

LAB = ["py", "-3.12", r"C:\VRLab\tools\lab.py", "WoLongVR"]
SETTINGS = r"C:\Program Files (x86)\Steam\config\steamvr.vrsettings"
VR = ("vrserver.exe", "vrcompositor.exe", "vrmonitor.exe")

hz = int(sys.argv[1])
throttle = int(sys.argv[2]) if len(sys.argv) > 2 else 0
out = subprocess.run(LAB + ["rigb"], capture_output=True, text=True).stdout
if "free for WoLongVR" not in out:
    sys.exit("RigB is not free for WoLongVR, not touching SteamVR: " + out.strip())
print(subprocess.run(LAB + ["steamvr_off"], capture_output=True, text=True).stdout.strip())
tl = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
if any(e in tl for e in VR):
    sys.exit("SteamVR still running, settings not changed")
time.sleep(2)
s = open(SETTINGS, encoding="utf-8").read()
blk = re.search(r'"driver_null"\s*:\s*\{[^}]*\}', s)
if not blk:
    sys.exit("no driver_null section")
b = blk.group(0)
b2 = re.sub(r'("displayFrequency"\s*:\s*)[0-9.]+', r"\g<1>%d" % hz, b)
b2 = re.sub(r'("secondsFromVsyncToPhotons"\s*:\s*)[0-9.eE+-]+', r"\g<1>%.17g" % (1.0 / hz), b2)
s = s.replace(b, b2)
d = json.loads(s)
d.setdefault("steam.app.1448440", {})
d["steam.app.1448440"]["throttling"] = throttle
d["steam.app.1448440"]["prediction"] = throttle
open(SETTINGS, "w", encoding="utf-8", newline="").write(json.dumps(d, indent=3))
print("null driver %d Hz, Wo Long throttling %d (headset rate %.1f Hz)" % (hz, throttle, hz / (throttle + 1)))
