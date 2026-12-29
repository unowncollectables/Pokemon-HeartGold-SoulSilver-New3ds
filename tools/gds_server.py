#!/usr/bin/env python3
"""Stand-in Global Terminal server for tools/gds_test.c. Checks every request against the layout of the game's own ARM code
(overlay_39_arm.s) and answers like the community server. Key table read from that assembly when given, so the client's copy is
checked too.   python3 gds_server.py PORT [overlay_39_arm.s]   (serves until killed)"""
import re, socket, struct, sys, time
SIZES = {0x4E20: (0xE0, 0), 0x4E21: (0xC, 0x93C - 4), 0x5208: (0x220, 0), 0x5209: (0xC, 0x2B74 - 4), 0x55F0: (0, 0x4), 0x55F1: (0x24, 0x62C),
         0x59D8: (0x1D4C, 8), 0x59D9: (0x1C, 0x1C20), 0x59DA: (0xC, 0x1D50), 0x59DB: (8, 0)}
src = open(sys.argv[2] if len(sys.argv) > 2 else __file__.rsplit('/', 1)[0] + '/../soulsilver3ds/platform/ss3ds_gds.c').read()
body = src.split('ov39_0222AA7C: ;')[1] if 'ov39_0222AA7C: ;' in src else src.split('kKey[256] = {')[1]
KEY = [int(x, 16) for x in re.findall(r'0x([0-9A-F]{2})\b', body)[:256]]


def crypt(d):
    return bytes([d[0]] + [d[i] ^ KEY[(d[0] + i + len(d)) & 255] for i in range(1, len(d))])


def recvn(c, n):
    b = b''
    while len(b) < n:
        r = c.recv(n - len(b))
        if not r:
            raise EOFError
        b += r
    return b


s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('127.0.0.1', int(sys.argv[1]))); s.listen(8)
while True:
    c, _ = s.accept()
    try:
        size, = struct.unpack('<I', recvn(c, 4))
        d = crypt(recvn(c, size - 4))
        cmd, zero = struct.unpack_from('<HH', d)
        want, extra = SIZES[cmd]
        pid, = struct.unpack_from('<i', d, 4)
        pay = d[0x13C:]
        ok = zero == 0 and size == 0x140 + want and len(pay) == want and pid == 603803353 and not any(d[10:10 + 0x12D])
        print('%04x size %d payload %s ok=%s' % (cmd, size, pay[:16].hex(), ok), flush=True)
        mode = struct.unpack_from('<i', pay, 4)[0] if cmd == 0x4E21 else 0   # the test picks a failure with the value field
        if mode == -101:
            c.close(); continue                                       # hangs up
        if mode == -102:
            c.sendall(struct.pack('<I', 0x7FFFFFFF)); c.close(); continue  # impossible size
        if mode == -103:
            time.sleep(3); c.close(); continue                        # silent
        if mode == -104:
            c.sendall(struct.pack('<I', 100) + b'abc'); c.close(); continue  # cut short
        a = struct.pack('<HH', cmd, 0 if ok else 1) + pay[:64].ljust(extra, b'\x5a')[:extra]
        a = struct.pack('<I', len(a) + 4) + crypt(a)
        for i in range(0, len(a), 1000):                              # in pieces, as TCP may deliver it
            c.sendall(a[i:i + 1000]); time.sleep(0.001)
        c.close()
    except (EOFError, ConnectionError):
        c.close()
