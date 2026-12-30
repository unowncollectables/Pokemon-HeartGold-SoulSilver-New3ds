#!/usr/bin/env python3
"""All the art of Easter (EV_EASTER) and Halloween (EV_HALLOWEEN), and the example to copy for the next event. Everything is drawn here, no game pixels are read.
usage: make_seasons.py [preview.png]
Writes, per event (eas, hal):
  tools/xmas_art/<ev>_ornament.inc   the thing to find, 32x32, 3 palettes      tools/xmas_art/<ev>_deco.inc   the two Goldenrod decorations as rectangles
  soulsilver3ds/platform/ss3ds_<ev>_art.h   the panel page as layers (XtPic, ss3ds_xmas_ui.h), the summary background and badge
Page layers, each a picture of 88x124: 0 behind everything once all are found, 1 the picture itself, 2 from a quarter on, 3 from half on, 4 from three quarters
on, 5 in front of everything once all are found. Found things fill the slots between 3 and 4."""
import math, os, random, sys
from PIL import Image, ImageDraw
sys.dont_write_bytecode = True
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, here)
from make_valentine import ds, b555, lib, rle, plat
W, H = 88, 124
BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
def pick(ramp, v, x, y, d=0.0):                            # v 0..1 along a dark to light ramp, d = how much ordered dither
    v = v * len(ramp) - 0.5 + d * (BAYER[y & 3][x & 3] / 15 - 0.5); return ramp[max(0, min(len(ramp) - 1, int(round(v))))]
class Pic:                                                  # a transparent canvas with the few shapes needed
    def __init__(s, w=W, h=H): s.w, s.h = w, h; s.p = {}
    def put(s, x, y, c):
        if 0 <= x < s.w and 0 <= y < s.h:
            if c is None: s.p.pop((x, y), None)
            else: s.p[x, y] = ds(c)
    def box(s, x0, y0, x1, y1, c):
        for y in range(y0, y1):
            for x in range(x0, x1): s.put(x, y, c)
    def shape(s, box, f, ramp, ink=None, d=0.0):            # f(x, y) = None outside, else brightness 0..1
        x0, y0, x1, y1 = map(int, box); own = {(x, y): f(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}; own = {k: v for k, v in own.items() if v is not None}
        for (x, y), v in own.items():
            edge = ink and any((x + i, y + j) not in own for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))); s.put(x, y, ink if edge else pick(ramp, v, x, y, d))
        return own
    def ball(s, cx, cy, rx, ry, ramp, ink=None, d=0.0, egg=0.0):
        def f(x, y):
            v = (y - cy) / ry; w = rx * (1 + egg * v); u = (x - cx) / w if w > 0 else 9
            return None if u * u + v * v > 1 else 0.62 - 0.36 * (u * 0.8 + v) + 0.12 * (1 - u * u - v * v)
        return s.shape((cx - rx * 1.3 - 1, cy - ry - 1, cx + rx * 1.3 + 1, cy + ry + 1), f, ramp, ink, d)
    def art(s, x0, y0, rows, pal):
        for j, r in enumerate(rows):
            for i, ch in enumerate(r):
                if ch != '.' and ch != ' ': s.put(x0 + i, y0 + j, pal[ch])
    def line(s, pts, w0, w1, ramp, ink):                    # a tapering branch, lit from the upper left
        own = {}
        n = 60 * (len(pts) - 1)
        for k in range(n + 1):
            t = k / n * (len(pts) - 1); i = min(int(t), len(pts) - 2); u = t - i; (ax, ay), (bx, by) = pts[i], pts[i + 1]; cx, cy = ax + (bx - ax) * u, ay + (by - ay) * u; r = (w0 + (w1 - w0) * k / n) / 2
            for y in range(int(cy - r - 1), int(cy + r + 2)):
                for x in range(int(cx - r - 1), int(cx + r + 2)):
                    if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + 0.3: own[x, y] = 0.5 - 0.45 * ((x - cx) + (y - cy) * 0.5) / max(r, 1)
        return own
    def paint(s, own, ramp, ink):
        for (x, y), v in own.items(): s.put(x, y, ink if any((x + i, y + j) not in own for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))) else pick(ramp, v, x, y))

# ---- shared little things ---------------------------------------------------------------------------------------------------------------
GRASS = [(30, 84, 52), (52, 124, 62), (92, 166, 76), (150, 206, 100)]; WICK = [(92, 52, 32), (140, 86, 46), (186, 126, 66), (226, 176, 104), (250, 218, 156)]; WINK = (58, 32, 30)
PINK = [(176, 60, 110), (232, 110, 156), (250, 168, 196), (255, 220, 232)]; BLUE = [(44, 96, 172), (84, 152, 220), (140, 200, 246), (212, 238, 255)]
YEL = [(196, 124, 28), (240, 180, 52), (255, 220, 100), (255, 246, 184)]; VIO = [(96, 60, 160), (140, 100, 208), (184, 148, 238), (228, 208, 255)]; MINT = [(32, 128, 100), (72, 180, 140), (132, 220, 178), (208, 248, 226)]
WHITE = [(176, 170, 192), (222, 218, 230), (248, 246, 250), (255, 255, 255)]; ORG = [(148, 52, 16), (206, 86, 20), (240, 128, 32), (255, 176, 72)]; BARK = [(38, 24, 44), (60, 38, 60), (88, 58, 80), (122, 86, 104)]; NINK = (20, 12, 28)
STONE = [(68, 72, 96), (104, 110, 134), (146, 152, 170), (188, 194, 206)]; GLOW = [(240, 160, 40), (255, 220, 96), (255, 250, 200)]

