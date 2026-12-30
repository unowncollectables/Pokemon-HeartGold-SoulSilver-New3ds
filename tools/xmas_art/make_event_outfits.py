#!/usr/bin/env python3
"""Outfits for the seasonal events after Christmas, put together from finished parts. Needs no ROM.

Clothes, hair, crown, ribbon and bike: "Trainer battlers - Character Customization Resources (Gen 4)" by Poltergeist (Coffee Cup),
https://eeveeexpo.com/resources/317/ ("You can freely edit, use and share the files"; credit appreciated). The pack is not in git; unpack it first.
Drawn here: Cupid's wings, halo and heart. Poses, pigtails, fishing rod and the 15-colour palette come from make_outfits.py.

usage:  make_event_outfits.py <"pokemon png" folder> <event> <out.h> [<sheet.png>]

A new event is a new entry in EVENTS: three outfits, each a list of (folder, file) per trainer, drawn in that order; hats go last. Parts the pack
also has for other holidays: devil horns, cat ears, bonnet, straw hat, feather hat, fedora, flowers, capes, school and beach clothes.
Every frame is complete, so no stock pixel of the game shows through.
"""
import functools, os, subprocess, sys
from PIL import Image
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_outfits as mo
rgb, cell, L = mo.rgb, mo.cell, mo.L

BOY = 'boy 1 black'; GIRL = 'girl 2|2 br'
def suit(top, bottom, hat=None, hair=None): return dict(top=top, bottom=bottom, hat=hat, hair=hair)
EVENTS = {
 'val': dict(tab='kXoTabVal', out=[
   ('sweet', dict(arm=('a84878', 'f088b0'), tie='f8f8f8', ethan=suit('formal pink', 'formal bottoms m pink', 'flower red'), lyra=suit('formal pink', 'ribbon skirt pink', 'ribbon'))),
   ('royal', dict(arm=('8c1428', 'cc2430'), tie='f8d048', ethan=suit('lord suit top red', 'lord suit pants', 'crown gold'), lyra=suit('lord suit top red', 'long skirt pink', 'crown gold'))),
   ('cupid', dict(arm=('b8b8d0', 'f8f8f8'), wings=1, ethan=suit('t-shirt white', 'shorts white'), lyra=suit('t-shirt white', 'ribbon skirt pink'))) ]),
 # ideas, NOT in the game: every part is ready in the pack, so an event only needs its table entry (docs/EVENTS.md)
 'halloween': dict(tab='kXoTabHalloween', out=[
   ('devil', dict(arm=('8c1428', 'cc2430'), tie='d83038', ethan=suit('trenchcoat red', 'pants and boots black', 'devil'), lyra=suit('classy top f black', 'ribbon skirt red', 'devil'))),
   ('cat', dict(arm=('282830', '505060'), tie='986090', ethan=suit('hoodie black', 'jeans black', 'cat'), lyra=suit('school top f dark', 'long skirt  black', 'cat'))),
   ('vampire', dict(arm=('503060', '805090'), tie='805090', ethan=suit('lord suit top purple', 'lord suit pants'), lyra=suit('lord suit top purple', 'long skirt purple'))) ]),
 'easter': dict(tab='kXoTabEaster', out=[
   ('bonnet', dict(arm=('3060a0', '78a8e8'), tie='f8f8f8', ethan=suit('v-neck yellow', 'jeans light blue', 'straw hat'), lyra=suit('collared shirt light blue', 'ribbon skirt blue', 'bonnet'))),
   ('garden', dict(arm=('186030', '58a868'), tie='f8d048', ethan=suit('t-shirt green', 'shorts white', 'sun hat'), lyra=suit('collared shirt white', 'ribbon skirt green', 'straw hat'))),
   ('flower', dict(arm=('a07818', 'f8d048'), tie='5078d0', ethan=suit('collared shirt white', 'formal bottoms m blue', 'flower blue'), lyra=suit('v-neck yellow', 'ribbon skirt green', 'flower blue'))) ]),
}
INK = dict(K='000000', W='f8f8f8', w='b8b8d0', Y='f8d048', y='b88020', r='e04878', p='f088b0')
WING_FRONT = """
.KK..................KK.
KWWK................KWWK
KWWWK..............KWWWK
KWwWWK............KWWwWK
.KWWWWK..........KWWWWK.
.KwWwWK..........KWwWwK.
..KKwWK..........KWwKK..
....KK............KK....
"""
WING_SIDE = """
.................KKK....
...............KKWWWK...
..............KWWWWwK...
..............KWWwWWK...
..............KWWWwK....
..............KwWwK.....
...............KKK......
"""
WING_BACK = """
.KKK................KKK.
KWWWKK............KKWWWK
KWwWWWK..........KWWWwWK
KWWwWWWKK......KKWWWwWWK
.KWWwWWWWK....KWWWWwWWK.
.KKWWWwWWWK..KWWWwWWWKK.
...KKwwWwwK..KwwWwwKK...
.....KKKKK....KKKKK.....
"""
HALO = """
........KKKKKKK.........
.......KYYYYYYYK........
......KYyKKKKKyYK.......
.......KYYYYYYYK........
........KKKKKKK.........
"""
HEART = """
..............r.r.......
..............rrr.......
...............r........
"""
def art(o, txt, dx, dy, flip=False, under=False, pal=INK):
    t = Image.new('RGBA', (32, 32))
    for i, row in enumerate(txt.strip('\n').split('\n')):
        for j, ch in enumerate(row):
            x = (31 - (j + 4) if flip else j + 4) + dx; y = i + dy
            if ch != '.' and 0 <= x < 32 and 0 <= y < 32: t.putpixel((x, y), rgb(pal[ch]))
    if under: t.alpha_composite(o); return t
    o.alpha_composite(t); return o
