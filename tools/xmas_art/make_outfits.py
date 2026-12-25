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
  # ess = the only stock colours (walk-palette roles) that may stay as KEEP pixels: black outline, skin, hair, eyes. Everything else of the stock
  # clothes and cap (jacket, trousers, cap and hat colours) is always repainted, on the head too. hair_role paints stock cap pixels that sit in the face rows.
  'ethan': dict(walk=69, skin={8, 11}, line={3}, hair={6, 1}, keephair=set(), ess={3, 1, 4, 6, 7, 8, 10, 11}, line_role=3, hair_role=6, bike={9, 12, 13}),
  'lyra':  dict(walk=70, skin={11, 12}, line={5, 15}, hair={10, 8}, keephair={10, 8}, ess={3, 5, 7, 8, 10, 11, 12}, line_role=5, hair_role=10, bike={1, 4}),
}
# (state, ethan mmodel, lyra mmodel): the states the player really appears in; story outfits (Rocket disguise) and the Pokeathlon are left alone
STATES = [('walk', 69, 70), ('cycle', 71, 72), ('surf', 73, 74), ('hm', 75, 76), ('water', 77, 78), ('fish', 79, 80), ('gear', 85, 86),
          ('save', 87, 88), ('heal', 89, 90), ('ladder', 81, 82), ('apricorn', 207, 208)]

# Per outfit: the colours that are ours, in priority order (at least 5 slots are always ours; the later ones only if the state has room), and what the other
# names fall back to: another of ours, 'ink' (the stock black outline) or 'hair' (the stock dark hair colour).
OUTFITS = {
  'santa': dict(ours=[('cap', (196, 36, 44)), ('cap_lo', (140, 24, 40)), ('trim', (250, 244, 226)), ('gold', (252, 204, 60)), ('cap_hi', (232, 64, 56))],
                alias=dict(trim_lo='trim', belt='ink', boot='ink', boot_hi='hair')),
  'elf':   dict(ours=[('cap', (40, 140, 62)), ('cap_lo', (28, 108, 58)), ('trim', (214, 48, 52)), ('belt', (236, 190, 52)), ('boot', (110, 66, 34)), ('cap_hi', (96, 190, 84))],
                alias=dict(trim_lo='trim', gold='belt', boot_hi='boot')),
  'snow':  dict(ours=[('trim', (250, 252, 255)), ('trim_lo', (166, 190, 226)), ('belt', (212, 44, 48)), ('gold', (150, 24, 40)), ('cap_hi', (84, 86, 104))],
                alias=dict(cap='ink', cap_lo='ink', boot='ink', boot_hi='hair')),
}
NAMES = ['cap_hi', 'cap', 'cap_lo', 'trim', 'trim_lo', 'belt', 'gold', 'boot', 'boot_hi']

def role_map(cols, ref): return [ref.index(c) if c in ref else -1 for c in cols]

def build_palette(av, cols, rmap, oc, S, ink, hair):
    """Stock colours only for the indices in S (outline, skin, hair, eyes, plus the props a state really has); every other slot is ours."""
    pal = [None] * 16
    pal[0] = cols[0]
    for k in S: pal[k] = cols[k]
    free = [k for k in range(16) if pal[k] is None]
    ours = oc['ours']; slot = {'ink': ink, 'hair': hair}
    if len(free) < 5: print('  WARNING only %d slots of ours' % len(free))
    for (n, c), k in zip(ours, free):
        pal[k] = c555(*c); slot[n] = k
    first = ours[0][0]
    for n, _ in ours:
        if n not in slot: slot[n] = slot[first]
    for n in NAMES:
        if n in slot: continue
        m = oc['alias'].get(n, first); guard = 0
        while m not in slot and guard < 4: m = oc['alias'].get(m, first); guard += 1
        slot[n] = slot[m] if m in slot else slot[first]
    for k in free[len(ours):]: pal[k] = c555(*ours[0][1])
    sk = [k for k in sorted(S) if rmap[k] in av['skin']]
    if sk: slot['skin'] = sk[0]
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