# ---- the things to find: 32x32, 13 colours each: 1 outline, 2-5 dark to light, 6 shine, 7-9 band or face, 10-11 extra, 12 / 13 ground glow ---------
def egg_pix():
    g = [[0] * 32 for _ in range(32)]; cx, cy, rx, ry = 15.5, 18.5, 6.8, 8.6
    def w(y): v = (y - cy) / ry; return -1 if abs(v) > 1 else rx * math.sqrt(1 - v * v) * (1 + 0.16 * v)
    for y in range(32):
        for x in range(32):
            if w(y) >= 2 and abs(x - cx) <= w(y):
                e = (x - cx) * 0.8 + (y - cy); g[y][x] = 5 if e < -7 else 4 if e < 0.5 else 3 if e < 6.5 else 2
    body = [r[:] for r in g]
    for x in range(32):                                     # a zigzag band between two dotted rows
        z = 17 + abs((x - 8) % 4 - 2)
        for y in range(32):
            if not body[y][x]: continue
            dark = body[y][x] < 4
            if y in (z, z + 1): g[y][x] = 7 if dark else 8 if y == z + 1 else 9
            if y in (14, 23) and x % 3 == (0 if y == 14 else 1): g[y][x] = 10 if dark else 11
    for x, y in ((12, 12), (13, 11), (12, 13), (13, 12)): g[y][x] = 6
    return ring(g)
def pumpkin_pix():
    g = [[0] * 32 for _ in range(32)]; cx, cy = 15.5, 20.5
    for y in range(32):
        for x in range(32):
            u, v = (x - cx) / 8.4, (y - cy) / 6.6
            if u * u + v * v * (1.0 if v > 0 else 1.1) <= 1 and abs(v) < 0.96:
                e = u * 0.7 + v; rib = abs(abs(x - cx) - 3.4) < 0.7 or abs(abs(x - cx) - 6.6) < 0.6; k = 5 if e < -0.75 else 4 if e < 0.1 else 3 if e < 0.8 else 2; g[y][x] = max(2, k - 1) if rib else k
    face = ['..98....89..', '.988....889.', '.8888..8888.', '............', '.....88.....', '8..........8', '98.988889.89', '.988.88.889.', '...888888...']
    for j, r in enumerate(face):
        for i, c in enumerate(r):
            if c != '.' and g[16 + j][10 + i]: g[16 + j][10 + i] = int(c)
    for x, y, c in ((15, 13, 10), (16, 13, 10), (15, 12, 11), (16, 12, 10), (16, 11, 11), (17, 11, 10), (17, 10, 11), (18, 10, 10), (14, 13, 11), (17, 13, 10)): g[y][x] = c
    g[16][11] = 6; g[15][12] = 6
    return ring(g)
def ring(g):                                                # outline, and the pale glow on the ground
    s = [r[:] for r in g]
    for y in range(32):
        for x in range(32):
            if s[y][x] == 0 and any(0 <= x + a < 32 and 0 <= y + b < 32 and s[y + b][x + a] for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))): g[y][x] = 1
    for x in range(8, 24):
        for y, c, a in ((28, 12, 7.8), (29, 12, 6.6), (30, 13, 5.2)):
            if abs(x - 15.5) <= a and g[y][x] == 0: g[y][x] = c
        for y, k in ((27, 7.6),):
            if k - 1.6 < abs(x - 15.5) <= k and g[y][x] == 0: g[y][x] = 12
    return g
def ramp4(r): return {i + 2: c for i, c in enumerate(r)}
EGGV = {'pink': {1: (96, 28, 64), **ramp4(PINK), 6: (255, 255, 255), 7: YEL[1], 8: YEL[2], 9: YEL[3], 10: PINK[0], 11: WHITE[3]},
        'blue': {1: (24, 48, 104), **ramp4(BLUE), 6: (255, 255, 255), 7: WHITE[1], 8: WHITE[2], 9: WHITE[3], 10: BLUE[0], 11: PINK[2]},
        'gold': {1: (104, 60, 16), **ramp4(YEL), 6: (255, 255, 255), 7: MINT[0], 8: MINT[1], 9: MINT[2], 10: ORG[1], 11: PINK[1]}}
PUMV = {'orange': {1: (72, 24, 16), **ramp4(ORG), 6: (255, 236, 190), 8: GLOW[1], 9: GLOW[0], 10: GRASS[0], 11: GRASS[2]},
        'ghost': {1: (52, 48, 76), **ramp4([(136, 132, 168), (184, 182, 208), (222, 222, 238), (248, 248, 255)]), 6: (255, 255, 255), 8: (120, 236, 250), 9: (40, 150, 210), 10: GRASS[0], 11: GRASS[2]},
        'violet': {1: (36, 16, 60), **ramp4([(72, 36, 116), (108, 60, 160), (146, 92, 200), (190, 144, 236)]), 6: (240, 224, 255), 8: (176, 255, 120), 9: (84, 190, 60), 10: GRASS[0], 11: GRASS[2]}}
def pickup(pre, name, pix, var, glow):
    with open(os.path.join(here, pre + '_ornament.inc'), 'w') as f:
        f.write('/* generated by tools/xmas_art/make_seasons.py: original art. 32x32, 4bpp linear (low nibble = left pixel), index 0 clear. */\nstatic const u8 k%sOrnPix[512] = {\n' % name)
        for r in pix: f.write('  ' + ','.join('0x%02X' % (r[x] | r[x + 1] << 4) for x in range(0, 32, 2)) + ',\n')
        f.write('};\nstatic const u16 k%sOrnPal[3][16] = { /* %s */\n' % (name, ', '.join(var)))
        ims = []
        for v in var.values():
            p = {**v, 12: glow[0], 13: glow[1]}; f.write('  {' + ','.join('0x%04X' % (b555(p[i]) if i in p else 0) for i in range(16)) + '},\n')
            im = Image.new('RGB', (32, 32), (120, 184, 104)); ims.append(im)
            for y in range(32):
                for x in range(32):
                    if pix[y][x]: im.putpixel((x, y), ds(p[pix[y][x]]))
        f.write('};\n')
    return ims

