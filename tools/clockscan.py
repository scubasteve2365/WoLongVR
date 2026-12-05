"""Find the Theater scene clock in WoLong.exe memory, read only (lab tool, MIT).

    py -3.12 clockscan.py <out_dir> [passes] [gap_s]

Reads every committed read-write private region a few times while a scene plays. Keeps
float32 / float64 values that grow by the real time between reads (scene seconds, speed 1 at
30 ticks), and int32 values that grow by 30 per second (tick counters). Each region's read
time is its own, so the speed is measured per region. Prints the survivors with their region.
"""
import ctypes, ctypes.wintypes as w, subprocess, sys, time, os
import numpy as np

k = ctypes.windll.kernel32
out = subprocess.run(["tasklist", "/fi", "imagename eq WoLong.exe", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout
pid = int(out.split(",")[1].strip('"'))
h = k.OpenProcess(0x0410, False, pid)


class MBI(ctypes.Structure):
    _fields_ = [("BaseAddress", ctypes.c_void_p), ("AllocationBase", ctypes.c_void_p), ("AllocationProtect", w.DWORD),
                ("PartitionId", w.WORD), ("RegionSize", ctypes.c_size_t), ("State", w.DWORD), ("Protect", w.DWORD), ("Type", w.DWORD)]


def regions():
    a, m, r = 0, MBI(), []
    while k.VirtualQueryEx(h, ctypes.c_void_p(a), ctypes.byref(m), ctypes.sizeof(m)):
        base, size = m.BaseAddress or 0, m.RegionSize
        if m.State == 0x1000 and m.Protect in (0x04, 0x40) and m.Type == 0x20000 and size <= 512 << 20:
            r.append((base, size))
        a = base + size
        if a >= 1 << 47:
            break
    return r


def read(base, size):
    buf = (ctypes.c_char * size)()
    got = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, ctypes.c_void_p(base), buf, size, ctypes.byref(got)) or got.value != size:
        return None
    return bytes(buf)


def snap(regs):
    s = {}
    for base, size in regs:
        t = time.perf_counter(); b = read(base, size)
        if b is not None:
            s[base] = (t, b)
    return s


outdir = sys.argv[1]; passes = int(sys.argv[2]) if len(sys.argv) > 2 else 3; gap = float(sys.argv[3]) if len(sys.argv) > 3 else 4.0
os.makedirs(outdir, exist_ok=True)
regs = regions()
print("regions %d, %.0f MB" % (len(regs), sum(s for _, s in regs) / 1e6), flush=True)
prev = snap(regs)
cand = {}  # (base, kind) -> index array
for p in range(1, passes):
    time.sleep(gap)
    cur = snap([(b, len(prev[b][1])) for b in prev if (p == 1 or any(kk[0] == b for kk in cand))])
    nxt = {}
    for base, (t1, b1) in cur.items():
        t0, b0 = prev[base]
        dt = t1 - t0
        for kind, dtype, rate, lo, hi in (("f32", np.float32, 1.0, 0.0, 3600.0), ("f64", np.float64, 1.0, 0.0, 3600.0), ("i32", np.int32, 30.0, 0, 10**7)):
            n = len(b0) // np.dtype(dtype).itemsize * np.dtype(dtype).itemsize
            a0 = np.frombuffer(b0[:n], dtype); a1 = np.frombuffer(b1[:n], dtype)
            if p == 1:
                with np.errstate(all="ignore"):
                    d = a1.astype(np.float64) - a0.astype(np.float64)
                    ok = (a0 >= lo) & (a1 <= hi) & (np.abs(d - rate * dt) < 0.15 * rate * dt)
                idx = np.nonzero(ok)[0]
            else:
                idx = cand.get((base, kind))
                if idx is None or len(idx) == 0:
                    continue
                with np.errstate(all="ignore"):
                    d = a1[idx].astype(np.float64) - a0[idx].astype(np.float64)
                    idx = idx[np.abs(d - rate * dt) < 0.15 * rate * dt]
            if len(idx):
                nxt[(base, kind)] = idx
    cand = nxt
    prev.update(cur)
    print("pass %d: %d candidates" % (p, sum(len(v) for v in cand.values())), flush=True)
lines = []
for (base, kind), idx in sorted(cand.items()):
    sz = 8 if kind == "f64" else 4
    dtype = {"f32": np.float32, "f64": np.float64, "i32": np.int32}[kind]
    arr = np.frombuffer(prev[base][1][: len(prev[base][1]) // sz * sz], dtype)
    for i in idx[:200]:
        lines.append("%s %x value %s (region %x +%x)" % (kind, base + int(i) * sz, arr[i], base, int(i) * sz))
open(os.path.join(outdir, "clockscan.txt"), "w").write("\n".join(lines) + "\n")
print("\n".join(lines[:80]))
