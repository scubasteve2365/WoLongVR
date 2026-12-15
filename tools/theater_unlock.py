"""Theater entries on RigB (lab only, MIT). Reads or fills the system save's list of seen Theater scenes in the running game.
  py -3.12 theater_unlock.py read          print every Theater entry the title menu knows and whether the save has it
  py -3.12 theater_unlock.py fill <empty>  write the missing base-game entries into empty slots (slot value <empty>, e.g. 0)

How the title menu builds its Theater list (WoLong.exe 1.0.26.0, static, TheaterMenu vtable slot 6 = exe+12428e0):
126 hard-coded scene ids; for each: seen = exe+1241340(system save, id), which looks the id up in the scene table
(T = [[exe+4136840]+0xf8], count T+8, stride T+0xc, records from T+0x20, record+0 id) and searches record+4 in the
system save's array of 130 dwords at save+0xb9e8 (save = [[exe+412c538]+0xfe1df8], exe+f09690).
Shown if seen, record+0xe9 != 0, and the add-on check exe+1256290(record+0x1a4) passes (0 = base game, 1..3 = add-ons,
bits 3..5 of [exe+311a058]). The game writes the system save itself later (title menu actions), so a fill persists.
"""
import ctypes, struct, subprocess, sys

IDS = [int(x, 16) for x in """0 1b93de00 7db0617f 1e243d00 7096aa7f 15d56200 28573b80 6217aeff 7904547f 1fb46400 4142357f 13bec100
ed71e80 7de405ff 67bb4f7f 7d3b72ff 5ba9087f 1b964800 222c8980 334fc500 29341280 39d2a00 181fe380 675db6ff 6b523c7f 426aabff
6c3f5d7f 596748ff 69fd867f 6810cdff 3654f780 6a0e7aff b4ff080 2a419000 1d4ab180 4c954cff 3d837a80 264ef200 112a8b80 58ddbeff
f22480 432af3ff 251e8580 7d69d0ff 1215ee80 33679600 9709f80 515b82ff 3388d880 1736d800 258ad980 4674d4ff 1804e280 3e6aba00
51f7337f 7b17c6ff 6c640c7f a753c00 325fad80 2c465900 1a05680 5a8de17f 5d8bbcff 30602a80 1966e180 4500bcff e012a80 795e200
7515bb7f 15dc2f00 fb6d480 459ce3ff 1188b580 5ceb40ff 5519e80 741de17f 50dbbcff 18c0e180 24748600 5609cf7f c4ff300 206b8880
774ec7ff 11030980 60cc44ff 32be9280 30fdaa00 31fe6380 33c23700 3824bc80 45f32bff 23a5dd80 6d33c8ff 980680 2e414e00 4a1fe17f
2aade180 7fe5617f 4e4d617f 604d3cff e1baa80 11466200 3a043b80 2110af00 6019547f 7e7563ff 68ff357f 53e5617f 2f853d00 73aa80
1a3e6200 7f1c3b7f 31c8af00 686e180 df15480 54ed63ff 4597357f f7ee180 d0ee180 a08bd00 5ee92a7f 34dde200 33d3e180 6d642eff
291ed480 1964e400""".split()]

k = ctypes.windll.kernel32; psapi = ctypes.windll.psapi
out = subprocess.run(["tasklist", "/fi", "imagename eq WoLong.exe", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout
if "WoLong.exe" not in out: sys.exit("WoLong.exe is not running")
pid = int(out.split(",")[1].strip('"'))
h = k.OpenProcess(0x0438, False, pid)
mods = (ctypes.c_void_p * 1)(); need = ctypes.c_ulong()
psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
base = mods[0]

def rd(a, n):
    b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(got)): raise SystemExit("read failed at %x" % a)
    return b.raw
q = lambda a: struct.unpack("<Q", rd(a, 8))[0]
u32 = lambda a: struct.unpack("<I", rd(a, 4))[0]

T = q(q(base + 0x4136840) + 0xf8)
cnt, stride = u32(T + 8), u32(T + 0xc)
recs = {}
for i in range(cnt):
    r = T + 0x20 + i * stride
    recs.setdefault(u32(r), r)
save = q(q(base + 0x412c538) + 0xfe1df8)
arr = list(struct.unpack("<130I", rd(save + 0xb9e8, 130 * 4)))
addon = rd(q(base + 0x311a058), 1)[0]
print("scene table %d records (stride %#x), system save at %#x, add-on bits %#x" % (cnt, stride, save, addon))
print("save slots:", " ".join("%x" % v for v in arr))
rows = []
for n, sid in enumerate(IDS, 1):
    r = recs.get(sid)
    if r is None: print("%3d id %8x  not in table" % (n, sid)); continue
    val, e9, dlc = u32(r + 4), rd(r + 0xe9, 1)[0], rd(r + 0x1a4, 1)[0]
    rows.append((n, sid, val, e9, dlc))
    print("%3d id %8x  value %8x  listed %d  add-on %d  seen %s" % (n, sid, val, e9, dlc, "yes" if val in arr else "no"))
print("entries listed %d, base game %d, seen %d" % (sum(1 for r in rows if r[3]), sum(1 for r in rows if r[3] and r[4] == 0),
      sum(1 for r in rows if r[2] in arr)))

if len(sys.argv) > 2 and sys.argv[1] == "fill":
    empty = int(sys.argv[2], 0)
    want = [r[2] for r in rows if r[3] and r[4] == 0 and r[2] not in arr]
    free = [i for i, v in enumerate(arr) if v == empty]
    if len(want) > len(free): sys.exit("only %d empty slots for %d entries" % (len(free), len(want)))
    for v, i in zip(want, free): arr[i] = v
    buf = struct.pack("<130I", *arr); n = ctypes.c_size_t()
    ok = k.WriteProcessMemory(h, ctypes.c_void_p(save + 0xb9e8), buf, len(buf), ctypes.byref(n))
    print("filled %d entries: %s" % (len(want), "ok" if ok else "FAILED"))
