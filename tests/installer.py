# SPDX-License-Identifier: MIT
"""The browser installer must send exactly what tools/brains_install.py sends.  installer.py DATA PROGRAM"""
import contextlib, io, os, subprocess, sys, tempfile
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + '/../tools')
import brains_install as B
class Tap(B.Mock):
    log = bytearray()
    def write(s, b): s.log += b; super().write(b)
data, prog = (open(f, 'rb').read() for f in sys.argv[1:3])
with contextlib.redirect_stdout(io.StringIO()): B.install(Tap(), data, prog, 0)
with tempfile.TemporaryDirectory() as d:
    subprocess.check_call(['node', HERE + '/installer.mjs', sys.argv[1], sys.argv[2], d + '/log'])
    assert open(d + '/log', 'rb').read() == bytes(Tap.log), 'the two installers differ'
print('ok   both installers send the same %d bytes' % len(Tap.log))
