import sys, struct
sys.path.insert(0, '/home/monke/3ds/xmas/tools')
from ss_savecheck import crc16, footers
src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
for base in (0, 0x40000):
    ch = footers(d, base)
    if not ch: continue
    assert d[base + 0x7C] == 1
    d[base + 0x7C] = 0
    for off, cnt, size, cid, crc in ch:
        start = off + 16 - size
        if start <= base + 0x7C < off: struct.pack_into('<H', d, off + 14, crc16(d[start:off]))
open(dst, 'wb').write(d); print('male copy', dst)