CUR = {}
@functools.lru_cache(None)
def frame(who, fit, st, cx, cy):
    f = CUR[fit]; s = f[who]; g = lambda c, n: cell(L(st, c, n), cx, cy)
    # how far the head is from its place in the first walking frame: the drawn parts follow it
    ref = cell(L('walk', 'hats', 'beanie black'), 0, cy).getbbox(); b = g('hats', 'beanie black').getbbox()
    dx = (b[0] - ref[0]) if cy != 2 else b[2] - ref[2]; dy = b[3] - ref[3]
    o = g('bases mf', ('m' if who == 'ethan' else 'f') + ' base pale')
    for c, n in (('bottoms', s['bottom']), ('tops', s['top'])): o.alpha_composite(g(c, n))
    if f.get('wings'):
        if cy == 0: o = art(o, HEART, dx - 4, 22 + dy)
        o = art(o, (WING_FRONT, WING_SIDE, WING_SIDE, WING_BACK)[cy], dx, (16, 18, 18, 18)[cy] + dy, flip=cy == 2, under=cy == 0)
    o.alpha_composite(g('hair', s['hair'] or (BOY if who == 'ethan' else GIRL)))
    if who == 'lyra' and not f.get('wings'):  # her pigtails, as in make_outfits.py (they would hide the wings)
        H = dict(K='000000', h='8b5838', d='503038', r=f['tie'])
        if cy in (0, 3):
            t = ".KK.....\nKhhK....\nKhhhKr..\n.KdhhK..\n..KddK..\n...KK..."
            o = art(o, t, 0, 16 if cy == 0 else 17, pal=H)
            o = art(o, '\n'.join(('.' * 15 + r[::-1].rjust(8, '.'))[:24] for r in t.split('\n')), 0, 16 if cy == 0 else 17, pal=H)
        else: o = art(o, ".................KK.....\n...............rKhhK....\n...............KhhhK....\n...............KdhK.....\n................KK......", 0, 17, flip=cy == 2, pal=H)
    if s['hat']: o.alpha_composite(g('hats', s['hat']))
    if f.get('wings'): o = art(o, HALO, dx, 1 + dy, flip=cy == 2)
    return o

def main():
    ev, out = sys.argv[2], sys.argv[3]; E = EVENTS[ev]; rows = []; tab = []
    mo.frame = frame
    with open(out, 'w') as h:
        h.write('/* generated by tools/xmas_art/make_event_outfits.py from the free Gen 4 character pack by Poltergeist (Coffee Cup), with our own extras.\n   Include after ss3ds_xmas_outfits.h (same layout). Do not edit by hand. */\n#pragma once\n')
        for o, (fit, f) in enumerate(E['out'], 1):
            CUR[fit] = f; mo.COAT[fit] = dict(A=f['arm'][0], B=f['arm'][1])
            for w, who in enumerate(('ethan', 'lyra')):
                for st, *mid, n in mo.STATES:
                    pal, px, cols = mo.index([mo.plug(mo.build(who, fit, st, k), 'b8b8d0' if f.get('wings') else '503038' if who == 'lyra' else '3b3b48') for k in range(1, n + 1)]); nm = '%s_%s_%s' % (fit, who, st)
                    h.write('static const uint16_t kXoPal_%s[16] = { %s };\n' % (nm, ', '.join('0x%04X' % p for p in pal)))
                    h.write('static const uint8_t kXoPix_%s[] = {\n' % nm)
                    for fr in px:
                        runs = []; i = 0
                        while i < 1024:
                            j = i
                            while j < 1024 and fr[j] == fr[i] and j - i < 255: j += 1
                            runs += [j - i, fr[i]]; i = j
                        h.write(' %s,\n' % ', '.join(map(str, runs)))
                    h.write('};\n'); tab.append((o, mid[w], nm, n)); rows.append((px, cols))
        h.write('static const XoEntry %s[] = {\n' % E['tab'])
        for t in tab: h.write('  { %d, %d, kXoPal_%s, kXoPix_%s, %d },\n' % (t[0], t[1], t[2], t[2], t[3]))
        h.write('};\n')
    print('wrote', out, os.path.getsize(out), 'bytes')
    if len(sys.argv) > 4:
        im = Image.new('RGB', (33 * 32, 33 * len(rows)), (116, 196, 160))
        for y, (px, cols) in enumerate(rows):
            for x, fr in enumerate(px):
                for k, v in enumerate(fr):
                    if v: im.putpixel((x * 33 + k % 32, y * 33 + k // 32), cols[v - 1])
        im.resize((im.width * 2, im.height * 2), 0).save(sys.argv[4])
    sys.exit(subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'xmas_outfit_check.py'), out]).returncode)

if __name__ == '__main__': main()