def centre_cols(f, top):
    allx = [x for y in range(top, min(32, top + 14)) for x in range(32) if f[y][x]]
    cx = (min(allx) + max(allx)) // 2 if allx else 16
    return range(max(0, cx - 5), min(32, cx + 6))

def head_info(av, f, kind):
    rows = [y for y in range(32) if any(f[y])]
    top, bot = rows[0], rows[-1]
    skin = av['skin']; line = av['line']
    cc = centre_cols(f, top)
    srows = [y for y in range(top, min(32, top + 17)) if sum(f[y][x] in skin for x in cc) >= 2]
    hasface = kind != 0 and bool(srows)
    face_top = srows[0] if hasface else top + 11
    hat = {}
    for y in range(top, face_top):
        for x in range(32):
            v = f[y][x]
            if v and v not in line and v not in skin and v not in av['keephair']: hat[(x, y)] = v
    return top, bot, hasface, face_top, hat

def head_box(av, f, kind, top, face_top):
    """x extent of the head itself (the skin of the face plus one pixel of hair/outline each side; the back view uses the stock skull minus its brim)."""
    sk = [x for y in range(face_top, min(32, face_top + 5)) for x in range(32) if f[y][x] in av['skin']]
    if kind != 0 and len(sk) >= 3: return max(0, min(sk) - 1), min(31, max(sk) + 1)
    xs = [x for y in range(top + 3, top + 9) for x in range(32) if f[y][x] and f[y][x] not in av['keephair']]
    if not xs: return 11, 20
    return min(xs) + 1, max(xs) - 1

def chin_row(av, f, kind, top, face_top, bot):
    if kind == 0: return top + 12
    y = face_top
    cc = centre_cols(f, top)
    while y + 1 <= bot - 4 and sum(1 for x in cc if f[y + 1][x] in av['skin']) >= 2 and y < face_top + 9: y += 1
    return y

def start_out(av, f, kind, top, face_top, body_top, hands=True, hx0=0, hx1=31, hair=1, back=1, nohair=False):
    """Our own sprite starts EMPTY. Only the face, the fringe, the pigtails and the hands come from the stock frame (KEEP), and only in the colours of av['ess'];
    stock cap or jacket colours that sit in the face rows become hair (inside the head box) and nothing outside it. Props are added back later."""
    out = [[0] * 32 for _ in range(32)]
    for y in range(32):
        for x in range(32):
            v = f[y][x]
            if not v: continue
            if v in av['keephair'] and y < body_top + 3: out[y][x] = KEEP
            elif y >= face_top - 1 and y < body_top:
                if kind == 0 and v not in av['skin'] and v not in av['line']: out[y][x] = hair if v in av['hair'] and not nohair else back   # seen from behind the stock hair/cap is all hair or cap
                elif v in av['ess']: out[y][x] = KEEP
                elif hx0 - 1 <= x <= hx1 + 1: out[y][x] = hair
            elif hands and y >= body_top and v in av['skin']: out[y][x] = KEEP          # hands
    return out

def put(out, x, y, c, over=(0,)):
    if 0 <= x < 32 and 0 <= y < 32 and out[y][x] in over: out[y][x] = c

def outline_mask(out, mask, ol):
    for (x, y) in list(mask):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            a, b = x + dx, y + dy
            if 0 <= a < 32 and 0 <= b < 32 and out[b][a] == 0 and (a, b) not in mask: out[b][a] = ol

