#!/usr/bin/env python3
"""tools/xmas_legal.py - Christmas in Johto: verify the three gift movesets against the owner's ROM (read only).
usage: xmas_legal.py SoulSilver.nds [decomp-dir]   (needs ndspy; decomp dir = pspoke/.cache/upstream/pokeheartgold). Prints, per gift, where every move comes from in Gen IV (HGSS)."""
import sys, struct, re, os
import ndspy.rom as R, ndspy.narc
rom = R.NintendoDSRom.fromFile(sys.argv[1])
def narc(n): return ndspy.narc.NARC(rom.getFileByName('a/%d/%d/%d' % (n//100, (n//10)%10, n%10)))
# SoulSilver NARC numbering is 2 lower than the decomp enum past the egg list; find the egg-move list by its marker values.
def find_egg():
    for n in range(200, 260):
        try: x = narc(n)
        except Exception: continue
        f = bytes(x.files[0])
        if len(f) > 1000 and len(f) % 2 == 0:
            v = struct.unpack('<%dH' % (len(f)//2), f)
            if 20133 in v and 20225 in v and 20234 in v: return v
    sys.exit('egg list not found')
egg = find_egg()
pers = narc(2); wot = narc(33)
dec = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'pspoke', '.cache', 'upstream', 'pokeheartgold')
src = os.path.join(dec, 'src', 'item.c')
TM = None
if os.path.exists(src):
    t = open(src).read()
    m = re.search(r'sTMHMMoves\[\]\s*=\s*\{(.*?)\};', t, re.S)
    mv = open(os.path.join(os.path.dirname(src), '..', 'include', 'constants', 'moves.h')).read()
    ids = {a: int(b) for a, b in re.findall(r'#define (MOVE_[A-Z0-9_]+)\s+(\d+)', mv)}
    TM = [ids[x] for x in re.findall(r'MOVE_[A-Z0-9_]+', m.group(1))]
def eggmoves(sp):
    o = egg.index(sp + 20000) + 1; out = []
    while o < len(egg) and egg[o] < 20000: out.append(egg[o]); o += 1
    return out
def learn(sp):
    d = bytes(wot.files[sp]); out = []
    for i in range(0, len(d) - 1, 2):
        x = struct.unpack_from('<H', d, i)[0]
        if x == 0xFFFF: break
        out.append((x >> 9, x & 0x1FF))
    return out
def tm_ok(sp, move):
    if TM is None or move not in TM: return None
    i = TM.index(move); p = bytes(pers.files[sp])
    return bool(p[28 + i // 8] >> (i % 8) & 1)
names = {a: int(b) for a, b in []}
GIFTS = {
  'Delibird': (225, [252, 8, 420, 332], 'Fake Out, Ice Punch, Ice Shard (egg), Aerial Ace (TM)'),
  'Stantler': (234, [224, 216, 89, 389], 'Megahorn (egg), Return, Earthquake, Sucker Punch'),
  'Eevee':    (133, [273, 281, 226, 216], 'Wish, Yawn (egg), Baton Pass (L36), Return (TM)'),
}
ok = True
for n, (sp, moves, label) in GIFTS.items():
    print('==', n, sp, label)
    p = bytes(pers.files[sp])
    print('  abilities', p[22], p[23], 'gender ratio byte', p[16], 'egg groups', p[20], p[21])
    em = eggmoves(sp); lv = dict((m, l) for l, m in learn(sp))
    for m in moves:
        srcs = []
        if m in em: srcs.append('egg move')
        if m in lv: srcs.append('level %d' % lv[m])
        t = tm_ok(sp, m)
        if t: srcs.append('TM/HM')
        print('  move %3d: %s' % (m, ', '.join(srcs) or 'NO KNOWN GEN IV SOURCE (tutor table not read by this tool, use tools/xmas_pkhex)'))
        if not srcs: ok = False
sys.exit(0 if ok else 3)
