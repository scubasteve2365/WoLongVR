"""Lab: G1T (KTGL texture container, v0600 as in Wo Long) to PNG via a DDS header. Read only. MIT.
py -3.12 -I g1t.py <file.g1t> <outdir>"""
import sys, struct, os, io
from PIL import Image
FMT = {0x59: (b'DXT1', 8), 0x5a: (b'DXT3', 16), 0x5b: (b'DXT5', 16), 0x5c: (b'ATI1', 8), 0x5d: (b'ATI2', 16), 0x5f: (b'BC7', 16), 0x01: (b'RGBA', 0)}
def dds(w, h, four, data):
    hdr = bytearray(128); hdr[0:4] = b'DDS '
    struct.pack_into('<IIIIIII', hdr, 4, 124, 0x1007 | 0x80000, h, w, len(data), 0, 1)
    struct.pack_into('<II4s', hdr, 76, 32, 4, b'DX10' if four == b'BC7' else four)
    struct.pack_into('<I', hdr, 108, 0x1000)
    if four == b'BC7': hdr += struct.pack('<IIIII', 98, 3, 0, 1, 0)
    return bytes(hdr) + data
def convert(path, od):
    d = open(path, 'rb').read()
    assert d[:4] == b'GT1G', 'not G1T'
    tbl, n = struct.unpack_from('<II', d, 0x0c)
    offs = [struct.unpack_from('<I', d, tbl + 4 * i)[0] + tbl for i in range(n)]
    out = []
    for i, o in enumerate(offs):
        mips = d[o] >> 4; fmt = d[o + 1]; dims = d[o + 2]; w, h = 1 << (dims & 15), 1 << (dims >> 4)
        hs = 8
        if d[o + 7] & 0x10 or struct.unpack_from('<I', d, o + 8)[0] == 0x0c: hs = 8 + struct.unpack_from('<I', d, o + 8)[0]
        f = FMT.get(fmt)
        if not f: out.append('tex %d fmt %02x %dx%d skipped' % (i, fmt, w, h)); continue
        four, bpb = f
        size = w * h * 4 if four == b'RGBA' else max(1, w // 4) * max(1, h // 4) * bpb
        data = d[o + hs:o + hs + size]
        try:
            im = Image.frombytes('RGBA', (w, h), data) if four == b'RGBA' else Image.open(io.BytesIO(dds(w, h, four, data)))
            name = os.path.join(od, '%s_%d.png' % (os.path.basename(path).split('.')[0], i)); im.save(name); out.append('%s %dx%d %s' % (name, w, h, four.decode()))
        except Exception as e: out.append('tex %d fmt %02x %dx%d failed %s' % (i, fmt, w, h, e))
    return out
if __name__ == '__main__':
    os.makedirs(sys.argv[2], exist_ok=True)
    for l in convert(sys.argv[1], sys.argv[2]): print(l)
