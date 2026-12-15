#!/usr/bin/env python3
"""Exercise unplug/replug using only local pseudo-terminals, no inverter."""
import os
import pathlib
import pty
import subprocess
import sys
import tempfile
import time

build = pathlib.Path(sys.argv[1]).resolve()
env = os.environ.copy()
for key in ('LD_LIBRARY_PATH', 'DYLD_LIBRARY_PATH', 'DYLD_FALLBACK_LIBRARY_PATH'):
    env[key] = str(build)

with tempfile.TemporaryDirectory() as work, tempfile.TemporaryFile() as logs:
    root = pathlib.Path(work)
    port = root / 'serial'
    ini = root / 'yasdi.ini'
    first_master, first_slave = pty.openpty()
    second_master, second_slave = pty.openpty()
    descriptors = {first_master, first_slave, second_master, second_slave}
    port.symlink_to(os.ttyname(first_slave))
    ini.write_text(f'[DriverModules]\nDriver0=yasdi_drv_serial\n'
                   f'[COM1]\nDevice={port}\nMedia=RS232\nBaudrate=1200\n'
                   'Protocol=SMANet\nTraceBytes=1\n[Misc]\nDebugOutput=stderr\n')
    proc = subprocess.Popen([str(build / 'yasdishell'), str(ini)],
                            stdin=subprocess.PIPE, stdout=logs, stderr=logs,
                            cwd=work, env=env)

    def output():
        return os.pread(logs.fileno(), 1024 * 1024, 0)

    def wait_for(fragment, timeout=6):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline and proc.poll() is None:
            if fragment in output():
                return
            time.sleep(0.03)
        raise AssertionError(output().decode(errors='replace'))

    def close(fd):
        os.close(fd)
        descriptors.remove(fd)

    try:
        wait_for(b'Command (')
        os.write(first_master, b'\x11\x22\x33')
        wait_for(b'11 22 33')
        port.unlink()
        close(first_slave)
        close(first_master)
        # Leave the port unavailable long enough for at least one retry.
        time.sleep(2.2)
        assert proc.poll() is None
        port.symlink_to(os.ttyname(second_slave))
        # Wait until the reopened tty has been configured, then send bytes.
        deadline = time.monotonic() + 6
        while output().count(b'opened at') < 2 and time.monotonic() < deadline:
            assert proc.poll() is None
            time.sleep(0.03)
        assert output().count(b'opened at') >= 2, output()
        os.write(second_master, b'\x44\x55\x66')
        wait_for(b'44 55 66')
        proc.stdin.write(b'q\n')
        proc.stdin.flush()
        assert proc.wait(timeout=10) == 0, output()
        assert b' TX ' not in output(), output()
        print('PASS: reconnect after a missing port, receive on replacement, no replay')
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        proc.stdin.close()
        for fd in descriptors:
            os.close(fd)
