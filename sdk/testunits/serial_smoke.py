#!/usr/bin/env python3
"""POSIX integration tests; no physical inverter, no parameter writes."""
import errno
import os
import pathlib
import pty
import select
import subprocess
import sys
import tempfile
import time

build = pathlib.Path(sys.argv[1]).resolve()
env = os.environ.copy()
for key in ('DYLD_LIBRARY_PATH', 'LD_LIBRARY_PATH'):
    env[key] = str(build)
env['DYLD_FALLBACK_LIBRARY_PATH'] = str(build)
expected = bytes.fromhex('7e ff 03 40 41 00 00 00 00 80 00 06 d7 c0 7e')

with tempfile.TemporaryDirectory() as work:
    root = pathlib.Path(work)
    master, slave = pty.openpty()
    port = root / ('serial-' + 'x' * 130)
    port.symlink_to(os.ttyname(slave))
    ini = root / 'long-configuration-file-name.ini'

    def config(device, baud=1200):
        ini.write_text(f'[DriverModules]\nDriver0=yasdi_drv_serial\n'
                       f'[COM1]\nDevice={device}\nMedia=RS232\n'
                       f'Baudrate={baud}\nProtocol=SMANet\nTraceBytes=1\n'
                       '[Misc]\nDebugOutput=stderr\n')

    def run(data=b''):
        return subprocess.run([str(build / 'yasdishell'), str(ini)],
                              cwd=work, env=env, input=data,
                              capture_output=True, timeout=10)

    try:
        config(port)
        with tempfile.TemporaryFile() as logs:
            proc = subprocess.Popen([str(build / 'yasdishell'), str(ini)],
                                    cwd=work, env=env, stdin=subprocess.PIPE,
                                    stdout=logs, stderr=logs)
            try:
                proc.stdin.write(b'b\n1\n')
                proc.stdin.flush()
                received = b''
                deadline = time.monotonic() + 5
                while len(received) < len(expected) and time.monotonic() < deadline:
                    if proc.poll() is not None:
                        break
                    if select.select([master], [], [], 0.1)[0]:
                        received += os.read(master, 4096)
                # Inject harmless bytes that are not a protocol frame.
                # Verify that the receive path sees them before parsing.
                os.write(master, b'\x11\x22\x33')
                # Wait for the polling receive task without moving the shared
                # log file offset while the child is still writing.
                deadline = time.monotonic() + 3
                while time.monotonic() < deadline and proc.poll() is None:
                    if b' RX ' in os.pread(logs.fileno(), 1024 * 1024, 0):
                        break
                    time.sleep(0.02)
                if proc.poll() is None:
                    proc.stdin.write(b'z\nq\n')
                    proc.stdin.flush()
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    logs.seek(0)
                    print(logs.read().decode(errors='replace'), file=sys.stderr)
                    raise
                logs.seek(0)
                output = logs.read().decode(errors='replace')
                assert proc.returncode == 0, output
                assert ' TX ' in output, output
                rx = bytes.fromhex(' '.join(line.split('bytes: ', 1)[1]
                    for line in output.splitlines() if ' RX ' in line and 'bytes: ' in line))
                assert rx == b'\x11\x22\x33', output
                assert received.startswith(expected), received.hex()
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
                proc.stdin.close()
        print('PASS: long paths, PTY discovery, exact SMANet frame, raw RX/TX trace, clean exit')
        result = run()
        assert result.returncode == 0, result.stderr
        print('PASS: EOF exits shell')
        # The synchronous search must return to the shell after its six
        # attempts even without a responder; the async API can repeat.
        with ini.open('a') as f:
            f.write('[Master]\nDetectionTimeout=1\n')
        result = subprocess.run([str(build / 'yasdishell'), str(ini)],
                                cwd=work, env=env, input=b'e\n1\nq\n',
                                capture_output=True, timeout=20)
        assert result.returncode == 0, result.stderr
        assert b'not all devices were found' in result.stdout, result.stdout
        print('PASS: synchronous discovery returns on timeout')
        config(root / 'missing')
        result = run()
        assert result.returncode == 1 and f'errno={errno.ENOENT}'.encode() in result.stderr, result.stderr
        print('PASS: missing port reports errno and exits nonzero')
        regular = root / 'regular-file'
        regular.touch()
        config(regular)
        result = run()
        assert result.returncode == 1 and b'tcgetattr failed' in result.stderr, result.stderr
        print('PASS: non-tty rejected')
        config(port, 12345)
        result = run()
        assert result.returncode == 1 and b'unsupported baud rate' in result.stderr, result.stderr
        print('PASS: unsupported baud rejected')
        ini.write_text('[Misc]\nDebugOutput=\n')
        result = run()
        assert result.returncode == 1, result.stderr
        print('PASS: empty configuration value and no drivers')
    finally:
        os.close(master)
        os.close(slave)
