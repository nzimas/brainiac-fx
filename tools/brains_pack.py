"""Turn a RAM image linked at 0x24000000 into the program record Behringer's updater takes.
  brains_pack.py app.bin PROGRAM.bin"""
import os, struct, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from brains_codec import encode, decode

def pack(image):
    assert len(image) <= 0x40000 - 32, 'image too large'
    sp, reset = struct.unpack_from('<2I', image)
    assert 0x24000000 < sp <= 0x24080000 and reset & 1 and 0x24000000 <= reset < 0x24000000 + len(image), 'bad vectors'
    size = max((len(image) + 16 + 7) & ~7, 0x12000)      # the bootloader wants more than 64 KiB
    body = image + bytes(0x40000 - 16 - len(image))       # zeros after the image: the sum is the same either way
    record = struct.pack('<4I', size, sum(image) & 0xffffffff, 0xefacefac, 0) + body
    out = encode(record) + bytes(64)
    assert decode(out[:0x40000]) == record and len(out) == 0x40040
    return out

if __name__ == '__main__':
    out = pack(open(sys.argv[1], 'rb').read())
    open(sys.argv[2], 'wb').write(out)
    print('packed', len(out), 'bytes; header', struct.unpack_from('<4I', decode(out[:16])))
