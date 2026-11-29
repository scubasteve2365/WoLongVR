"""Lab: every G1T texture in ScreenLayout.rdb as a 192 px thumbnail plus an index (name, size, format), to find the
game's menu art. Read only; output under C:\VRLab\scratch. MIT."""
import sys, os, io, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import importlib.util
from PIL import Image
spec = importlib.util.spec_from_file_location('g1t', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'g1t.py')); g1t = importlib.util.module_from_spec(spec); spec.loader.exec_module(g1t)
rdbp = sys.argv[1]; od = sys.argv[2]; os.makedirs(od, exist_ok=True)
sys.argv = ['rdb.py', rdbp, 'none']
spec2 = importlib.util.spec_from_file_location('rdb', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'rdb.py')); rdb = importlib.util.module_from_spec(spec2); spec2.loader.exec_module(rdb)
idx = open(os.path.join(od, 'index.txt'), 'w')
for off, size, fid, th in rdb.ents:
    if th != 0xafbec60c: continue
    d = rdb.unpack(off, size)
    if not d or d[:4] != b'GT1G': continue
    tbl, n = struct.unpack_from('<II', d, 0x0c)
    for i in range(n):
        o = struct.unpack_from('<I', d, tbl + 4 * i)[0] + tbl
        fmt = d[o + 1]; dims = d[o + 2]; w, h = 1 << (dims & 15), 1 << (dims >> 4)
        hs = 8 + (struct.unpack_from('<I', d, o + 8)[0] if struct.unpack_from('<I', d, o + 8)[0] == 0x0c else 0)
        f = g1t.FMT.get(fmt)
        if not f or w < 16 or h < 16: idx.write('%08x %d %dx%d fmt %02x\n' % (fid, i, w, h, fmt)); continue
        four, bpb = f
        sz = w * h * 4 if four == b'RGBA' else max(1, w // 4) * max(1, h // 4) * bpb
        try:
            im = Image.frombytes('RGBA', (w, h), d[o + hs:o + hs + sz]) if four == b'RGBA' else Image.open(io.BytesIO(g1t.dds(w, h, four, d[o + hs:o + hs + sz])))
            im = im.convert('RGBA'); im.thumbnail((192, 192)); im.save(os.path.join(od, '%08x_%d.png' % (fid, i)))
            idx.write('%08x %d %dx%d %s\n' % (fid, i, w, h, four.decode()))
        except Exception as e: idx.write('%08x %d %dx%d fmt %02x fail %s\n' % (fid, i, w, h, fmt, e))
idx.close(); print('done')
