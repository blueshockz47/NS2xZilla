"""8 GiB synthetic MTP test; requires 8 GiB of temporary storage."""
import os,struct,subprocess,tempfile,pathlib
import mtp_test as m
size=8<<30
chunk = b'\x19' + bytes((1<<20)-2) + b'\x82'
def prop(code,dtype,v):
    return struct.pack('<IHH',0,code,dtype)+v
def info(h,name,amt,data):
    return h.op(0x9808,(m.STORAGE,0xffffffff,0x3000,amt>>32,amt&0xffffffff),
                data_out=struct.pack('<I',len(data)+1)+prop(0xdc07,0xffff,m.mtp_str(name))+b''.join(data))[0]
def send(h, length, chunks):
    h.tid+=1
    h.out_transfer(struct.pack('<IHHI',12,m.CMD,0x100d,h.tid))
    h.out_transfer(struct.pack('<IHHI',length,m.DATA,0x100d,h.tid))
    for c in chunks: h.out_transfer(c)
    if length in (11,0xffffffff) and not chunks:
        raise AssertionError('test requires payload')
    if length in (11,0xffffffff) and len(chunks[-1]) % m.MPS == 0:
        h.out_transfer(b'')
    return struct.unpack('<IHHI',h.in_transfer())[2]
with tempfile.TemporaryDirectory(dir=os.getcwd()) as root:
    p=subprocess.Popen([m.BIN,root],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,env=dict(os.environ,MTP_MPS=str(m.MPS)))
    try:
        h=m.Host(m.PipePair(p))
        assert h.op(0x1002,(1,))[0]==m.OK
        assert info(h,'wrong.bin',size,[prop(0xdc04,8,struct.pack('<Q',size+1))])==0xA803
        assert info(h,'..',size,[])==0xA803
        assert info(h,'short.bin',size,[])==m.OK
        assert send(h,11,[b'x'*17])==0x2007
        assert not list(pathlib.Path(root).iterdir())
        assert info(h,'large.bin',size,[])==m.OK
        assert send(h,11,[chunk]*(size//len(chunk)))==m.OK
        f=pathlib.Path(root)/'large.bin'
        assert f.stat().st_size==size
        with f.open('rb') as fd:
            for off in [0,(1<<32)-(1<<20),1<<32,size-(1<<20)]:
                fd.seek(off); assert fd.read(len(chunk))==chunk
        assert info(h,'large.bin',size,[])==0x200f
        assert list(pathlib.Path(root).iterdir())==[f]
        print('PASS: exact 8 GiB upload, wrapped header, inconsistent metadata, path rejection, short upload cleanup and no overwrite.')
    finally:
        p.stdin.close(); p.wait(timeout=5)
        print(p.stderr.read().decode()[-650:])
