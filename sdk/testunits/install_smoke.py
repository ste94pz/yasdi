#!/usr/bin/env python3
"""Check a staged POSIX install without a library-search override."""
import os
import pathlib
import pty
import subprocess
import sys
import tempfile

prefix = pathlib.Path(sys.argv[1]).resolve()
env = os.environ.copy()
for key in ('LD_LIBRARY_PATH', 'DYLD_LIBRARY_PATH', 'DYLD_FALLBACK_LIBRARY_PATH'):
    env.pop(key, None)
master, slave = pty.openpty()
try:
    with tempfile.TemporaryDirectory() as work:
        ini = pathlib.Path(work) / 'yasdi.ini'
        ini.write_text(f'[DriverModules]\nDriver0=yasdi_drv_serial\n'
                       f'[COM1]\nDevice={os.ttyname(slave)}\nMedia=RS232\n'
                       'Baudrate=1200\nProtocol=SMANet\n')
        result = subprocess.run([str(prefix / 'bin/yasdishell'), str(ini)],
                                cwd=work, env=env, input='q\n', text=True,
                                capture_output=True, timeout=10)
        assert result.returncode == 0, (result.stdout, result.stderr)
        assert 'success' in result.stdout, result.stdout
        print('PASS: installed executable and serial module load without overrides')
finally:
    os.close(master)
    os.close(slave)
