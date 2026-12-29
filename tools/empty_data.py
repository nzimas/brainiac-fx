"""An empty data record for firmware that has no data: the updater wants one, and this size is proven.
  empty_data.py DATA.bin"""
import os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from brains_codec import encode, decode
SIZE = 932632
raw = b'BRAINIAC FX: no data'.ljust(SIZE, b'\0')
out = encode(raw)
assert decode(out) == raw and len(out) == SIZE
open(sys.argv[1], 'wb').write(out)
