"""Behringer update-file encoding: SPECK64/128 in CBC mode.
Parameters as published for the Behringer Victor by authornull/metamorph-romulus (MIT)."""
import struct
KEY = b'-MakeLoveNotWar-'
IV = bytes([0x44, 0x33, 0x22, 0x11, 0x88, 0x77, 0x66, 0x55])
M = 0xffffffff
rol = lambda v, n: ((v << n) | (v >> (32 - n))) & M
ror = lambda v, n: ((v >> n) | (v << (32 - n))) & M

def _keys():
    w = list(struct.unpack('<4I', KEY)); ks = []
    for i in range(27):
        ks.append(w[0]); j = 1 + i % 3
        w[j] = ((ror(w[j], 8) + w[0]) & M) ^ i
        w[0] = rol(w[0], 3) ^ w[j]
    return ks
KS = _keys()

def decode(data):
    out = bytearray(); p0, p1 = struct.unpack('<2I', IV)
    for c0, c1 in struct.iter_unpack('<2I', data):
        y, x = c0, c1
        for k in reversed(KS):
            y = ror(y ^ x, 3); x = rol(((x ^ k) - y) & M, 8)
        out += struct.pack('<2I', y ^ p0, x ^ p1); p0, p1 = c0, c1
    return bytes(out)

def encode(data):
    out = bytearray(); p0, p1 = struct.unpack('<2I', IV)
    for y, x in struct.iter_unpack('<2I', data):
        y ^= p0; x ^= p1
        for k in KS:
            x = ((ror(x, 8) + y) & M) ^ k; y = rol(y, 3) ^ x
        out += struct.pack('<2I', y, x); p0, p1 = y, x
    return bytes(out)
