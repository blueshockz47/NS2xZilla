"""A local job excludes USB until it is finished; reopen does not release."""
import os,pathlib,subprocess,tempfile
import mtp_test as m
with tempfile.TemporaryDirectory() as work:
    root=pathlib.Path(work)/"sd"
    root.mkdir()
    lock=pathlib.Path(work)/"local-active"
    lock.touch()
    p=subprocess.Popen([m.BIN,str(root)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                       env=dict(os.environ,MTP_MPS=str(m.MPS),ZILLA_USB_BUSY=str(lock)))
    try:
        h=m.Host(m.PipePair(p))
        assert h.op(0x1001)[0]==m.OK
        assert h.op(0x1002,(1,))[0]==0x2019
        assert h.op(0x1004)[0]==0x2003
        lock.unlink()
        assert h.op(0x1002,(1,))[0]==m.OK
        assert h.op(0x1004)[0]==m.OK
        assert h.op(0x1002,(2,))[0]==m.OK
        assert h.op(0x1003)[0]==m.OK
        data=b"USB only after local I/O"
        assert h.op(0x1002,(3,))[0]==m.OK
        assert h.op(0x100c,(m.STORAGE,0xffffffff),data_out=m.object_info("test.bin",len(data)))[0]==m.OK
        assert h.op(0x100d,data_out=data)[0]==m.OK
        assert (root/"test.bin").read_bytes()==data
    finally:
        p.stdin.close()
        assert p.wait(timeout=10)==0
        lines=[l for l in p.stderr.read().decode().splitlines() if l.startswith('LEASE: ')]
    assert lines==["LEASE: claim","LEASE: release","LEASE: claim","LEASE: release"],lines
print("MTP lease: busy gate, no storage exposure before session, reopen, close, shutdown, staged upload PASS")
