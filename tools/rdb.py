"""Lab: list and unpack entries of a KTGL .rdb/.rdb.bin pair (Wo Long). Read only. MIT.
py -3.12 -I rdb.py <rdb path> list | dump <outdir> [typehash filter hex] [max]"""
import sys, struct, zlib, os, re, collections
rdb_path = sys.argv[1]; cmd = sys.argv[2]
rdb = open(rdb_path, 'rb').read()
binf = open(rdb_path + '.bin', 'rb')
ents = []
for m in re.finditer(rb'IDRK0000', rdb):
    p = m.start()
    esz, csz, dsz = struct.unpack_from('<QQQ', rdb, p + 8)
    chunk = rdb[p:p + esz]
    s = re.search(rb'([0-9a-f]+)@([0-9a-f]+)\x00', chunk)
    fid, th = struct.unpack_from('<II', rdb, p + 0x24)
    if not s: continue
    ents.append((int(s.group(1), 16), int(s.group(2), 16), fid, th))
def unpack(off, size):
    binf.seek(off); d = binf.read(size)
    if d[:8] != b'IDRK0000': return None
    esz, csz, dsz = struct.unpack_from('<QQQ', d, 8)
    body = d[esz - csz:esz] if esz >= csz else d[-csz:]
    if csz == dsz: return body
    out = bytearray(); i = 0
    # chunks: u16 compressed size, 8 bytes (not decoded), then a zlib stream of that size (raw if it is not zlib)
    while i + 10 <= len(body) and len(out) < dsz:
        n = struct.unpack_from('<H', body, i)[0]; c = body[i + 10:i + 10 + n]
        out += zlib.decompress(c) if c[:1] == b'x' else c
        i += 10 + n
    return bytes(out)
if cmd == 'list':
    c = collections.Counter(e[3] for e in ents)
    print(len(ents), 'entries'); [print('%08x %d' % kv) for kv in c.most_common(30)]
elif cmd == 'dump':
    od = sys.argv[3]; flt = int(sys.argv[4], 16) if len(sys.argv) > 4 else None; mx = int(sys.argv[5]) if len(sys.argv) > 5 else 50
    os.makedirs(od, exist_ok=True); n = 0
    for off, size, fid, th in ents:
        if flt is not None and th != flt: continue
        d = unpack(off, size)
        if not d: continue
        open(os.path.join(od, '%08x_%08x.%s' % (th, fid, d[:4].hex())), 'wb').write(d); n += 1
        if n >= mx: break
    print(n, 'written')
