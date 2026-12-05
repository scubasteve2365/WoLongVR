"""List each thread's RIP/RSP as module+offset from a minidump, plus return-address candidates on its stack (lab tool, MIT).
    py -3.12 dmpthreads.py <file.dmp>"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
sig, ver, n, rva = struct.unpack_from('<IIII', d, 0)
streams = {}
for i in range(n):
    t, size, r = struct.unpack_from('<III', d, rva + i * 12); streams[t] = (size, r)
mods = []
if 4 in streams:
    _, r = streams[4]; cnt = struct.unpack_from('<I', d, r)[0]
    for i in range(cnt):
        o = r + 4 + i * 108; base, size = struct.unpack_from('<QI', d, o); nrva = struct.unpack_from('<I', d, o + 20)[0]
        ln = struct.unpack_from('<I', d, nrva)[0]; name = d[nrva + 4:nrva + 4 + ln].decode('utf-16-le').split(chr(92))[-1]
        mods.append((base, size, name))
def where(a):
    for b, s, nm in mods:
        if b <= a < b + s: return '%s+%x' % (nm, a - b)
    return None
mem = []
for t in (5, 9):
    if t not in streams: continue
    _, r = streams[t]
    if t == 5:
        cnt = struct.unpack_from('<I', d, r)[0]
        for i in range(cnt):
            st, ds, dr = struct.unpack_from('<QII', d, r + 4 + i * 16); mem.append((st, ds, dr))
def readmem(a, n):
    for st, ds, dr in mem:
        if st <= a and a + n <= st + ds: return d[dr + (a - st): dr + (a - st) + n]
    return None
_, r = streams[3]; cnt = struct.unpack_from('<I', d, r)[0]
for i in range(cnt):
    o = r + 4 + i * 48
    tid, sc, pc, teb = struct.unpack_from('<IIIQ', d, o)[:4]
    stk_start, stk_size, stk_rva = struct.unpack_from('<QII', d, o + 24)
    ctx_size, ctx_rva = struct.unpack_from('<II', d, o + 40)
    rip = struct.unpack_from('<Q', d, ctx_rva + 0xF8)[0]; rsp = struct.unpack_from('<Q', d, ctx_rva + 0x98)[0]
    rets = []
    stk = d[stk_rva:stk_rva + stk_size]
    for k in range(0, min(len(stk), 0x3000), 8):
        v = struct.unpack_from('<Q', stk, k)[0]; w = where(v)
        if w and not w.startswith('?'): rets.append(w)
        if len(rets) >= 14: break
    print('tid %5d rip %s | %s' % (tid, where(rip) or hex(rip), ' '.join(rets)))