# ---- Goldenrod: 0 = beside the store door, 32x48; 1 = one tile of the string above it, 32x12. Every rectangle costs two triangles: stay near 100 ---------
def outline(g, c=1):
    s = [r[:] for r in g]
    for y in range(len(g)):
        for x in range(32):
            if s[y][x] == 0 and any(0 <= x + a < 32 and 0 <= y + b < len(g) and s[y + b][x + a] for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))): g[y][x] = c
def boxer(g):
    def box(x0, y0, x1, y1, c):
        for y in range(max(0, y0), min(len(g), y1)):
            for x in range(max(0, x0), min(32, x1)): g[y][x] = c
    return box
def egg_stand():                                            # one big painted egg in a flower box
    g = [[0] * 32 for _ in range(48)]; box = boxer(g)
    for y in range(2, 38):
        yy = (y // 2) * 2 + 1; v = (yy - 21) / 18.5; w = round(11.6 * math.sqrt(max(0, 1 - v * v)) * (1 + 0.14 * v))
        if w > 1: box(16 - w, y, 16 + w, y + 1, 3); box(16 + w - max(2, w // 3), y, 16 + w, y + 1, 2)
    e = [r[:] for r in g]
    for y0, y1, c in ((12, 18, 5), (26, 31, 5)):            # painted bands
        for y in range(y0, y1):
            for x in range(32):
                if e[y][x]: g[y][x] = c
    for x in range(7, 24, 5): box(x, 13, x + 3, 17, 4)
    for x in range(6, 25, 6): box(x, 27, x + 3, 30, 8)
    box(9, 6, 13, 9, 5); box(9, 21, 12, 24, 4); box(18, 20, 21, 23, 4)
    box(3, 37, 29, 47, 7); box(3, 41, 29, 43, 10)
    outline(g)
    for x in range(3, 29, 4): box(x, 35, x + 2, 39, 6)
    for x, c in ((3, 9), (11, 4), (19, 9), (26, 4)): box(x, 34, x + 3, 37, c)
    return g
def pumpkin_stand():                                        # a grinning pumpkin with a witch's hat on a bale of straw
    g = [[0] * 32 for _ in range(48)]; box = boxer(g)
    box(2, 35, 30, 47, 8); box(2, 43, 30, 47, 11); box(8, 35, 10, 47, 7); box(22, 35, 24, 47, 7)
    for y in range(15, 36):
        yy = (y // 2) * 2 + 1; v = (yy - 25.5) / 11; w = round(14 * math.sqrt(max(0, 1 - v * v)))
        if w > 1: box(16 - w, y, 16 + w, y + 1, 3); box(16 + w - max(2, w // 4), y, 16 + w, y + 1, 2); box(16 - w + 2, y, 16 - w + 2 + w // 4, y + 1, 4)
    outline(g)
    for x in (7, 19): box(x + 2, 20, x + 4, 22, 9); box(x + 1, 22, x + 5, 24, 9); box(x, 24, x + 6, 25, 9)
    box(8, 28, 24, 30, 9); box(10, 30, 22, 32, 9); box(12, 28, 14, 30, 2); box(18, 28, 20, 30, 2); box(15, 30, 17, 32, 2)
    for k, (a, b) in enumerate(((15, 19), (14, 19), (13, 19), (12, 20), (11, 21), (10, 22))): box(a, 1 + 2 * k, b, 3 + 2 * k, 13)
    box(18, 1, 22, 3, 13); box(10, 11, 22, 14, 10); box(4, 14, 28, 17, 13); box(14, 11, 18, 14, 9)
    return g
def strings(P):
    g = [[0] * 32 for _ in range(12)]
    for x in range(32): g[2 if x < 4 or x >= 28 else 3 if x < 9 or x >= 23 else 4][x] = 15
    for x0, y0, rows, m in P:
        for y, r in enumerate(rows):
            for x, ch in enumerate(r):
                if ch != '.': g[y0 + y][x0 + x] = m[ch]
    return g
EGGS = ['.##.', '####', 'oooo', '####', '.##.']; BAT = ['#..#..#', '##.#.##', '#######', '.#####.', '#..#..#']; PUM = ['..g..', '.###.', '#o#o#', '#####', '.###.']
DECO = {
 'eas': (egg_stand, strings([(3, 3, EGGS, {'#': 3, 'o': 5}), (14, 5, EGGS, {'#': 9, 'o': 4}), (25, 4, EGGS, {'#': 8, 'o': 5})]),
         {1: (84, 36, 72), 15: (52, 84, 56), 2: (208, 96, 144), 3: (248, 148, 184), 4: (255, 216, 92), 5: (255, 250, 244), 6: (76, 160, 76), 7: (150, 94, 52), 8: (110, 176, 236), 9: (172, 128, 228), 10: (210, 150, 86)}, {1: 0, 15: 0, 3: 1, 7: 1, 2: 2, 5: 2, 6: 2, 10: 2}),
 'hal': (pumpkin_stand, strings([(2, 3, BAT, {'#': 13}), (14, 5, PUM, {'#': 3, 'o': 9, 'g': 12}), (23, 3, BAT, {'#': 13})]),
         {1: (44, 20, 36), 15: (40, 28, 48), 2: (188, 80, 24), 3: (236, 124, 36), 4: (255, 168, 72), 7: (168, 48, 40), 8: (228, 184, 92), 9: (255, 232, 112), 10: (150, 70, 190), 11: (184, 136, 60), 12: (80, 150, 70), 13: (56, 40, 84)}, {1: 0, 15: 0, 3: 1, 8: 1, 2: 2, 4: 2, 7: 2, 11: 2, 13: 2}) }
def deco(pre, name):
    f0, st, pal, layer = DECO[pre]; ns = lib('make_deco.py'); L = ns['rects'].__globals__['LAYER']; L.clear(); L.update(layer); P = [f0(), st]; R = [ns['rects'](p) for p in P]
    with open(os.path.join(here, pre + '_deco.inc'), 'w') as f:
        f.write('/* generated by tools/xmas_art/make_seasons.py: original art. {x, y, w, h, colour (RGB555), layer}, y down, 32 pixels = one tile. */\n')
        f.write('static const unsigned char k%sDecoH[2] = { 48, 12 };\nstatic const unsigned short k%sDecoN[2] = { %d, %d };\n' % (name, name, len(R[0]), len(R[1])))
        f.write('static const unsigned short k%sDecoRect[%d][6] = {\n' % (name, sum(map(len, R))))
        for r in R:
            for x, y, w, h, c, l in r: f.write('  {%d,%d,%d,%d,0x%04X,%d},\n' % (x, y, w, h, b555(pal[c]), l))
        f.write('};\n')
    print('%s decorations: %d + %d rectangles' % (pre, len(R[0]), len(R[1]))); ims = []
    for p in P:
        im = Image.new('RGB', (32, len(p)), (206, 190, 160)); ims.append(im)
        for y, r in enumerate(p):
            for x, c in enumerate(r):
                if c: im.putpixel((x, y), ds(pal[c]))
    return ims

# ---- the panel pages ----------------------------------------------------------------------------------------------------------------------
def flower(p, x, y, c, m=GLOW[1]):
    for i, j in ((0, -1), (-1, 0), (1, 0), (0, 1)): p.put(x + i, y + j, c)
    p.put(x, y, m)
def easter_page():
    L = [Pic() for _ in range(6)]; b = L[1]; cx = 43.5; top, bot = 80, 119
    def arch(x, y):                                         # the handle: a plaited band
        d = math.hypot((x - cx) / 33.0, (y - 78) / 58.0)
        return None if y > 82 or not 0.915 <= d <= 1.045 else (0.8 if ((x * 2 + y * 3) // 5) % 2 else 0.35) - (d - 0.98) * 3
    b.shape((4, 14, 84, 84), arch, WICK, WINK)
    def nest(x, y):                                         # paper grass
        e = 56 + 14 * ((x - cx) / 36) ** 2 + (x * 7 % 5) * 0.8 - (2 if x % 3 == 0 else 0)
        return None if y < e or abs(x - cx) > 36 or y > 86 else 0.55 + 0.35 * math.sin(x * 1.9 + y * 0.8) - (y - 60) * 0.008
    b.shape((6, 48, 81, 86), nest, GRASS, (22, 62, 42))
    def body(x, y):                                         # woven: rows of 5, posts of 7, taking turns
        w = 38 - 9 * ((y - top) / (bot - top)) ** 1.3
        if abs(x - cx) > w: return None
        r, c = (y - top) // 5, int(x - cx + 70) // 7; e = (y - top) % 5; q = int(x - cx + 70) % 7; over = (r + c) % 2; v = 0.62 - 0.34 * abs(x - cx - -8) / 38
        return max(0.02, v + (0.22 if over and e < 2 else 0.05 if over else -0.12) - (0.3 if e == 4 or q == 6 else 0))
    b.shape((4, top, 83, bot), body, WICK, WINK)
    b.shape((2, top - 3, 85, top + 4), lambda x, y: None if abs(x - cx) > 40 - (abs(y - top) == 3) * 2 else 0.95 - (y - top + 3) * 0.1 - (0.3 if (x + y) % 6 == 0 else 0), WICK, WINK)
    slots = []
    for y, xs in ((58, (24, 34, 44, 54, 64)), (65, (18, 28, 38, 49, 59, 69)), (72, (13, 23, 33, 43, 54, 64, 74))):
        for k, x in enumerate(xs): slots.append((x, y + (1 if k in (0, len(xs) - 1) else 0), (k * 2 + y) % 3))
    for x, y, _ in slots:                                   # empty places: hollows in the grass
        for i in range(-3, 4):
            for j in range(-3, 4):
                if (i / 3.4) ** 2 + (j / 3.2) ** 2 <= 1 and (x + i, y + j) in b.p and y + j < 77: b.put(x + i, y + j, GRASS[0] if j < 1 else GRASS[1])
    q = L[2]                                                # a quarter: blossoms along the handle
    for k, a in enumerate((198, 216, 234, 252, 288, 306, 324, 342)):
        t = math.radians(a); flower(q, int(round(cx + 32.4 * math.cos(t))), int(round(78 + 56.5 * math.sin(t))), (PINK[2], WHITE[3], BLUE[2])[k % 3])
    h = L[3]                                                # half: a bow on top of the handle and a ribbon round the basket
    for x in range(8, 80):
        for y in range(98, 103):
            if (x, y) in b.p and abs(x - cx) < 38 - 9 * ((y - top) / (bot - top)) ** 1.3 - 1: h.put(x, y, PINK[0] if y == 102 else PINK[2] if y == 98 else PINK[1])
    BOW = ['.111.......111.', '1ddc1.....1cdd1', '1dcdc1...1cdcd1', '1ccddc111cddcc1', '1cccccbdbccccc1', '.1bbcbbbbbcbb1.', '..11bcb1bcb11..', '...1cc1.1cc1...', '..1cc1...1cc1..', '..1cb1...1bc1..', '..111.....111..']
    bp = {'1': (96, 24, 64), 'b': PINK[0], 'c': PINK[1], 'd': PINK[3]}; h.art(36, 14, BOW, bp); h.art(36, 95, BOW, bp)
    t = L[4]                                                # three quarters: two chicks in front
    CH = ['....111.....', '...1ddd1....', '..1ddddd1...', '..1d1dd1d1..', '.1odddddd1..', '..1ddddddd1.', '.1dcdddddcd1', '.1ccdddddcc1', '..1ccdddcc1.', '...1ccccc1..', '....1o11o1..', '...oo..oo...']
    cp = {'1': (116, 68, 20), 'c': YEL[1], 'd': YEL[2], 'o': ORG[2]}; t.art(1, 110, CH, cp); t.art(75, 111, [r[::-1] for r in CH], cp)
    f = L[0]                                                # complete: the rabbit looks out from behind the eggs
    for s in (-1, 1):
        f.shape((20, 18, 68, 48), lambda x, y: None if ((x - cx - s * (7.5 + (40 - y) * 0.12)) / 4.6) ** 2 + ((y - 33) / 13.5) ** 2 > 1 else 0.75 - 0.2 * s, WHITE, (92, 80, 112))
        f.shape((20, 18, 68, 48), lambda x, y: None if ((x - cx - s * (7.5 + (40 - y) * 0.12)) / 1.9) ** 2 + ((y - 34) / 9.5) ** 2 > 1 else 0.6, PINK[1:])
    f.ball(cx, 52, 15.5, 12.5, WHITE, (92, 80, 112))
    for s in (-1, 1):
        ex = int(cx + s * 6.5 + (0.5 if s > 0 else 0)); f.box(ex - 1, 47, ex + 1, 51, (52, 36, 64)); f.put(ex - 1, 47, WHITE[3]); f.box(ex + s * 4 - 1, 53, ex + s * 4 + 2, 55, PINK[2])
    f.box(42, 52, 46, 54, PINK[1]); f.put(43, 54, PINK[0]); f.put(44, 54, PINK[0]); f.put(42, 55, (92, 80, 112)); f.put(45, 55, (92, 80, 112))
    g = ['..000..', '.03320.', '0333220', '0h3h2h0', 'h2h2h1h', '0222110', '0221110', '.01110.', '..000..']
    G = [((84, 28, 60), PINK[0], PINK[1], PINK[2], YEL[3]), ((28, 48, 104), BLUE[0], BLUE[1], BLUE[2], WHITE[3]), ((104, 60, 16), YEL[0], YEL[1], YEL[2], MINT[1])]
    return L, slots, g, G
def halloween_page():
    L = [Pic() for _ in range(6)]; b = L[1]; own = {}
    B = [([(45, 124), (43, 104), (46, 86), (42, 66), (44, 50)], 17, 7), ([(44, 72), (30, 60), (22, 44), (10, 38)], 7, 1.6), ([(45, 66), (58, 54), (64, 38), (77, 30)], 7, 1.6), ([(44, 52), (38, 38), (40, 22), (33, 12)], 6, 1.4), ([(44, 50), (52, 34), (50, 20), (58, 9)], 5, 1.3),
         ([(26, 52), (13, 58), (5, 54)], 3.6, 1.3), ([(61, 47), (74, 52), (83, 46)], 3.6, 1.3), ([(24, 46), (22, 32), (14, 24)], 3, 1.2), ([(64, 40), (62, 26), (69, 18)], 3, 1.2), ([(45, 88), (60, 80), (72, 78)], 5, 1.4), ([(43, 92), (28, 84), (16, 82)], 5, 1.4),
         ([(40, 116), (28, 121), (18, 123)], 7, 2), ([(49, 116), (62, 121), (72, 123)], 7, 2), ([(39, 30), (30, 26)], 2.4, 1), ([(51, 27), (60, 26)], 2, 1)]
    for pts, w0, w1 in B:
        for k, v in b.line(pts, w0, w1, BARK, NINK).items(): own[k] = max(v, own.get(k, 0)) if w0 < 8 else v
    b.paint({k: v for k, v in own.items() if k[1] < H}, BARK, NINK)
    for x, y in ((41, 96), (42, 97), (48, 104), (47, 105), (42, 78), (46, 74), (43, 110)): b.put(x, y, BARK[0]); b.put(x + 1, y, BARK[3])
    b.ball(45, 97, 3.4, 4.4, [NINK], NINK)                  # an owl hole
    hang = [(11, 39), (24, 47), (6, 55), (15, 25), (33, 13), (57, 10), (70, 19), (76, 31), (82, 47), (63, 41), (70, 79), (18, 83), (44, 34)]
    slots = []
    for k, (x, y) in enumerate(hang):
        for j in range(1, 4): b.put(x, y + j, (150, 120, 96))
        slots.append((x, y + 8, k % 3)); 
        for i, j in ((-2, 5), (-3, 6), (-3, 7), (-3, 8), (-3, 9), (-2, 10), (-1, 11), (0, 11), (1, 11), (2, 10), (3, 9), (3, 8), (3, 7), (3, 6), (2, 5), (0, 4), (-1, 5), (1, 5)): b.p.setdefault((x + i, y + j), ds((74, 54, 100)))
    q = L[2]                                                # a quarter: eyes in the owl hole and little lights in the air
    for x in (43, 46): q.box(x, 95, x + 2, 97, GLOW[1]); q.put(x + 1, 96, NINK)
    for x, y in ((3, 72), (30, 74), (58, 68), (80, 66), (27, 100), (64, 98), (6, 98), (82, 92)): q.put(x, y, GLOW[2]); q.put(x + 1, y, GLOW[0]); q.put(x, y + 1, GLOW[0])
    h = L[3]                                                # half: a friendly ghost
    GH = ['....11111....', '..11wwwww11..', '.1wwwwwwwww1.', '.1ww1www1ww1.', '1www1www1www1', '1wwwwwwwwwww1', '1wrwww1wwwrw1', '1wwwwwwwwwww1', '.1wwwwwwwwww1', '.1wwwwwwwwwv1', '..1wwwwwwwvv1', '...1vwwvwwv1.', '....11v11v1..', '......1..1...']
    h.art(72, 92, GH, {'1': (92, 88, 140), 'w': WHITE[3], 'v': (200, 200, 236), 'r': PINK[2]})
    t = L[4]                                                # three quarters: a gravestone and a cauldron
    t.shape((3, 100, 22, 123), lambda x, y: None if abs(x - 12) > 8 or y < 108 and math.hypot(x - 12, y - 108) > 8 else 0.85 - (x - 4) / 20 - (0.3 if (x * 5 + y * 3) % 17 == 0 else 0), STONE, NINK)
    t.art(8, 106, ['..#..', '..#..', '#####', '..#..', '..#..', '..#..'], {'#': STONE[0]})
    for x in range(1, 24, 3): t.put(x, 122, GRASS[2]); t.put(x, 123, GRASS[1]); t.put(x + 1, 123, GRASS[1])
    t.ball(76, 115, 9, 7.5, [(28, 24, 40), (44, 40, 60), (68, 64, 90), (104, 100, 130)], NINK); t.box(68, 107, 85, 110, (44, 40, 60)); t.box(69, 107, 84, 108, (150, 240, 110)); t.box(67, 109, 86, 110, NINK)
    for x, y in ((71, 105), (75, 103), (80, 105), (77, 100), (72, 101)): t.put(x, y, (190, 255, 140)); t.put(x + 1, y, (110, 210, 80)); t.put(x, y + 1, (110, 210, 80))
    f = L[0]; MOON = [(214, 176, 96), (240, 212, 128), (252, 236, 172), (255, 250, 214)]
    f.ball(44, 45, 33, 33, MOON, None, 0.6)
    for x, y, r in ((28, 36, 4), (58, 58, 5), (52, 24, 3), (34, 62, 3), (64, 40, 3)): f.ball(x, y, r, r * 0.9, MOON[:2])
    a = L[5]; BT = ['1....1.1....1', '11..11111..11', '1111111111111', '.11111111111.', '..1.11111.1..', '.....111.....', '......1......']
    for x, y in ((2, 4), (70, 3), (37, 1)): a.art(x, y, BT, {'1': (150, 112, 200)}); a.put(x + 5, y + 2, GLOW[1]); a.put(x + 7, y + 2, GLOW[1])
    g = ['...s...', '..000..', '.03320.', '03h2h10', '0322210', '0hhhh10', '.02210.', '..000..']
    G = [((84, 28, 16), ORG[0], ORG[2], ORG[3], GLOW[1]), ((60, 56, 88), (150, 146, 184), (222, 222, 238), (250, 250, 255), (60, 170, 224)), ((44, 20, 72), (96, 52, 146), (146, 92, 200), (190, 144, 236), (190, 255, 130))]
    return L, slots, g, G
def write_page(f, up, name, page):
    L, slots, g, G = page; pal = sorted({c for p in L for c in p.p.values()}); ix = {c: i + 1 for i, c in enumerate(pal)}; assert len(pal) < 256
    u32 = lambda c: '0x%02X%02X%02Xu' % ds(c)[::-1]
    f.write('#ifdef SS3DS_%s_PAGE /* the panel page: see XtPic in ss3ds_xmas_ui.h */\nstatic const uint32_t k%sPal[%d] = { 0, %s };\n' % (up, name, len(pal) + 1, ', '.join(u32(c) for c in pal)))
    for i, p in enumerate(L): f.write('static const uint8_t k%sL%d[] = {\n' % (name, i) + (rle([[ix.get(p.p.get((x, y)), 0) for x in range(W)] for y in range(H)]) if p.p else '  0\n') + '};\n')
    f.write('static const uint8_t k%sSlot[%d][3] = { %s };\n' % (name, len(slots), ', '.join('{%d,%d,%d}' % s for s in slots)))
    f.write('static const char *const k%sGlyph[%d] = { %s };\nstatic const uint32_t k%sGPal[3][5] = { %s };\n' % (name, len(g), ', '.join('"%s"' % r for r in g), name, ', '.join('{ %s }' % ', '.join(map(u32, v)) for v in G)))
    f.write('static const XtPic k%sPic = { %d, %d, k%sPal, { %s }, k%sSlot, %d, k%sGlyph, %d, k%sGPal };\n#endif\n' % (name, W, H, name, ', '.join(('k%sL%d' % (name, i)) if p.p else '0' for i, p in enumerate(L)), name, len(slots), name, len(g), name))
    print('%s page: %d colours, %d places' % (name, len(pal), len(slots)))
def page_image(page, n, bg):
    L, slots, g, G = page; N = len(slots); im = Image.new('RGB', (W, H), bg)
    def lay(i):
        for (x, y), c in L[i].p.items(): im.putpixel((x, y), c)
    if n == N: lay(0)
    lay(1)
    if 4 * n >= N: lay(2)
    if 2 * n >= N: lay(3)
    for x, y, c in slots[:n]:
        for j, r in enumerate(g):
            for i, ch in enumerate(r):
                if ch != '.': im.putpixel((x - 3 + i, y - len(g) // 2 + j), ds((92, 130, 60) if ch == 's' else G[c][4] if ch == 'h' else G[c][int(ch)]))
    if 4 * n >= 3 * N: lay(4)
    if n == N: lay(5)
    return im

# ---- the summary screen: the box behind the Pokemon (66x100, at most 40 colours), and the badge -------------------------------------------------
def spring():
    p = Pic(66, 100); SKY = [(112, 180, 236), (150, 206, 246), (192, 228, 252), (232, 246, 255)]
    for y in range(100):
        for x in range(66): p.put(x, y, pick(SKY, y / 74, x, y, 0.9))
    for x, y, r in ((12, 14, 5), (19, 12, 7), (27, 15, 5), (50, 26, 4), (56, 24, 6), (63, 27, 5)): p.ball(x, y, r + 1, r * 0.62, WHITE[1:])
    for f, ramp in ((lambda x: 62 - 7 * math.sin((x + 8) / 34), [(96, 168, 120), (126, 192, 132)]), (lambda x: 70 + 5 * math.sin((x - 6) / 17), GRASS[1:3]), (lambda x: 80 + 2 * math.sin(x / 9), GRASS[2:])):
        for x in range(66):
            e = f(x)
            for y in range(int(e), 100): p.put(x, y, pick(ramp, 0.9 - (y - e) / 26, x, y, 0.9))
    for x in range(0, 66, 11): p.box(x + 3, 70, x + 6, 84, WHITE[2]); p.put(x + 4, 69, WHITE[2]); p.box(x + 5, 71, x + 6, 84, WHITE[0])      # a white fence
    p.box(0, 73, 66, 75, WHITE[2]); p.box(0, 79, 66, 81, WHITE[2]); p.box(0, 75, 66, 76, WHITE[0]); p.box(0, 81, 66, 82, WHITE[0])
    trunk = p.line([(66, 84), (60, 66), (58, 48), (50, 38)], 8, 3, WICK, WINK); p.paint(trunk, WICK[:3], WINK)                               # a blossom tree on the right
    for x, y, r in ((52, 34, 9), (62, 28, 10), (46, 42, 6), (60, 44, 8), (54, 24, 7)): p.ball(x, y, r, r * 0.85, PINK[1:], None, 0.9)
    for x, y in ((40, 58), (34, 66), (46, 60), (28, 50), (20, 70)): p.put(x, y, PINK[2]); p.put(x + 1, y, PINK[3])
    for x, y, r in ((9, 88, PINK), (20, 92, BLUE), (31, 90, YEL)):                                                                        # eggs in the grass
        o = p.ball(x, y, 4.6, 5.8, r[1:], (84, 48, 72), 0, 0.16)
        for (i, j) in o:
            if j == y and (i - x) % 2 == 0 and abs(i - x) < 4: p.put(i, j, WHITE[3])
    for x in range(1, 64, 4): p.put(x, 96 + x % 3, GRASS[1]); p.put(x + 1, 95 + x % 3, GRASS[1])
    for x, y, c in ((44, 90, PINK[2]), (52, 94, WHITE[3]), (59, 89, YEL[2]), (3, 97, WHITE[3]), (38, 97, PINK[2])): flower(p, x, y, c)
    return p
def night():
    p = Pic(66, 100); SKY = [(24, 16, 52), (44, 26, 80), (78, 40, 108), (132, 62, 120), (206, 104, 84)]; MOON = [(236, 206, 124), (250, 232, 168), (255, 250, 214)]
    for y in range(100):
        for x in range(66): p.put(x, y, pick(SKY, y / 84, x, y, 0.9))
    for x, y in ((6, 8), (17, 20), (60, 9), (52, 30), (10, 36), (30, 6), (62, 46), (4, 52)): p.put(x, y, MOON[2])
    p.ball(20, 24, 14, 14, MOON, None, 0.5); p.ball(15, 20, 3, 3, MOON[:1]); p.ball(25, 30, 4, 3, MOON[:1])
    C = (30, 18, 50)                                        # a castle on the hill
    for x in range(66):
        for y in range(int(72 - 10 * math.exp(-((x - 48) / 13) ** 2)), 100): p.put(x, y, C)
    p.box(41, 46, 56, 66, C); p.box(38, 42, 43, 66, C); p.box(54, 38, 60, 66, C)
    for x0, y0, w in ((40, 42, 4), (57, 38, 5), (48, 46, 6)):
        for k in range(w * 2): p.box(x0 - (w * 2 - k) // 2, y0 - k - 1, x0 + (w * 2 - k) // 2 + 1, y0 - k, C)
    for x, y in ((40, 50), (56, 46), (56, 54), (47, 54), (50, 54)): p.box(x, y, x + 2, y + 3, GLOW[0]); p.put(x, y, GLOW[1])
    BT = ['1...1...1', '11.111.11', '111111111', '.1.111.1.', '....1....']
    for x, y in ((26, 12), (8, 40), (34, 34)): p.art(x, y, BT, {'1': C})
    for x in range(66):
        e = 80 + 2 * math.sin(x / 8)
        for y in range(int(e), 100): p.put(x, y, pick([(28, 40, 48), (44, 66, 58), (66, 94, 66)], 0.95 - (y - e) / 18, x, y, 0.9))
    for x in range(1, 66, 9): p.box(x, 72 + x % 4, x + 3, 88, BARK[1]); p.put(x + 1, 71 + x % 4, BARK[1]); p.box(x, 72 + x % 4, x + 1, 88, BARK[2])      # a crooked fence
    for x in range(66): p.put(x, 77 + (x // 9) % 2, BARK[2]); p.put(x, 78 + (x // 9) % 2, BARK[1])
    for x, y, r in ((12, 90, 9), (28, 94, 6), (55, 91, 8)):                                                                               # jack-o'-lanterns
        p.ball(x, y, r, r * 0.8, ORG, (60, 22, 20))
        for s in (-1, 1): p.box(int(x + s * r * 0.42) - 1, y - 2, int(x + s * r * 0.42) + 1, y, GLOW[1])
        p.box(int(x - r * 0.5), y + 2, int(x + r * 0.5) + 1, y + 4, GLOW[1]); p.put(x, y + 2, ORG[1]); p.box(x, int(y - r * 0.8) - 2, x + 2, int(y - r * 0.8) + 1, GRASS[1])
    return p
EB = ['...........', '....KKK....', '...KssrK...', '..KsrrrrK..', '..KyyyyyK..', '.KrwrwrwrK.', '.KrrrrrrdK.', '.KyyyyyydK.', '..KrrrddK..', '...KKKKK...', '...........']
HB = ['.....G.....', '....GG.....', '..KKKGKKK..', '.KsrdrdrrK.', 'KsrrrrrrrdK', 'KryrrrrryrK', 'KyyyrrryyyK', 'KrrrrrrrrdK', 'KryyryryyrK', '.KryyyyyrK.', '..KKKKKKK..']
def write_sum(f, up, name, pic, badge, bp):
    n = {}
    for c in pic.p.values(): n[c] = n.get(c, 0) + 1
    while len(n) > 40:                                      # merge the rarest colour into its nearest neighbour
        a = min(n, key=n.get); b = min((c for c in n if c != a), key=lambda c: sum((i - j) ** 2 for i, j in zip(a, c))); n[b] += n.pop(a); pic.p = {k: b if v == a else v for k, v in pic.p.items()}
    pal = sorted(n, key=n.get, reverse=True); ix = {c: i for i, c in enumerate(pal)}
    f.write('#ifdef SS3DS_%s_SUM /* the summary screen, same format and size as ss3ds_xmas_sum.h (palette padded to its 40 colours) */\nstatic const uint16_t k%sSumPal[40] = { %s };\n' % (up, name, ', '.join('0x%04X' % b555(c) for c in pal)))
    f.write('static const uint8_t k%sSumRle[] = {\n' % name + rle([[ix[pic.p[x, y]] for x in range(66)] for y in range(100)]) + '};\nstatic const uint16_t k%sBadge[11 * 11] = {\n' % name)
    for r in badge: assert len(r) == 11; f.write('  ' + ', '.join('0x8000' if c == '.' else '0x%04X' % b555(bp[c]) for c in r) + ',\n')
    f.write('};\n#endif\n'); print('%s summary: %d colours' % (name, len(pal)))
    im = Image.new('RGB', (66, 100))
    for k, c in pic.p.items(): im.putpixel(k, c)
    for y, r in enumerate(badge):
        for x, c in enumerate(r):
            if c != '.': im.putpixel((52 + x, 86 + y), ds(bp[c]))
    return im

EV = {'eas': ('Eas', egg_pix, EGGV, ((226, 255, 210), (168, 216, 140)), easter_page, spring, EB, {'K': (84, 28, 60), 's': PINK[3], 'r': PINK[1], 'd': PINK[0], 'y': YEL[2], 'w': WHITE[3]}, (150, 206, 246)),
      'hal': ('Hal', pumpkin_pix, PUMV, ((255, 226, 140), (232, 164, 72)), halloween_page, night, HB, {'K': (72, 24, 16), 's': ORG[3], 'r': ORG[2], 'd': ORG[1], 'y': GLOW[1], 'G': GRASS[2]}, (54, 32, 92))}
if __name__ == '__main__':
    o = Image.new('RGB', (1560, 1300), (60, 60, 70)); oy = 10
    for pre, (name, pix, var, glow, page, summ, badge, bp, bg) in EV.items():
        a = pickup(pre, name, pix(), var, glow); b = deco(pre, name); pg = page()
        with open(os.path.join(plat, 'ss3ds_%s_art.h' % pre), 'w') as f:
            f.write('/* generated by tools/xmas_art/make_seasons.py: original art, drawn by that script. Do not edit by hand. */\n/* no #pragma once: render3ds.cpp includes this file twice, once per section */\n#include <stdint.h>\n')
            write_page(f, pre.upper(), name, pg); s = write_sum(f, pre.upper(), name, summ(), badge, bp)
        x = 10
        for im in a: o.paste(im.resize((160, 160), 0), (x, oy)); x += 170
        o.paste(b[0].resize((192, 288), 0), (10, oy + 180)); o.paste(b[1].resize((192, 72), 0), (10, oy + 480)); o.paste(b[1].resize((192, 72), 0), (202, oy + 480))
        N = len(pg[1])
        for k, n in enumerate((0, (N + 1) // 2, N)): o.paste(page_image(pg, n, bg).resize((264, 372), 0), (530 + k * 270, oy))
        o.paste(s.resize((198, 300), 0), (1345, oy)); oy += 640
    if len(sys.argv) > 1: o.save(sys.argv[1])
