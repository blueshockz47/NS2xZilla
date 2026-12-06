"""Simulate Windows stopping mid-upload without dropping the cable."""
import os,pathlib,subprocess,tempfile,time,struct
import mtp_test as m
with tempfile.TemporaryDirectory() as root:
    with tempfile.TemporaryFile() as logs:
        p = subprocess.Popen([m.BIN,root],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=logs,
            env=dict(os.environ,MTP_MPS=str(m.MPS),LAB_TEST_TIMEOUT_MS="800"))
        try:
            h=m.Host(m.PipePair(p))
            assert h.op(0x1002,(1,))[0] == m.OK
            size=80<<20
            name='cancelled.bin'
            prop=struct.pack('<IHH',0,0xdc07,0xffff)+m.mtp_str(name)
            assert h.op(0x9808,(m.STORAGE,0xffffffff,0x3000,0,size),
                data_out=struct.pack('<I',1)+prop)[0] == m.OK
            h.tid+=1
            h.out_transfer(struct.pack('<IHHI',12,m.CMD,0x100d,h.tid))
            h.out_transfer(struct.pack('<IHHI',size+12,m.DATA,0x100d,h.tid))
            for _ in range(34):
                h.out_transfer(bytes(1<<20))
            timeout = time.monotonic() + 5
            while b'TEST: connection reset' not in os.pread(logs.fileno(),65536,0):
                assert time.monotonic() < timeout, 'USB did not recover after timeout'
                time.sleep(.025)
            assert not list(pathlib.Path(root).iterdir())
            h=m.Host(m.PipePair(p))
            assert h.op(0x1002,(1,))[0] == m.OK
            b=b'Can copy again after cancelling.'
            assert h.op(0x100c,(m.STORAGE,0xffffffff),data_out=m.object_info('retry.bin',len(b)))[0] == m.OK
            assert h.op(0x100d,data_out=b)[0] == m.OK
            assert (pathlib.Path(root)/'retry.bin').read_bytes() == b
        finally:
            p.stdin.close()
            assert p.wait(timeout=10)==0
        out=os.pread(logs.fileno(),65536,0).decode()
        assert os.getenv('LAB_MODE', 'Upload mode: aligned 8 MiB SD writes') in out
        assert 'Upload interrupted; reconnecting USB' in out
        print('PASS: incomplete stage removed, connection reset, new session accepts next file')
