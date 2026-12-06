"""Eject is refused before upload data and during staging; idle eject shuts down."""
import hashlib
import os
import pathlib
import select
import signal
import struct
import subprocess
import tempfile
import time
import mtp_test as m

def wait_for(predicate):
    end = time.monotonic() + 5
    while not predicate():
        assert time.monotonic() < end, "timed out waiting for responder"
        time.sleep(0.01)

with tempfile.TemporaryDirectory() as work:
    root = pathlib.Path(work)
    data = b"some disposable data" * 777
    with subprocess.Popen([m.BIN, str(root)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, bufsize=0,
                          env=dict(os.environ, MTP_MPS=str(m.MPS), ZILLA_USB_TEST_EJECT="1")) as p:
        try:
            def eject(expect):
                p.send_signal(signal.SIGUSR1)
                while True:
                    assert select.select([p.stderr], [], [], 5)[0]
                    line = p.stderr.readline()
                    assert line
                    if line.startswith(b"EJECT: "):
                        assert line.strip() == b"EJECT: " + expect
                        break
            h = m.Host(m.PipePair(p))
            assert h.op(0x1002, (1,))[0] == m.OK
            assert h.op(0x100c, (m.STORAGE, 0xffffffff), data_out=m.object_info("eject.bin", len(data)))[0] == m.OK
            eject(b"busy")
            h.tid += 1
            h.out_transfer(struct.pack("<IHHI", 12, m.CMD, 0x100d, h.tid))
            wait_for(lambda: list(root.glob(".ns2usb-*.part")))
            eject(b"busy")
            assert not (root / "eject.bin").exists()
            h.send_data(0x100d, data, "glued")
            assert struct.unpack_from("<IHHI", h.in_transfer())[2] == m.OK
            assert hashlib.sha256((root / "eject.bin").read_bytes()).digest() == hashlib.sha256(data).digest()
            assert not list(root.glob("*.part"))
            # The next dispatch can race receipt of the preceding reply. Allow
            # that operation to retire fully before simulating a button press.
            time.sleep(.10)
            eject(b"accepted")
            assert p.wait(timeout=5) == 0
            log = p.stderr.read()
            assert b"LEASE: release" in log
            assert b"EJECT: shutdown complete" in log
            assert p.stdout.read() == b""
            assert not m.FAILS, m.FAILS
        finally:
            if p.poll() is None:
                p.kill()
print(f"MTP safe eject ({m.MPS} bytes): reservation and active copy protected, SHA-256 matches, idle shutdown releases SD")
