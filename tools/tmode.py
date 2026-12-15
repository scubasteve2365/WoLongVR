"""Dump the CTheaterMode object ([exe+30b4500], 0x108 bytes) as dwords (lab only)."""
import importlib.util, os, sys, struct
sys.argv = ['peek.py', '30b4500', '1', 'hex']
spec = importlib.util.spec_from_file_location('pk', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'peek.py')); pk = importlib.util.module_from_spec(spec)
try: spec.loader.exec_module(pk)
except SystemExit: pass
p = struct.unpack('<Q', pk.read(pk.base + 0x30b4500, 8))[0]
print('%x' % p, ' '.join('%x' % v for v in struct.unpack('<66I', pk.read(p, 0x108))) if p else '')
