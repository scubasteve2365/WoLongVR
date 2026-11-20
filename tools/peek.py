"""Read WoLong.exe memory from outside, read only (lab tool, MIT).  py -3.12 peek.py <exe+rva hex> [count] [i32|f32|u8|hex]"""
import ctypes, ctypes.wintypes as w, struct, subprocess, sys

k = ctypes.windll.kernel32
psapi = ctypes.windll.psapi
out = subprocess.run(["tasklist", "/fi", "imagename eq WoLong.exe", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout
pid = int(out.split(",")[1].strip('"'))
h = k.OpenProcess(0x0410, False, pid)
mods = (w.HMODULE * 1)()
need = w.DWORD()
psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
base = mods[0]


def read(addr, n):
    buf = ctypes.create_string_buffer(n)
    got = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got)):
        raise SystemExit("read failed at %x" % addr)
    return buf.raw


rva = int(sys.argv[1], 16)
cnt = int(sys.argv[2]) if len(sys.argv) > 2 else 1
kind = sys.argv[3] if len(sys.argv) > 3 else "i32"
size = {"i32": 4, "f32": 4, "u8": 1, "hex": 1}[kind]
data = read(base + rva, cnt * size)
if kind == "hex":
    print(data.hex(" "))
else:
    fmt = {"i32": "i", "f32": "f", "u8": "B"}[kind]
    print(list(struct.unpack("<%d%s" % (cnt, fmt), data)))
