"""Install a Brains program record and flash-data record through Behringer's own USB update mode.
Sequence and 32-byte block size follow rj1804/brainsoup. Never touches the bootloader.
  brains_install.py QSPI.bin PROGRAM.bin           rehearse on a simulated module
  brains_install.py QSPI.bin PROGRAM.bin --write   erase and write the real module"""
import sys, os, time, glob, select, termios, functools, operator
ACK = 0x79; BLOCK = 32
xor = lambda b: functools.reduce(operator.xor, b, 0)

class Port:
    def __init__(s, path):
        s.fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        import fcntl; fcntl.ioctl(s.fd, termios.TIOCEXCL)
        a = termios.tcgetattr(s.fd); a[0] = a[1] = a[3] = 0
        a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL; a[4] = a[5] = termios.B115200
        termios.tcsetattr(s.fd, termios.TCSANOW, a); termios.tcflush(s.fd, termios.TCIOFLUSH)
    def write(s, b):
        while b:
            select.select([], [s.fd], [], 2); b = b[os.write(s.fd, b):]
    def read(s, n, t):
        out = b''; end = time.time() + t
        while len(out) < n and time.time() < end:
            if select.select([s.fd], [], [], max(0, end - time.time()))[0]:
                try: out += os.read(s.fd, n - len(out))
                except BlockingIOError: pass
        return out

class Mock:
    """Checks framing, checksums, order and addresses; keeps what was written."""
    def __init__(s): s.mem = {}; s.state = 'cmd'; s.out = b''; s.erased = False; s.buf = b''; s.went = False
    def read(s, n, t): r, s.out = s.out[:n], s.out[n:]; return r
    def write(s, b):
        A = bytes([ACK])
        if s.state == 'cmd':
            if b == b'\xaa\x55': s.out += A + b'\x0eBE_P0E6H_BOOT8' + A
            elif b == b'\x7f': s.out += A
            elif b == b'\x02\xfd': s.out += b'\x79\x01\x04\x21\x79'
            elif b == b'\x44\xbb': s.out += A; s.state = 'erase'
            elif b == b'\x31\xce': assert s.erased; s.out += A; s.state = 'addr'
            elif b == b'\x21\xde': s.out += A; s.went = True
            else: raise AssertionError(b)
        elif s.state == 'erase': assert b == b'\xff\xff\x00'; s.erased = True; s.out += A; s.state = 'cmd'
        elif s.state == 'addr': assert xor(b) == 0 and len(b) == 5; s.a = int.from_bytes(b[:4], 'big'); s.out += A; s.state = 'data'
        elif s.state == 'data':
            assert xor(b) == 0 and len(b) == b[0] + 3; s.mem[s.a] = b[1:-1]; s.out += A; s.state = 'cmd'

def step(p, data, expect, what, t=5):
    p.write(bytes(data)); r = p.read(len(expect), t)
    if r != bytes(expect): raise SystemExit(f'STOPPED at {what}: expected {bytes(expect).hex()}, got {r.hex() or "nothing"}')

def install(p, qspi, prog, settle):
    step(p, [0xAA, 0x55], b'\x79\x0eBE_P0E6H_BOOT8\x79', 'identify')
    step(p, [0x7F], [ACK], 'sync')
    step(p, [0x02, 0xFD], [0x79, 1, 4, 0x21, 0x79], 'chip id')
    print('module identified; erasing', flush=True)
    step(p, [0x44, 0xBB], [ACK], 'erase command')
    t = time.time(); step(p, [0xFF, 0xFF, 0], [ACK], 'erase', 40)
    print(f'erase acknowledged after {time.time()-t:.1f} s; settling {settle} s', flush=True); time.sleep(settle)
    total = len(qspi) + len(prog); done = 0; last = -1
    for name, base, img in (('flash data', 0x90040000, qspi), ('program', 0x24000000, prog)):
        for o in range(0, len(img), BLOCK):
            c = img[o:o + BLOCK]; a = (base + o).to_bytes(4, 'big'); d = bytes([len(c) - 1]) + c
            w = f'{name} at {base+o:08x}'
            step(p, [0x31, 0xCE], [ACK], w + ' (command)')
            step(p, a + bytes([xor(a)]), [ACK], w + ' (address)')
            step(p, d + bytes([xor(d)]), [ACK], w + ' (data)', 15)
            done += len(c)
            if done * 10 // total != last: last = done * 10 // total; print(f'{last*10}% ({name})', flush=True)
    p.write(b'\x21\xde')
    try: r = p.read(1, 3).hex() or 'none'
    except OSError: r = 'module already restarted'       # it may leave USB before its answer is read; all data was acknowledged
    print('start command sent, reply:', r, flush=True)

if __name__ == '__main__':
    qspi, prog = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
    assert len(qspi) <= 0x1C0000 and len(prog) == 0x40040
    if '--write' in sys.argv:
        named = [a for a in sys.argv[3:] if a.startswith('/dev/')]
        ports = named or glob.glob('/dev/cu.usbmodem2003645*')
        if len(ports) != 1: sys.exit('Module not found. Is it in update mode? If it is, add its port: --write /dev/cu.usbmodem...')
        install(Port(ports[0]), qspi, prog, 60)
    else:
        m = Mock(); install(m, qspi, prog, 0)
        join = lambda b, n: b''.join(m.mem[a] for a in sorted(m.mem) if b <= a < b + n)
        assert join(0x90040000, len(qspi)) == qspi and join(0x24000000, len(prog)) == prog and m.went
        print('REHEARSAL OK: every byte arrived in the right place')