def cap_santa(av, out, slot, kind, ph, hx0, hx1, brim_y, ol):
    W = hx1 - hx0 + 1; cx = (hx0 + hx1) / 2.0
    lean = -1 if kind == 3 else 1
    mask = {}
    wx = 0 if kind in (0, 1) else 1
    for x in range(hx0 - wx, hx1 + 1 + wx):                              # fur band, two rows, fluffy lower edge
        mask[(x, brim_y - 1)] = 'trim'; mask[(x, brim_y)] = 'trim' if (x + ph) % 3 else 'trim_lo'
    H = 6
    for k in range(1, H + 1):
        hw = max(1.2, (W / 2.0 - 0.2) * (1 - (k / (H + 1.3)) ** 2) ** 0.5 - 0.35 * k)
        c = cx + lean * (k // 2)
        y = brim_y - 1 - k
        for x in range(int(round(c - hw)), int(round(c + hw)) + 1):
            u = (x - (c - hw)) / max(1.0, 2 * hw)
            mask[(x, y)] = 'cap_hi' if u < 0.3 else 'cap_lo' if u > 0.72 else 'cap'
    ytop = brim_y - 1 - H; xt = int(round(cx + lean * (H // 2)))
    sway = (0, 1, 0, 1)[ph % 4]
    for i, (dx, dy) in enumerate(((1, 0), (2, 1), (3, 2), (3, 3), (3, 4))):   # the tip flops over and hangs beside the head
        mask[(xt + lean * dx, ytop + dy)] = 'cap' if i < 3 else 'cap_lo'
    bx = xt + lean * (3 + sway); by = ytop + 5 + (1 if ph % 4 in (1, 3) else 0)
    for dx in range(-1, 2):
        for dy in range(0, 3):
            if abs(dx) + (1 if dy != 1 else 0) <= 1 or (dx == 0): mask[(bx + dx, by + dy)] = 'trim_lo' if (dx > 0 and dy == 2) else 'trim'
    mask[(bx, by + 1)] = 'gold'                                                           # a bell in the bobble
    for (x, y), n in mask.items():
        if 0 <= y < 32 and 0 <= x < 32: out[y][x] = slot[n]
    outline_mask(out, {p for p in mask if 0 <= p[0] < 32 and 0 <= p[1] < 32}, ol)

def cap_elf(av, out, slot, kind, ph, hx0, hx1, brim_y, ol, face_top):
    W = hx1 - hx0 + 1; cx = (hx0 + hx1) / 2.0
    lean = -1 if kind == 3 else 1
    mask = {}
    for x in range(hx0, hx1 + 1): mask[(x, brim_y)] = 'trim'                         # zigzag red brim
    for x in range(hx0, hx1 + 1):
        if (x - hx0) % 2 == 0: mask[(x, brim_y - 1)] = 'trim'
        else: mask[(x, brim_y - 1)] = 'cap_lo'
    H = 8
    cum = 0
    for k in range(1, H + 1):
        hw = max(0.6, (W / 2.0 - 0.4) * (1 - (k - 0.5) / (H + 0.4)))
        if k > 3: cum += lean * (1 if k % 2 == 0 else 0) + (lean if k > 6 else 0) * 0
        c = cx + cum
        y = brim_y - 1 - k
        for x in range(int(round(c - hw)), int(round(c + hw)) + 1):
            u = (x - (c - hw)) / max(1.0, 2 * hw)
            mask[(x, y)] = 'cap_hi' if u < 0.3 else 'cap_lo' if u > 0.72 else 'cap'
    ytop = brim_y - 1 - H; xt = int(round(cx + cum)); sway = (0, 1, 0, 1)[ph % 4]
    for i, (dx, dy) in enumerate(((1, 0), (2, 1), (2 + sway, 2), (2 + sway, 3))):      # the bent tip droops and flicks with the step
        mask[(xt + lean * dx, ytop + dy)] = 'gold' if i == 3 else 'cap_lo' if i >= 2 else 'cap'   # a gold bell on the drooping tip
    for (x, y), n in mask.items():
        if 0 <= y < 32 and 0 <= x < 32: out[y][x] = slot[n]
    outline_mask(out, {p for p in mask if 0 <= p[0] < 32 and 0 <= p[1] < 32}, ol)
    sk = slot.get('skin')
    if sk is not None:                                                                  # pointed ears
        if kind in (0, 1):
            put(out, hx0 - 1, face_top + 1, sk); put(out, hx0 - 2, face_top, sk); put(out, hx1 + 1, face_top + 1, sk); put(out, hx1 + 2, face_top, sk)
        else:
            ex = hx1 if kind == 2 else hx0
            put(out, ex + lean, face_top + 1, sk); put(out, ex + 2 * lean, face_top, sk)

def paint_body(av, f, out, slot, kind, style, ph, body_top, bot, lyra):
    skin = av['skin']; ol = av['line_slot']; elf = style == 'elf'
    rows = {}
    for y in range(body_top, bot + 1):
        xs = [x for x in range(32) if f[y][x] and f[y][x] not in skin and f[y][x] not in av['keephair']]
        if xs: rows[y] = (min(xs), max(xs), set(xs))
    if not rows: return
    ys = sorted(rows); hem = bot - 2
    painted = {}
    for y in ys:
        lo, hi, xs = rows[y]
        if y >= bot - 1: painted[y] = set(xs)                                         # the two boot rows follow the stock feet
        else:
            s = set(range(lo, hi + 1))
            fl = 0
            if y == hem: fl = 2 if lyra else 1
            elif y == hem - 1: fl = 1 if lyra else 0
            elif y == hem - 2 and lyra: fl = 1
            for d in range(1, fl + 1): s.add(lo - d); s.add(hi + d)
            painted[y] = {x for x in s if 0 <= x < 32 and out[y][x] in (0,)}
    belt_y = body_top + max(2, int((hem - body_top) * 0.55))
    cxs = [(rows[y][0] + rows[y][1]) / 2.0 for y in ys if y <= hem]; cx = int(round(sum(cxs) / len(cxs))) if cxs else 16
    allp = {(x, y) for y in painted for x in painted[y]}
    for y in ys:
        xs = sorted(painted[y]); 
        if not xs: continue
        lo, hi = xs[0], xs[-1]
        for x in xs:
            if y >= bot - 1:                                                           # boots: dark, one highlight, outline round the edge
                c = slot['boot_hi'] if (y == bot - 1 and (x - 1 not in painted[y]) ) else slot['boot']
                if (x - 1 not in painted[y] or x + 1 not in painted[y]) and y == bot: c = ol
                if y == bot and (x, y + 1) not in allp and bot < 31 and False: c = ol
                out[y][x] = c; continue
            u = (x - lo) / max(1.0, hi - lo)
            if y == belt_y: c = slot['belt']
            elif y == hem: c = slot['trim'] if not elf else (slot['cap_lo'] if (x % 2 == 0) else 0)
            elif y == hem - 1 and not elf: c = slot['trim_lo'] if (x + ph) % 2 else slot['trim']
            else: c = slot['cap_hi'] if u < 0.3 else slot['cap_lo'] if u > 0.74 else slot['cap']
            if x in (lo, hi) and y != hem: c = ol if y != body_top else c
            out[y][x] = c
        if y == body_top:
            for x in range(max(lo, cx - 2), min(hi, cx + 2) + 1): out[y][x] = slot['trim']
    if kind in (0, 1):                                                                 # sleeve seams so the arms read as sleeves
        for y in ys:
            if body_top + 1 <= y <= hem - 2 and y != belt_y:
                for x in (cx - 4, cx + 3):
                    if x in painted[y] and out[y][x] in (slot['cap'], slot['cap_hi'], slot['cap_lo']): out[y][x] = slot['cap_lo']
    if belt_y in painted:                                                              # one clean belt line with a 2 px buckle
        if kind == 1:
            for dx in (-1, 0, 1): put(out, cx + dx, belt_y, slot['gold'], (slot['belt'],))
            put(out, cx, belt_y + 1, slot['gold'], (slot['cap'], slot['cap_hi'], slot['cap_lo'], slot['trim'], slot['belt']))
        elif kind in (2, 3):
            fx = (rows[belt_y][0] + 2) if kind == 2 else (rows[belt_y][1] - 2); put(out, fx, belt_y, slot['gold'], (slot['belt'],)); put(out, fx + (1 if kind == 2 else -1), belt_y, slot['gold'], (slot['belt'],))
    for y in ys:                                                                       # cuffs: the coat pixel above every kept hand
        for x in range(32):
            if out[y][x] == KEEP and f[y][x] in skin:
                for dx in (-1, 0, 1):
                    if (x + dx, y - 1) in allp and out[y - 1][x + dx] not in (0, KEEP, ol): out[y - 1][x + dx] = slot['trim']
    for (x, y) in list(allp):                                                          # outline: where the painted area meets empty space
        if y >= bot: continue
        for dx, dy in ((1, 0), (-1, 0), (0, -1)):
            a, b = x + dx, y + dy
            if 0 <= a < 32 and 0 <= b < 32 and out[b][a] == 0 and (a, b) not in allp and y < bot - 1: out[b][a] = ol
    if y >= 0:
        for x in painted.get(hem, ()):                                                  # hem edge under the coat
            if elf and x % 2 == 1 and out[hem][x] == 0: pass
    if elf and kind in (2, 3):                                                         # pointed toe
        xs2 = sorted(painted.get(bot, ()))
        if xs2:
            tx = (xs2[0] - 1) if kind == 2 else (xs2[-1] + 1)
            put(out, tx, bot, slot['boot'])
            put(out, tx + (-1 if kind == 2 else 1), bot, ol)

CUR_OL = [1]
def tidy(out):
    """drop KEEP pixels that touch nothing (stray stock pixels far from the drawn sprite)"""
    for y in range(32):
        for x in range(32):
            if out[y][x] == KEEP and not any(0 <= x + dx < 32 and 0 <= y + dy < 32 and out[y + dy][x + dx] != 0 for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy): out[y][x] = 0
    # clear pixels enclosed by the figure in the head rows would show the ground through the trainer: close them with the outline colour
    px = [v for row in out for v in row]
    ext = set(); st = [k for k in range(1024) if px[k] == 0 and (k % 32 in (0, 31) or k // 32 in (0, 31))]
    while st:
        k = st.pop()
        if k in ext: continue
        ext.add(k); st += [m for m, ok in ((k - 1, k % 32), (k + 1, k % 32 < 31), (k - 32, k > 31), (k + 32, k < 992)) if ok and px[m] == 0 and m not in ext]
    ys = [k // 32 for k in range(1024) if px[k]]
    if ys:
        lim = min(ys) + (max(ys) - min(ys)) * 0.6
        for k in range(1024):
            if px[k] == 0 and k not in ext and k // 32 <= lim: out[k // 32][k % 32] = CUR_OL[0]
    return out

AV_SKIN = {8, 11, 12}
def thin_props(f, skin, minsize=5):
    """the rod: pixels that are one pixel wide in a direction, in connected strings of at least minsize (a rod, a line), not skin"""
    def op(x, y): return 0 <= x < 32 and 0 <= y < 32 and f[y][x] != 0
    T = {(x, y) for y in range(32) for x in range(32) if f[y][x] and f[y][x] not in skin and (not (op(x - 1, y) or op(x + 1, y)) or not (op(x, y - 1) or op(x, y + 1)))}
    seen = set(); keep = set()
    for p in T:
        if p in seen: continue
        comp = []; st = [p]; seen.add(p)
        while st:
            q = st.pop(); comp.append(q)
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    r = (q[0] + dx, q[1] + dy)
                    if r in T and r not in seen: seen.add(r); st.append(r)
        if len(comp) >= minsize: keep.update(comp)
    return keep

def split_props(av, f, state):
    """(figure without props, {(x, y): (role, kind)}): kind 'x' = colour only this state has (Pokegear, can), 'rod' = fishing rod"""
    props = {}
    for y in range(32):
        for x in range(32):
            if f[y][x] >= 100: props[(x, y)] = (f[y][x], 'x')
    if state == 'fish':
        for (x, y) in thin_props(f, av['skin']):
            if (x, y) not in props: props[(x, y)] = (f[y][x], 'rod')
    fw = [[0 if (x, y) in props else f[y][x] for x in range(32)] for y in range(32)]
    return fw, props

def cut_lower(f, body_top, bot, props, frac=0.6):
    """bike: the rider's torso is redrawn, everything under it (frame, wheels, legs) is the vehicle: returns the figure without it and its first row"""
    hem = body_top + int(frac * (bot - body_top))
    for y in range(hem + 1, 32):
        for x in range(32):
            if f[y][x]: props[(x, y)] = (f[y][x], 'low'); f[y][x] = 0
    return hem

def narrow_torso(f, props, body_top, hem, cx, hw):
    """bike: the coat ends at the seat, no wider than the rider's torso plus a pixel; what sticks out beyond that is the bicycle (frame, handlebar, pedals)"""
    for y in range(body_top, hem + 1):
        for x in range(32):
            if f[y][x] and abs(x - cx) > hw and f[y][x] not in AV_SKIN:
                props[(x, y)] = (f[y][x], 'low'); f[y][x] = 0

def put_props(av, out, slot, props):
    S = av['S']
    for (x, y), (r, kd) in props.items():
        if r in S or r in av['ess'] or (kd == 'low' and r in av['bike']): out[y][x] = KEEP
        elif kd == 'low': out[y][x] = slot['boot']
        elif kd == 'rod': out[y][x] = slot['ink']

def draw_suit(av, f0, frame_no, slot, kind, style, state='walk'):
    f = [row[:] for row in f0]
    f, props = split_props(av, f, state)
    top = [y for y in range(32) if any(f[y])][0]
    _t, bot, hasface, face_top, hatpix = head_info(av, f, kind)
    ph = (frame_no - 1) % 4
    chin = chin_row(av, f, kind, top, face_top, bot)
    body_top = chin + 1
    if state == 'cycle':
        hem = cut_lower(f, body_top, bot, props); bot = hem + 2
    hx0, hx1 = head_box(av, f, kind, top, face_top)
    if state == 'cycle': narrow_torso(f, props, body_top, bot, (hx0 + hx1) // 2, (hx1 - hx0) // 2 + 2)
    out = start_out(av, f, kind, top, face_top, body_top, hx0=hx0, hx1=hx1, hair=slot['hair'], back=slot['cap_lo'])
    ol = av['line_slot']; lyra = av is AV['lyra']
    brim_y = face_top - 2
    paint_body(av, f, out, slot, kind, style, ph, body_top, bot, lyra)
    if style == 'elf': cap_elf(av, out, slot, kind, ph, hx0, hx1, brim_y, ol, face_top)
    else: cap_santa(av, out, slot, kind, ph, hx0, hx1, brim_y, ol)
    put_props(av, out, slot, props)
    return tidy(out)

def draw_snow(av, f0, frame_no, slot, kind, state='walk'):
    """A snowman: round cream body wider than the avatar, coal buttons, a scarf with a tail that swings with the step (a knot at the back), a small top hat."""
    f = [row[:] for row in f0]
    f, props = split_props(av, f, state)
    top, bot, hasface, face_top, hatpix = head_info(av, f, kind)
    ph = (frame_no - 1) % 4
    chin = chin_row(av, f, kind, top, face_top, bot); body_top = chin + 1
    if state == 'cycle':
        hem = cut_lower(f, body_top, bot, props, 0.7); bot = hem + 2
    hx0, hx1 = head_box(av, f, kind, top, face_top)
    out = start_out(av, f, kind, top, face_top, body_top, hands=False, hx0=hx0, hx1=hx1, hair=slot['hair'], back=slot['hair'])
    ol = av['line_slot']
    hcx = (hx0 + hx1) // 2
    by = face_top - 3                                                                  # brim sits well above the eyes
    for x in range(hcx - 5, hcx + 6): put(out, x, by, ol)
    for x in range(hcx - 4, hcx + 5): put(out, x, by, slot['cap'])
    for x in range(hcx - 5, hcx + 6): put(out, x, by + 1, ol) if out[by + 1][x] == 0 else None
    for yy in range(by - 5, by):
        for x in range(hcx - 3, hcx + 4):
            if yy < 0: continue
            out[yy][x] = ol if (x in (hcx - 3, hcx + 3) or yy == by - 5) else (slot['cap_hi'] if x == hcx - 2 else slot['cap_lo'] if x == hcx + 2 else slot['cap'])
    for x in range(hcx - 2, hcx + 3):
        if by - 1 >= 0: out[by - 1][x] = slot['belt']
    foot = sorted({x for x in range(32) if f[bot][x] or f[bot - 1][x]})
    cxb = (min(foot) + max(foot)) // 2 if foot else 16
    ry0, ry1 = body_top - 1, bot - 1
    if state in ('surf', 'hm', 'save', 'gear', 'apricorn', 'water'): ry1 = min(31, bot + 1)       # sitting and crouching poses: the snowball sits a little lower
    cb = hcx if kind in (2, 3) else cxb
    for y in range(ry0, ry1 + 1):
        t = (y - ry0) / max(1, ry1 - ry0)
        hw = 3.6 + 4.8 * (1 - (2 * t - 1) ** 2) ** 0.5 * (0.85 if kind in (2, 3) else 1.0)
        for x in range(32):
            if abs(x - cxb) <= hw:
                edge = abs(x - cxb) > hw - 1
                tt = (x - (cxb - hw)) / max(1.0, 2 * hw)
                if out[y][x] == KEEP: continue
                out[y][x] = ol if (edge or y in (ry0, ry1)) else (slot['trim'] if tt < 0.72 else slot['trim_lo'])
    # buttons: three in front, one on the visible edge in the side views
    if kind == 1:
        for k in range(3): put(out, cxb, ry0 + 4 + k * 2, ol, (slot['trim'], slot['trim_lo']))
    elif kind in (2, 3):
        bx = cxb + (-3 if kind == 2 else 3)
        put(out, bx, ry0 + 5, ol, (slot['trim'], slot['trim_lo'])); put(out, bx, ry0 + 8, ol, (slot['trim'], slot['trim_lo']))
    sw = (0, 1, 0, -1)[ph]
    sy = ry0 + 1
    for x in range(cxb - 6, cxb + 7):
        if 0 <= x < 32:
            if out[sy][x] not in (0, ol, KEEP): out[sy][x] = slot['belt']
            if out[sy + 1][x] not in (0, ol, KEEP) and abs(x - cxb) < 6: out[sy + 1][x] = slot['gold']
    back = {0: cxb + 3, 1: cxb + 3, 2: cxb + 5, 3: cxb - 6}[kind]                         # tail hangs behind in the side views
    for k in range(4):
        xx = back + (sw if k >= 2 else 0)
        yy = sy + 2 + k
        for dx in (0, 1):
            if 0 <= xx + dx < 32 and 0 <= yy < 32: out[yy][xx + dx] = slot['belt'] if k % 2 == 0 else slot['gold']
        if 0 <= xx + 2 < 32 and 0 <= yy < 32 and out[yy][xx + 2] == 0: out[yy][xx + 2] = ol
    if kind == 0:                                                                       # knot at the back of the neck
        for dx in (-1, 0, 1):
            put(out, cxb + dx, sy - 0, slot['gold'], (slot['belt'], slot['gold'], ol)); put(out, cxb + dx, sy + 1, slot['belt'], (slot['belt'], slot['gold'], ol, slot['trim'], slot['trim_lo']))
    for x in range(32):
        if f[bot][x]: out[bot][x] = slot['boot']
        if f[bot - 1][x] and out[bot - 1][x] in (0, ol): out[bot - 1][x] = slot['boot']
    put_props(av, out, slot, props)
    return tidy(out)

def build_all(D, only=None):
    res = {}
    for who, av in AV.items():
        refcols, _ = load(D, av['walk'])
        for style in OUTFITS: res[(style, who)] = []
        for sname, em, lm in STATES:
            if only and sname not in only: continue
            mid = em if who == 'ethan' else lm
            cols, fr = load(D, mid)
            rmap = role_map(cols, refcols)
            rfr = {n: [[(rmap[v] if rmap[v] >= 0 else 100 + v) if v else 0 for v in row] for row in fr[n]] for n in fr}
            ink = [k for k in range(16) if rmap[k] == av['line_role']][0]; av['line_slot'] = ink; CUR_OL[0] = ink
            hair = ([k for k in range(16) if rmap[k] == av['hair_role']] + [k for k in range(16) if rmap[k] in av['hair']] + [ink])[0]
            ess_idx = {k for k in range(1, 16) if rmap[k] in av['ess'] or (sname == 'cycle' and rmap[k] in av['bike'])}   # the bike keeps its grey frame and wheels
            use = {}
            for n in fr:
                for row in rfr[n]:
                    for v in row:
                        if v >= 100: use[v] = use.get(v, 0) + 1
            S = set(ess_idx); kp = set()
            for v, c in sorted(use.items(), key=lambda t: -t[1]):
                if len(S) + 1 < 11 and c >= 8: S.add(v - 100); kp.add(v)
            av['S'] = kp
            dropped = sorted(set(use) - kp)
            if dropped: print('  %s %s: prop colours left to repaint: %s' % (who, sname, [(v - 100, use[v]) for v in dropped]))
            def draw_all(style, slot):
                frames = {}; canon = {}
                for n in sorted(fr):
                    key = tuple(tuple(r) for r in fr[n])
                    if key in canon: frames[n] = frames[canon[key]]; continue
                    canon[key] = n
                    f = rfr[n]
                    top = [y for y in range(32) if any(f[y])][0]
                    kind = kind_of(av, f, top)
                    frames[n] = draw_snow(av, f, n, slot, kind, sname) if style == 'snow' else draw_suit(av, f, n, slot, kind, style, sname)
                return frames
            for style, oc in OUTFITS.items():
                pal, slot = build_palette(av, cols, rmap, oc, S, ink, hair)
                frames = draw_all(style, slot)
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
    res = build_all(D, os.environ.get('XO_ONLY', '').split(',') if os.environ.get('XO_ONLY') else None)
    def head_holes(frames):
        """enclosed clear pixels in the head rows (the ground would show through the trainer); same rule as tools/xmas_outfit_check.py"""
        worst = 0
        for n, fo in frames.items():
            px = [v for row in fo for v in row]
            out = set(); st = [k for k in range(1024) if px[k] == 0 and (k % 32 in (0, 31) or k // 32 in (0, 31))]
            while st:
                k = st.pop()
                if k in out: continue
                out.add(k); st += [m for m, ok in ((k - 1, k % 32), (k + 1, k % 32 < 31), (k - 32, k > 31), (k + 32, k < 992)) if ok and px[m] == 0 and m not in out]
            ys = [k // 32 for k in range(1024) if px[k]]; lim = min(ys) + (max(ys) - min(ys)) * 0.6
            worst = max(worst, sum(1 for k in range(1024) if px[k] == 0 and k not in out and k // 32 <= lim))
        return worst
    for key in list(res):
        keep = []
        for it in res[key]:
            h = head_holes(it[5])
            if h >= 2: print('  left STOCK (head holes %d px): %s_%s_%s' % (h, key[0], key[1], it[0]))
            else: keep.append(it)
        res[key] = keep
    if prev: preview(res, prev, 1); preview(res, prev, 6)
    def emit(res):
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
    emit(res)
    import subprocess
    chk = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'xmas_outfit_check.py')
    r = subprocess.run([sys.executable, chk, outh], capture_output=True, text=True)
    failed = {l.split()[0] for l in r.stdout.splitlines() if '<-' in l}
    if failed:
        print('tools/xmas_outfit_check.py rejects these states, so they get NO entry and stay stock:')
        for nm in sorted(failed): print('   ', nm)
        for key in list(res): res[key] = [it for it in res[key] if '%s_%s_%s' % (key[0], key[1], it[0]) not in failed]
        emit(res)
    print('wrote', outh, os.path.getsize(outh), 'bytes')

if __name__ == "__main__": main()
