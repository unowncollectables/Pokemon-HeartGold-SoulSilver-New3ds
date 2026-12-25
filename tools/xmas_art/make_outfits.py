#!/usr/bin/env python3
"""Christmas outfits for the player avatar, drawn by this script (original pixels).

The stock avatar frames are read from the ROM's mmodel NARC on the PC ONLY AS A TEMPLATE (silhouette, head line, feet line, step motion). They are
never written out. The header this script writes holds, per frame, a full 16-colour palette per outfit and only the runs we drew; where a stock pixel
stays (face, hands, hair fringe, black outline) the run says KEEP, so no stock art is in git.

usage:  make_outfits.py <decomp-dir> <out.h> [<preview-dir>]
        (<decomp-dir> must hold files/data/mmodel/mmodel/mmodel_<id>.NSBTX, extracted from your own ROM)
"""
import struct, sys, os

KEEP = 16

def load(D, mid):
    d = open(os.path.join(D, 'files/data/mmodel/mmodel/mmodel_%08d.NSBTX' % mid), 'rb').read()
    i = d.find(b'TEX0'); t = d[i:]
    texoff = struct.unpack_from('<H', t, 0x0E)[0]; tdo = struct.unpack_from('<I', t, 0x14)[0]
    palinfo = struct.unpack_from('<H', t, 0x34)[0]; pdo = struct.unpack_from('<I', t, 0x38)[0]
    def dic(off):
        n = t[off + 1]; p = off + 4 + 8 + 4 * n
        dsz, _ = struct.unpack_from('<HH', t, p); p += 4
        e = [t[p + k * dsz:p + (k + 1) * dsz] for k in range(n)]; p += n * dsz
        return [(t[p + k * 16:p + k * 16 + 16].split(b'\0')[0].decode(), e[k]) for k in range(n)]
    pal = dic(palinfo)[0][1]; po = struct.unpack_from('<H', pal, 0)[0] * 8
    cols = [struct.unpack_from('<H', t, pdo + po + 2 * k)[0] for k in range(16)]
    fr = {}
    for nm, e in dic(texoff):
        o = struct.unpack_from('<H', e, 0)[0] * 8
        px = t[tdo + o:tdo + o + 512]
        fr[int(nm.split('.')[-1])] = [[(px[y * 16 + x // 2] >> ((x & 1) * 4)) & 15 for x in range(32)] for y in range(32)]
    return cols, fr

def rgb(c): return ((c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31)
def c555(r, g, b): return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)

# ---- per avatar: which stock palette slots mean what, and the outfit palette -------------------------------------------------------------
# Slots that stay as the stock (outline, skin, eyes, hair fringe) keep their index, so KEEP pixels still read right from the new palette.
AV = {
  'ethan': dict(mid=69, skin={8, 11}, line={3}, hair={6, 1}, hat={5, 2, 4}, keepslots={0, 1, 3, 6, 7, 8, 11}, line_slot=3, keephair=set()),
  'lyra':  dict(mid=70, skin={11, 12}, line={5, 15}, hair={10, 8}, hat={1, 3, 4, 6, 9, 2, 7}, keepslots={0, 5, 8, 10, 11, 12, 15}, line_slot=5, keephair={10, 8}),
}
# the colours we draw with (RGB). Santa suit: red coat, cream fur, dark belt, gold buckle, dark boots
SANTA = dict(red_hi=(232, 64, 56), red=(196, 36, 44), red_lo=(140, 24, 40), cream=(250, 244, 226), cream_lo=(214, 204, 190),
             belt=(52, 36, 40), gold=(252, 204, 60), boot=(54, 34, 34), boot_hi=(96, 64, 56))
OUT = {'santa': SANTA}

def build_palette(av, stock_cols, oc):
    """16 slots: kept slots stay as stock, the others are given to the outfit colours."""
    pal = [None] * 16
    for k in av['keepslots']: pal[k] = stock_cols[k]
    free = [k for k in range(16) if pal[k] is None]
    names = ['red_hi', 'red', 'red_lo', 'cream', 'cream_lo', 'belt', 'gold', 'boot', 'boot_hi']
    assert len(free) >= len(names), (len(free), len(names))
    slot = {}
    for n, k in zip(names, free):
        pal[k] = c555(*oc[n]); slot[n] = k
    for k in free[len(names):]: pal[k] = c555(*oc['red'])
    return pal, slot

def opaque(f, x, y): return 0 <= x < 32 and 0 <= y < 32 and f[y][x] != 0

def draw_santa(av, stock, frame_no, slot, kind):
    """Returns (new 32x32 of values 0..15 or KEEP)."""
    f = stock
    H = 32
    rows = [y for y in range(H) if any(f[y])]
    top, bot = rows[0], rows[-1]
    out = [[KEEP if f[y][x] else 0 for x in range(32)] for y in range(H)]
    skin = av['skin']; line = av['line']
    # face rows (front/side views): first row holding skin; back views have none
    srows = [y for y in range(H) if any(v in skin for v in f[y])]
    hasface = kind != 0
    face_top = srows[0] if hasface else top + 11
    # ---- cap: everything that is not outline/skin above the face line, within the head rows
    cols = sorted({x for y in range(top, face_top) for x in range(32) if f[y][x]})
    hatpix = {}
    for y in range(top, face_top + (0 if hasface else 0)):
        for x in range(32):
            v = f[y][x]
            if v and v not in line and v not in skin and v not in av['keephair']:
                hatpix[(x, y)] = v
    # hat shading by position: light from the upper left
    if hatpix:
        xs = [p[0] for p in hatpix]; ys = [p[1] for p in hatpix]
        x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
        for (x, y), v in hatpix.items():
            u = (x - x0) / max(1, x1 - x0); w = (y - y0) / max(1, y1 - y0)
            s = u * 0.6 + w * 0.4
            out[y][x] = slot['red_hi'] if s < 0.28 else slot['red'] if s < 0.7 else slot['red_lo']
        # fur band: two rows across the cap, level with the lowest middle column
        colbot = {}
        for (x, y) in hatpix: colbot[x] = max(colbot.get(x, -1), y)
        mids = sorted(colbot[x] for x in colbot if x0 + (x1 - x0) * 0.25 <= x <= x0 + (x1 - x0) * 0.75)
        cb = mids[len(mids) // 2] if mids else y1
        if kind != 0: cb = min(cb, face_top - 1)
        for (x, y), v in list(hatpix.items()):
            if v in av['hair'] and kind != 0 and y >= cb and any(opaque(f, x, y + d) and f[y + d][x] in skin for d in (1,)):
                out[y][x] = KEEP                      # the fringe stays visible under the band
            elif y >= cb - 1:
                out[y][x] = slot['cream'] if (x + y) % 4 else slot['cream_lo']
        # the stock cap has a dark diagonal inside it; in the Santa cap that interior is shaded red instead (the outline stays)
        for y in range(y0, min(face_top, 32)):
            for x in range(x0, x1 + 1):
                if f[y][x] in av['line'] and all(opaque(f, x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))) and out[y][x] == KEEP:
                    out[y][x] = slot['cream'] if y >= cb - 1 else slot['red_lo']
        # the cap's tail trails behind (away from the way the avatar faces) and ends in a pom-pom that swings with the step
        side = -1 if kind == 3 else 1
        ol = av['line_slot']
        edge = lambda yy: (max if side > 0 else min)([x for (x, y) in hatpix if y == yy] or [x1 if side > 0 else x0])
        ax = edge(y0 + 2)
        ph = (frame_no - 1) % 4
        sway = (0, 1, 0, 1)[ph]; bob = 1 if ph in (1, 3) else 0
        tail = [(ax + side * 1, y0 + 2), (ax + side * 2, y0 + 2), (ax + side * 2, y0 + 3), (ax + side * 3, y0 + 4), (ax + side * 3, y0 + 5)]
        pom = [(ax + side * (3 + sway), y0 + 6 + bob), (ax + side * (4 + sway), y0 + 6 + bob), (ax + side * (3 + sway), y0 + 7 + bob), (ax + side * (4 + sway), y0 + 7 + bob)]
        cells = {}
        for (xx, yy) in tail: cells[(xx, yy)] = slot['red']
        cells[tail[0]] = slot['red_hi']; cells[tail[-1]] = slot['red_lo']
        for i, (xx, yy) in enumerate(pom): cells[(xx, yy)] = slot['cream_lo'] if i == 3 else slot['cream']
        # a thin neck of tail pixels joins the last tail cell to the pom-pom so it never floats
        for (xx, yy), c in cells.items():
            if 0 <= xx < 32 and 0 <= yy < 32 and (out[yy][xx] == 0 or (out[yy][xx] == KEEP and f[yy][xx] in av['line'])): out[yy][xx] = c
        for (xx, yy) in list(cells):
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                ax2, ay2 = xx + dx, yy + dy
                if 0 <= ax2 < 32 and 0 <= ay2 < 32 and out[ay2][ax2] == 0 and (ax2, ay2) not in cells: out[ay2][ax2] = ol
    # ---- body: below the head
    body_top = face_top + 6 if hasface else top + 13
    cloth = {}
    for y in range(body_top, bot + 1):
        for x in range(32):
            v = f[y][x]
            if v and v not in line and v not in skin and v not in av['keephair']: cloth[(x, y)] = v
    if cloth:
        colbot = {}
        for (x, y) in cloth: colbot[x] = max(colbot.get(x, -1), y)
        cy = [y for _, y in cloth]
        c0, c1 = min(cy), max(cy)
        belt_y = c0 + max(2, (c1 - c0) // 2 - 1)
        cx = [x for x, y in cloth if y == belt_y] or [16]
        mid = (min(cx) + max(cx)) // 2
        for (x, y), v in cloth.items():
            d = colbot[x] - y     # rows above this column's lowest pixel
            if colbot[x] >= bot - 1 and d <= 1:
                out[y][x] = slot['boot_hi'] if (d == 1 and (x + y) % 2 == 0) else slot['boot']
            elif colbot[x] >= bot - 1 and d <= 3:
                out[y][x] = slot['cream'] if (x + y) % 3 else slot['cream_lo']
            elif y == belt_y:
                out[y][x] = slot['gold'] if (kind == 1 and abs(x - mid) <= 1) else slot['belt']
            else:
                u = (x - min(x for x, _ in cloth)) / max(1, max(x for x, _ in cloth) - min(x for x, _ in cloth))
                out[y][x] = slot['red_hi'] if (y == c0 or (u < 0.3 and y < belt_y)) else slot['red_lo'] if u > 0.75 else slot['red']
        # cuffs: a cloth pixel directly above a skin pixel (hand) becomes cream
        for (x, y) in cloth:
            if y + 1 < 32 and f[y + 1][x] in skin and y >= belt_y - 2: out[y][x] = slot['cream']
    return out

def main():
    D, outh = sys.argv[1], sys.argv[2]
    prev = sys.argv[3] if len(sys.argv) > 3 else None
    res = {}
    for who, av in AV.items():
        cols, fr = load(D, av['mid'])
        pal, slot = build_palette(av, cols, SANTA)
        frames = {}; canon = {}
        for n in sorted(fr):
            key = tuple(tuple(r) for r in fr[n])
            if key in canon:      # frames that share one stock texel block must share one drawing (the game stores the block once)
                frames[n] = frames[canon[key]]; continue
            canon[key] = n

            # direction of the 8-frame group: 1-4 away, 5-8 facing, 9-12 / 13-16 sides (walk); running repeats them at 17-32
            g = ((n - 1) % 16) // 4
            frames[n] = draw_santa(av, fr[n], n, slot, g)
        res[who] = (cols, fr, pal, frames)
    if prev:
        from PIL import Image
        os.makedirs(prev, exist_ok=True)
        for scale in (1, 6):
            for who, (cols, fr, pal, frames) in res.items():
                for part, rng in (('walk', range(1, 17)), ('run', range(17, 33))):
                    W = 8
                    im = Image.new("RGB", (W * 34 * scale, 4 * 34 * scale), (196, 226, 196))
                    for j, n in enumerate(rng):
                        for side, (img, palette) in enumerate(((fr[n], cols), (frames[n], None))):
                            for y in range(32):
                                for x in range(32):
                                    v = img[y][x]
                                    if v == 0: continue
                                    if palette is None:
                                        c = rgb(pal[fr[n][y][x]]) if v == KEEP else rgb(pal[v])
                                    else:
                                        c = rgb(cols[v])
                                    px0 = (j % W) * 34 * scale + (side * 0) + x * scale
                                    py0 = ((j // W) * 2 + side) * 34 * scale + y * scale
                                    for a in range(scale):
                                        for b in range(scale): im.putpixel((px0 + a, py0 + b), c)
                    im.save(os.path.join(prev, 'santa_%s_%s_%dx.png' % (who, part, scale)))
    # ---- header: palette per avatar, then per frame runs of (len, value)
    with open(outh, 'w') as h:
        h.write('/* generated by tools/xmas_art/make_outfits.py: original pixels. KEEP (16) = leave the stock pixel. Do not edit by hand. */\n#pragma once\n#include <stdint.h>\n')
        h.write('enum { kXoKeep = 16 };\n')
        for who, (cols, fr, pal, frames) in res.items():
            h.write('static const uint16_t kXoSantaPal_%s[16] = { %s };\n' % (who, ', '.join('0x%04X' % p for p in pal)))
            h.write('/* %s walk+run, frames 1..32: (run length, value) pairs, 1024 pixels per frame in row order */\n' % who)
            h.write('static const uint8_t kXoSanta_%s[] = {\n' % who)
            for n in sorted(frames):
                flat = [v for row in frames[n] for v in row]
                runs = []; i = 0
                while i < 1024:
                    j = i
                    while j < 1024 and flat[j] == flat[i] and j - i < 255: j += 1
                    runs += [j - i, flat[i]]; i = j
                h.write('  /* frame %d */ %s,\n' % (n, ', '.join(map(str, runs))))
            h.write('};\n')
    print('wrote', outh)

main()
