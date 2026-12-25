#!/usr/bin/env python3
"""Christmas outfits for the player avatar (Santa, Elf, Snowman), drawn by this script: original pixels.

The stock avatar frames are read from the ROM's mmodel NARC on the PC ONLY AS A TEMPLATE (silhouette, head line, feet line, step motion).
They are never written out. The header holds, per file, a full 16-colour palette per outfit and, per frame, only the runs we drew; where a
stock pixel stays (face, hands, hair fringe, black outline) the run says KEEP, so no stock art is in git.

usage:  make_outfits.py <decomp-dir> <out.h> [<preview-dir>]
        <decomp-dir> must hold files/data/mmodel/mmodel/mmodel_<id>.NSBTX (extracted from your own ROM, never committed)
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
def opaque(f, x, y): return 0 <= x < 32 and 0 <= y < 32 and f[y][x] != 0

# ---- avatars: roles are indices of the WALK palette (the reference); other files are mapped to it by exact colour ---------------------------
AV = {
  'ethan': dict(walk=69, skin={8, 11}, line={3}, hair={6, 1}, keephair=set(), keep_roles={0, 1, 3, 6, 7, 8, 11}, line_role=3),
  'lyra':  dict(walk=70, skin={11, 12}, line={5, 15}, hair={10, 8}, keephair={10, 8}, keep_roles={0, 5, 8, 10, 11, 12, 15}, line_role=5),
}
# (state, ethan mmodel, lyra mmodel): the states the player really appears in; story outfits (Rocket disguise) and the Pokeathlon are left alone
STATES = [('walk', 69, 70), ('cycle', 71, 72), ('surf', 73, 74), ('hm', 75, 76), ('water', 77, 78), ('fish', 79, 80), ('gear', 85, 86),
          ('save', 87, 88), ('heal', 89, 90), ('ladder', 81, 82), ('apricorn', 207, 208)]

OUTFITS = {
  'santa': dict(cap_hi=(232, 64, 56), cap=(196, 36, 44), cap_lo=(140, 24, 40), trim=(250, 244, 226), trim_lo=(214, 204, 190),
                belt=(52, 36, 40), gold=(252, 204, 60), boot=(54, 34, 34), boot_hi=(96, 64, 56)),
  'elf':   dict(cap_hi=(96, 190, 84), cap=(40, 140, 62), cap_lo=(22, 92, 52), trim=(214, 48, 52), trim_lo=(150, 28, 44),
                belt=(236, 190, 52), gold=(255, 236, 140), boot=(110, 66, 34), boot_hi=(158, 102, 56)),
  'snow':  dict(cap_hi=(70, 70, 86), cap=(36, 36, 48), cap_lo=(18, 18, 28), trim=(250, 252, 255), trim_lo=(176, 196, 226),
                belt=(212, 44, 48), gold=(150, 24, 40), boot=(30, 28, 32), boot_hi=(122, 78, 44)),
}
NAMES = ['cap_hi', 'cap', 'cap_lo', 'trim', 'trim_lo', 'belt', 'gold', 'boot', 'boot_hi']

def role_map(cols, ref): return [ref.index(c) if c in ref else -1 for c in cols]

def build_palette(av, cols, rmap, oc):
    pal = [None] * 16
    for k in range(16):
        if k == 0 or rmap[k] in av['keep_roles']: pal[k] = cols[k]
    free = [k for k in range(16) if pal[k] is None]
    assert len(free) >= len(NAMES), (len(free), len(NAMES))
    slot = {}
    for n, k in zip(NAMES, free):
        pal[k] = c555(*oc[n]); slot[n] = k
    for k in free[len(NAMES):]: pal[k] = c555(*oc['cap'])
    return pal, slot

def kind_of(av, f, top):
    """0 away from the viewer, 1 facing it, 2 facing left, 3 facing right (read from where the face pixels sit)."""
    skin = av['skin']
    pts = [(x, y) for y in range(top + 6, min(32, top + 17)) for x in range(32) if f[y][x] in skin]
    if len(pts) < 3: return 0
    allx = [x for y in range(top, top + 14) for x in range(32) if f[y][x]]
    cx = (min(allx) + max(allx)) / 2.0
    mx = sum(x for x, _ in pts) / len(pts)
    return 2 if mx < cx - 1.6 else 3 if mx > cx + 1.6 else 1

def head_info(av, f, kind):
    rows = [y for y in range(32) if any(f[y])]
    top, bot = rows[0], rows[-1]
    skin = av['skin']; line = av['line']
    srows = [y for y in range(top, min(32, top + 17)) if any(v in skin for v in f[y])]
    hasface = kind != 0 and bool(srows)
    face_top = srows[0] if hasface else top + 11
    hat = {}
    for y in range(top, face_top):
        for x in range(32):
            v = f[y][x]
            if v and v not in line and v not in skin and v not in av['keephair']: hat[(x, y)] = v
    return top, bot, hasface, face_top, hat

def draw_suit(av, f, frame_no, slot, kind, style):
    top, bot, hasface, face_top, hatpix = head_info(av, f, kind)
    out = [[KEEP if f[y][x] else 0 for x in range(32)] for y in range(32)]
    skin = av['skin']; line = av['line']
    elf = style == 'elf'
    if hatpix:
        xs = [p[0] for p in hatpix]; ys = [p[1] for p in hatpix]
        x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
        for (x, y), v in hatpix.items():
            u = (x - x0) / max(1, x1 - x0); w = (y - y0) / max(1, y1 - y0)
            s = u * 0.6 + w * 0.4
            out[y][x] = slot['cap_hi'] if s < 0.28 else slot['cap'] if s < 0.7 else slot['cap_lo']
        colbot = {}
        for (x, y) in hatpix: colbot[x] = max(colbot.get(x, -1), y)
        mids = sorted(colbot[x] for x in colbot if x0 + (x1 - x0) * 0.25 <= x <= x0 + (x1 - x0) * 0.75)
        cb = mids[len(mids) // 2] if mids else y1
        if kind != 0: cb = min(cb, face_top - 1)
        band = (lambda y: y >= cb) if elf else (lambda y: y >= cb - 1)
        for (x, y), v in list(hatpix.items()):
            if v in av['hair'] and kind != 0 and y >= cb and any(opaque(f, x, y + d) and f[y + d][x] in skin for d in (1,)):
                out[y][x] = KEEP
            elif band(y):
                out[y][x] = slot['trim'] if (elf or (x + y) % 4) else slot['trim_lo']
        for y in range(y0, min(face_top, 32)):
            for x in range(x0, x1 + 1):
                if f[y][x] in line and all(opaque(f, x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))) and out[y][x] == KEEP:
                    out[y][x] = slot['trim'] if (y >= cb - (0 if elf else 1)) else slot['cap_lo']
        side = -1 if kind == 3 else 1
        ol = av['line_slot']
        edge = lambda yy: (max if side > 0 else min)([x for (x, y) in hatpix if y == yy] or [x1 if side > 0 else x0])
        ax = edge(y0 + 2)
        ph = (frame_no - 1) % 4
        sway = (0, 1, 0, 1)[ph]; bob = 1 if ph in (1, 3) else 0
        cells = {}
        if elf:   # a long pointed tip, bent over to one side, flicking with the step
            tip = [(ax + side * 1, y0 + 2), (ax + side * 2, y0 + 2), (ax + side * 3, y0 + 3), (ax + side * (3 + sway), y0 + 4 + bob), (ax + side * (4 + sway), y0 + 5 + bob)]
            for k, (xx, yy) in enumerate(tip): cells[(xx, yy)] = slot['cap_hi'] if k == 0 else slot['cap_lo'] if k >= 3 else slot['cap']
        else:
            tail = [(ax + side * 1, y0 + 2), (ax + side * 2, y0 + 2), (ax + side * 2, y0 + 3), (ax + side * 3, y0 + 4), (ax + side * 3, y0 + 5)]
            pom = [(ax + side * (3 + sway), y0 + 6 + bob), (ax + side * (4 + sway), y0 + 6 + bob), (ax + side * (3 + sway), y0 + 7 + bob), (ax + side * (4 + sway), y0 + 7 + bob)]
            for (xx, yy) in tail: cells[(xx, yy)] = slot['cap']
            cells[tail[0]] = slot['cap_hi']; cells[tail[-1]] = slot['cap_lo']
            for i, (xx, yy) in enumerate(pom): cells[(xx, yy)] = slot['trim_lo'] if i == 3 else slot['trim']
        for (xx, yy), c in cells.items():
            if 0 <= xx < 32 and 0 <= yy < 32 and (out[yy][xx] == 0 or (out[yy][xx] == KEEP and f[yy][xx] in line)): out[yy][xx] = c
        for (xx, yy) in list(cells):
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                a2, b2 = xx + dx, yy + dy
                if 0 <= a2 < 32 and 0 <= b2 < 32 and out[b2][a2] == 0 and (a2, b2) not in cells: out[b2][a2] = ol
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
        minx = min(x for x, _ in cloth); maxx = max(x for x, _ in cloth)
        for (x, y), v in cloth.items():
            d = colbot[x] - y
            if colbot[x] >= bot - 1 and d <= 1:
                out[y][x] = slot['boot_hi'] if (d == 1 and (x + y) % 2 == 0) else slot['boot']
            elif colbot[x] >= bot - 1 and d <= 3:
                if elf: out[y][x] = slot['cap_lo'] if (x + d) % 2 == 0 else slot['cap']
                else: out[y][x] = slot['trim'] if (x + y) % 3 else slot['trim_lo']
            elif y == belt_y:
                out[y][x] = slot['gold'] if (kind == 1 and abs(x - mid) <= 1) else slot['belt']
            else:
                u = (x - minx) / max(1, maxx - minx)
                out[y][x] = slot['cap_hi'] if (y == c0 or (u < 0.3 and y < belt_y)) else slot['cap_lo'] if u > 0.75 else slot['cap']
        for (x, y) in cloth:
            if y + 1 < 32 and f[y + 1][x] in skin and y >= belt_y - 2: out[y][x] = slot['trim']
        if elf:
            for (x, y) in cloth:
                if y == c0: out[y][x] = slot['trim']
            if kind in (2, 3):   # pointed toe
                for y in (bot - 1, bot):
                    xs2 = [x for x in range(32) if f[y][x] and out[y][x] == slot['boot']]
                    if xs2:
                        tx = (min(xs2) - 1) if kind == 2 else (max(xs2) + 1)
                        if 0 <= tx < 32 and out[y][tx] == 0: out[y][tx] = slot['boot']
    return out

def draw_snow(av, f, frame_no, slot, kind):
    """A snowman: round cream body wider than the avatar, coal buttons, a scarf whose tail swings with the step, a small black top hat."""
    top, bot, hasface, face_top, hatpix = head_info(av, f, kind)
    out = [[0] * 32 for _ in range(32)]
    line = av['line']; ol = av['line_slot']
    cut = face_top + 6 if hasface else top + 13
    hairy = (face_top - 3) if hasface else (top + 9)      # the skull above this row is replaced by the top hat
    for y in range(hairy, cut):
        for x in range(32):
            if f[y][x]: out[y][x] = KEEP
    for (x, y) in hatpix:
        if y >= hairy: out[y][x] = slot['cap_lo'] if (x + y) % 3 else slot['cap']      # what is left of the cap is dark hair
    xs = [x for y in range(hairy, hairy + 3) for x in range(32) if f[y][x]] or [12, 20]
    hcx = (min(xs) + max(xs)) // 2
    by = hairy - 1
    for x in range(hcx - 5, hcx + 6): out[by][x] = ol
    for x in range(hcx - 4, hcx + 5): out[by][x] = slot['cap']
    for x in range(hcx - 5, hcx + 6): out[by + 1][x] = ol
    for yy in range(by - 5, by):
        if yy < 0: continue
        for x in range(hcx - 3, hcx + 4):
            out[yy][x] = ol if (x in (hcx - 3, hcx + 3) or yy == by - 5) else (slot['cap_hi'] if x == hcx - 2 else slot['cap'])
    for x in range(hcx - 2, hcx + 3): out[by - 1][x] = slot['belt']
    foot = sorted({x for x in range(32) if f[bot][x] or f[bot - 1][x]})
    cxb = (min(foot) + max(foot)) // 2 if foot else 16
    ry0, ry1 = cut - 2, bot - 1
    for y in range(ry0, ry1 + 1):
        t = (y - ry0) / max(1, ry1 - ry0)
        hw = 4.0 + 4.2 * (1 - (2 * t - 1) ** 2) ** 0.5
        for x in range(32):
            if abs(x - cxb) <= hw:
                edge = abs(x - cxb) > hw - 1
                tt = (x - (cxb - hw)) / max(1.0, 2 * hw)
                out[y][x] = ol if (edge or y in (ry0, ry1)) else (slot['trim'] if tt < 0.7 else slot['trim_lo'])
    if kind == 1:
        for k in range(3):
            if ry0 + 4 + k * 2 < ry1: out[ry0 + 4 + k * 2][cxb] = ol
    ph = (frame_no - 1) % 4; sw = (0, 1, 0, -1)[ph]
    sy = ry0 + 1
    for x in range(cxb - 6, cxb + 7):
        if out[sy][x] not in (0, ol): out[sy][x] = slot['belt']
        if out[sy + 1][x] not in (0, ol) and abs(x - cxb) < 6: out[sy + 1][x] = slot['gold']
    tx = cxb + (-4 if kind == 2 else 3)
    for k in range(4):
        xx = tx + (sw if k >= 2 else 0) * (-1 if kind == 3 else 1); yy = sy + 2 + k
        for dx in (0, 1):
            if 0 <= xx + dx < 32 and 0 <= yy < 32: out[yy][xx + dx] = slot['belt'] if k % 2 == 0 else slot['gold']
        if 0 <= xx + 2 < 32 and 0 <= yy < 32: out[yy][xx + 2] = ol
    for x in range(32):          # coal feet where the stock feet are (the stride is the stock's)
        if f[bot][x]: out[bot][x] = slot['boot']
        if f[bot - 1][x] and out[bot - 1][x] in (0, ol): out[bot - 1][x] = slot['boot']
    return out

def build_all(D):
    res = {}
    for who, av in AV.items():
        refcols, _ = load(D, av['walk'])
        for style in OUTFITS: res[(style, who)] = []
        for sname, em, lm in STATES:
            mid = em if who == 'ethan' else lm
            cols, fr = load(D, mid)
            rmap = role_map(cols, refcols)
            rfr = {n: [[(rmap[v] if rmap[v] >= 0 else 99) if v else 0 for v in row] for row in fr[n]] for n in fr}
            for style, oc in OUTFITS.items():
                pal, slot = build_palette(av, cols, rmap, oc)
                av['line_slot'] = [k for k in range(16) if rmap[k] == av['line_role']][0]
                frames = {}; canon = {}
                for n in sorted(fr):
                    key = tuple(tuple(r) for r in fr[n])
                    if key in canon: frames[n] = frames[canon[key]]; continue
                    canon[key] = n
                    f = rfr[n]
                    top = [y for y in range(32) if any(f[y])][0]
                    kind = kind_of(av, f, top)
                    frames[n] = draw_snow(av, f, n, slot, kind) if style == 'snow' else draw_suit(av, f, n, slot, kind, style)
                res[(style, who)].append((sname, mid, cols, fr, pal, frames))
    return res

def preview(res, prev, scale):
    from PIL import Image
    os.makedirs(prev, exist_ok=True)
    for (style, who), items in res.items():
        for (sname, mid, cols, fr, pal, frames) in items:
            ns = sorted(fr); W = 8
            rows = (len(ns) + W - 1) // W
            im = Image.new('RGB', (W * 34 * scale, rows * 2 * 34 * scale), (196, 226, 196))
            for j, n in enumerate(ns):
                for side, img in ((0, fr[n]), (1, frames[n])):
                    for y in range(32):
                        for x in range(32):
                            v = img[y][x]
                            if v == 0: continue
                            c = rgb(cols[v]) if side == 0 else (rgb(pal[fr[n][y][x]]) if v == KEEP else rgb(pal[v]))
                            px0 = (j % W) * 34 * scale + x * scale; py0 = ((j // W) * 2 + side) * 34 * scale + y * scale
                            for a in range(scale):
                                for b in range(scale): im.putpixel((px0 + a, py0 + b), c)
            im.save(os.path.join(prev, '%s_%s_%s_%dx.png' % (style, who, sname, scale)))

def main():
    D, outh = sys.argv[1], sys.argv[2]
    prev = sys.argv[3] if len(sys.argv) > 3 else None
    res = build_all(D)
    if prev: preview(res, prev, 1); preview(res, prev, 6)
    with open(outh, 'w') as h:
        h.write('/* generated by tools/xmas_art/make_outfits.py: original pixels. KEEP (16) = leave the stock pixel. Do not edit by hand. */\n#pragma once\n#include <stdint.h>\n')
        h.write('enum { kXoKeep = 16 };\n')
        tab = []
        for (style, who), items in res.items():
            for (sname, mid, cols, fr, pal, frames) in items:
                nm = '%s_%s_%s' % (style, who, sname)
                h.write('static const uint16_t kXoPal_%s[16] = { %s };\n' % (nm, ', '.join('0x%04X' % p for p in pal)))
                h.write('static const uint8_t kXoPix_%s[] = {\n' % nm)
                for n in sorted(frames):
                    flat = [v for row in frames[n] for v in row]
                    runs = []; i = 0
                    while i < 1024:
                        j = i
                        while j < 1024 and flat[j] == flat[i] and j - i < 255: j += 1
                        runs += [j - i, flat[i]]; i = j
                    h.write(' %s,\n' % ', '.join(map(str, runs)))
                h.write('};\n')
                tab.append((['santa', 'elf', 'snow'].index(style) + 1, mid, nm, max(frames)))
        h.write('/* outfit (1 Santa, 2 Elf, 3 Snowman), mmodel member id, palette, pixel runs (frames 1..n in order), n */\n')
        h.write('static const struct { uint8_t outfit; uint16_t mid; const uint16_t *pal; const uint8_t *pix; uint8_t nfr; } kXoTab[] = {\n')
        for o, mid, nm, n in tab: h.write('  { %d, %d, kXoPal_%s, kXoPix_%s, %d },\n' % (o, mid, nm, nm, n))
        h.write('};\n')
    print('wrote', outh, os.path.getsize(outh), 'bytes')

main()
