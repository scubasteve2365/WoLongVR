"""Find a fixed scene step (1/30 s) in WoLong.exe memory (lab tool, MIT). Read only except `poke`.

    py -3.12 stepscan.py snap <file.npy>          addresses holding float32 1/30 (or float64 1/30) now
    py -3.12 stepscan.py new <before.npy> <out.txt> addresses holding it now that did not before
    py -3.12 stepscan.py poke <list.txt> <value>  write value (float32 or float64 as listed) to each listed address
    py -3.12 stepscan.py rate <clockscan.txt> <gap_s>  speed (units per real second) of the first 20 clocks listed
"""
import ctypes, ctypes.wintypes as w, subprocess, sys
import numpy as np

k = ctypes.windll.kernel32
out = subprocess.run(["tasklist", "/fi", "imagename eq WoLong.exe", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout
pid = int(out.split(",")[1].strip('"'))
poke = sys.argv[1] == "poke"
import time
h = k.OpenProcess(0x0438 if poke else 0x0410, False, pid)


class MBI(ctypes.Structure):
    _fields_ = [("BaseAddress", ctypes.c_void_p), ("AllocationBase", ctypes.c_void_p), ("AllocationProtect", w.DWORD),
                ("PartitionId", w.WORD), ("RegionSize", ctypes.c_size_t), ("State", w.DWORD), ("Protect", w.DWORD), ("Type", w.DWORD)]


F32 = np.float32(1.0 / 30.0).view(np.uint32)
F64 = np.float64(1.0 / 30.0).view(np.uint64)


def scan():
    a, m, hits = 0, MBI(), []
    while k.VirtualQueryEx(h, ctypes.c_void_p(a), ctypes.byref(m), ctypes.sizeof(m)):
        base, size = m.BaseAddress or 0, m.RegionSize
        if m.State == 0x1000 and m.Protect in (0x04, 0x40) and size <= 1 << 30:
            buf = (ctypes.c_char * size)(); got = ctypes.c_size_t()
            if k.ReadProcessMemory(h, ctypes.c_void_p(base), buf, size, ctypes.byref(got)):
                b = bytes(buf)[: got.value]
                u32 = np.frombuffer(b[: len(b) // 4 * 4], np.uint32)
                for i in np.nonzero(u32 == F32)[0]: hits.append(base + int(i) * 4)
                u64 = np.frombuffer(b[: len(b) // 8 * 8], np.uint64)
                for i in np.nonzero(u64 == F64)[0]: hits.append(-(base + int(i) * 8))  # negative = float64
        a = base + size
        if a >= 1 << 47: break
    return np.array(hits, dtype=np.int64)


if sys.argv[1] == "snap":
    s = scan(); np.save(sys.argv[2], s); print("hits", len(s))
elif sys.argv[1] == "new":
    before = set(np.load(sys.argv[2]).tolist()); now = scan()
    new = [x for x in now.tolist() if x not in before]
    open(sys.argv[3], "w").write("\n".join(("f64 %x" % -x) if x < 0 else ("f32 %x" % x) for x in new) + "\n")
    print("now", len(now), "new", len(new))
elif poke:
    v = float(sys.argv[3]); n = 0
    for line in open(sys.argv[2]):
        if not line.strip(): continue
        kind, ad = line.split(); ad = int(ad, 16)
        data = np.float32(v).tobytes() if kind == "f32" else np.float64(v).tobytes()
        if k.WriteProcessMemory(h, ctypes.c_void_p(ad), data, len(data), None): n += 1
    print("poked", n)
elif sys.argv[1] == "rate":
    import re
    cl = []
    for line in open(sys.argv[2]):
        m = re.match(r"(f32|f64|i32) ([0-9a-f]+)", line)
        if m: cl.append((m.group(1), int(m.group(2), 16)))
    cl = cl[:20]; fmt = {"f32": ("<f", 4), "f64": ("<d", 8), "i32": ("<i", 4)}
    import struct
    def rd():
        r = []
        for kind, ad in cl:
            f, n = fmt[kind]; buf = (ctypes.c_char * n)()
            k.ReadProcessMemory(h, ctypes.c_void_p(ad), buf, n, None); r.append(struct.unpack(f, bytes(buf))[0])
        return r
    t0 = time.perf_counter(); a = rd(); time.sleep(float(sys.argv[3])); t1 = time.perf_counter(); b = rd()
    for (kind, ad), x, y in zip(cl, a, b): print("%s %x %.3f per s" % (kind, ad, (y - x) / (t1 - t0)))
