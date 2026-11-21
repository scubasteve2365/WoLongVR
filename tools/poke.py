"""Write to WoLong.exe memory from outside (lab only, MIT). py -3.12 poke.py <chain> <i32> [i32...]
chain: app|ren|dev|exe plus hex offset, e.g. dev+27f0"""
import importlib.util,sys,struct,ctypes,subprocess,os
args=sys.argv[1:]
sys.argv=['peek.py','413a280','1','hex']
spec=importlib.util.spec_from_file_location('pk',os.path.join(os.path.dirname(os.path.abspath(__file__)),'peek.py'));pk=importlib.util.module_from_spec(spec)
try: spec.loader.exec_module(pk)
except SystemExit: pass
q=lambda a: struct.unpack('<Q',pk.read(a,8))[0]
app=q(pk.base+0x413a280); eng=q(app+0x10); ren=q(eng+0xe0); dev=q(ren+0x18)
bases={'app':app,'ren':ren,'dev':dev,'exe':pk.base}
b,o=args[0].split('+'); addr=bases[b]+int(o,16)
vals=[int(v) for v in args[1:]]
k=ctypes.windll.kernel32
pid=int(subprocess.run(['tasklist','/fi','imagename eq WoLong.exe','/fo','csv','/nh'],capture_output=True,text=True).stdout.split(',')[1].strip('"'))
h=k.OpenProcess(0x0438,False,pid)
print('before',struct.unpack('<%di'%len(vals),pk.read(addr,4*len(vals))))
n=ctypes.c_size_t(); buf=struct.pack('<%di'%len(vals),*vals)
print('write',k.WriteProcessMemory(h,ctypes.c_void_p(addr),buf,len(buf),ctypes.byref(n)))
