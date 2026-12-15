"""Play Theater entries one after another and measure each scene's speed from the game itself (lab only, MIT).
  py -3.12 theater_all.py <tag> <first> <last> [down_first]
The game must be at the Theater list with the cursor on entry <first> (or on entry 1 and down_first presses down first).

The Theater playback object (CTheaterMode, pointer at exe+30b4500, WoLong.exe 1.0.26.0, live 2026-12-12) holds the play
state at +0xdc (2 while an in-engine scene plays, 0 during a pre-made video, -1 in the list) and the scene's frame number at +0xe8, which counts 30 a second
when the scene plays at the right speed. Polled 10 times a second from outside (read only): scene frames, wall time,
the fastest 2 s stretch, and seconds spent above 33 frames a second. Works flat (no mod) and with the mod.
Writes evidence\\WoLongVR\\<date>\\theater_<tag>\\times.jsonl and trace_NNN.json ([wall s, frame] pairs)."""
import ctypes, json, os, struct, subprocess, sys, time
sys.path.insert(0, r"C:\VRLab\tools")
import lab  # noqa: E402

c = lab.load("WoLongVR")
tag, first, last = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
down_first = int(sys.argv[4]) if len(sys.argv) > 4 else 0
E = os.path.join(r"C:\VRLab\evidence\WoLongVR", time.strftime("%Y-%m-%d"), "theater_" + tag)
os.makedirs(E, exist_ok=True)
LOG = lab.log_path(c)

k = ctypes.windll.kernel32; psapi = ctypes.windll.psapi
out = subprocess.run(["tasklist", "/fi", "imagename eq WoLong.exe", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout
pid = int(out.split(",")[1].strip('"'))
h = k.OpenProcess(0x0410, False, pid)
mods = (ctypes.c_void_p * 1)(); need = ctypes.c_ulong()
psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
base = mods[0]


def rd(a, n):
    b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    return b.raw if k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(got)) else None


def state():
    p = rd(base + 0x30b4500, 8)
    p = struct.unpack("<Q", p)[0] if p else 0
    if not p: return None, None
    b = rd(p + 0xdc, 16)
    if not b: return None, None
    return struct.unpack("<i", b[:4])[0], struct.unpack("<I", b[12:16])[0]


import vgamepad as vg  # noqa: E402
B = vg.XUSB_BUTTON
g = vg.VX360Gamepad(); time.sleep(1.0)
hw = lab.game_window(c)


def press(btn, ms=150):
    lab.bring_front(hw)
    g.press_button(button=btn); g.update(); time.sleep(ms / 1000)
    g.release_button(button=btn); g.update(); time.sleep(0.05)


def logsize():
    try: return os.path.getsize(LOG)
    except OSError: return 0


for _ in range(down_first):
    press(B.XUSB_GAMEPAD_DPAD_DOWN); time.sleep(0.5)
time.sleep(1.5)
outf = open(os.path.join(E, "times.jsonl"), "a")
for n in range(first, last + 1):
    try: os.utime(r"C:\VRLab\games\WoLongVR\session_lock.json")
    except OSError: pass
    l0 = logsize()
    press(B.XUSB_GAMEPAD_A); time.sleep(1.5); press(B.XUSB_GAMEPAD_A)
    t0 = time.time(); trace = []; started = None; tries = 0
    while True:
        time.sleep(0.1)
        s, f = state(); t = time.time() - t0
        if s is not None and s != -1:
            if started is None: started = t
            trace.append((round(t, 2), f, s))
        elif started is not None:
            break
        if started is None and t > 30:
            if tries == 0: press(B.XUSB_GAMEPAD_A); tries = 1; continue
            break
        if t > 1500: break
    rec = {"tag": tag, "entry": n, "t0": t0, "log0": l0, "log1": logsize()}
    if len(trace) > 20:
        tr = [p for p in trace]
        # first frame change = scene start, last change = end
        i0 = next(i for i in range(1, len(tr)) if tr[i][1] != tr[0][1]) - 1
        i1 = max(i for i in range(1, len(tr)) if tr[i][1] != tr[i - 1][1])
        F = tr[i1][1] - tr[i0][1]; W = tr[i1][0] - tr[i0][0]
        fast = 0.0; over = 0.0; j = i0
        for i in range(i0, i1 + 1):
            while tr[i][0] - tr[j][0] > 2.0: j += 1
            if tr[i][0] - tr[j][0] > 1.5:
                r = (tr[i][1] - tr[j][1]) / (tr[i][0] - tr[j][0]); fast = max(fast, r)
            if i > i0 and (tr[i][1] - tr[i - 1][1]) / max(1e-3, tr[i][0] - tr[i - 1][0]) > 33: over += tr[i][0] - tr[i - 1][0]
        kinds = sorted(set(str(x[2]) for x in tr)); rec.update({"active_s": round(tr[-1][0] - tr[0][0], 1), "states": kinds, "frames": F, "wall_s": round(W, 1), "should_s": round(F / 30, 1), "speed": round(F / 30 / W, 3) if W else None,
                    "fastest_2s": round(fast, 1), "s_over_33": round(over, 1)})
    else:
        rec["error"] = "no scene seen"
    outf.write(json.dumps(rec) + "\n"); outf.flush()
    json.dump(trace, open(os.path.join(E, "trace_%03d.json" % n), "w"))
    print(json.dumps(rec), flush=True)
    if "error" in rec: print("stopping"); break
    time.sleep(3.0)
    if n < last: press(B.XUSB_GAMEPAD_DPAD_DOWN); time.sleep(1.0)
