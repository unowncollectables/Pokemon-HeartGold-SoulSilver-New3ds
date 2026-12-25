#!/usr/bin/env python3
"""Original art for the "Christmas 2026" summary background and the small tree badge. Everything is drawn here (no game pixels are read).
usage: make_summary.py preview.png [width height tree_x]
scene(w, h, tree_x) can draw any size, because the place it goes to on the summary screen is not fixed yet. Every colour is a DS colour (5 bits per
channel) and the scene stays under 64 of them. The tree stands off-centre; the middle of the room is quiet so a Pokemon in front of it stays readable."""
import math, os, runpy, sys, tempfile
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__))
def tree():
    old = sys.argv
    with tempfile.NamedTemporaryFile(suffix='.h') as t:
        sys.argv = ['make_tree.py', t.name]
        try: return runpy.run_path(os.path.join(here, 'make_tree.py'))
        finally: sys.argv = old
def ds(c): return tuple((v >> 3) << 3 | v >> 5 for v in c)
INK = (26, 20, 48)
WALL = [(34, 34, 82), (40, 42, 94), (48, 52, 106)]                       # deep indigo
PANEL = [(20, 58, 58), (28, 76, 68), (44, 98, 80), (70, 128, 96)]        # forest green wainscot
CREAM = [(150, 126, 100), (206, 184, 146), (246, 232, 196)]
GOLD = [(156, 98, 26), (226, 166, 48), (255, 224, 120)]
FLOOR = [(70, 40, 44), (98, 58, 50), (124, 78, 58)]
RUG = [(110, 24, 36), (150, 34, 46), (190, 56, 58)]
NIGHT = [(16, 24, 66), (26, 42, 92), (44, 68, 122)]
SNOW = [(164, 194, 226), (214, 230, 246), (255, 255, 255)]
BULB = [(214, 48, 44), (240, 180, 50), (60, 160, 92), (72, 136, 220)]
BAUBLE = [((110, 24, 36), (214, 48, 44), (255, 170, 150)), ((156, 98, 26), (240, 180, 50), (255, 240, 180)), ((30, 60, 130), (72, 136, 220), (190, 220, 255)),
          ((84, 40, 110), (150, 84, 190), (220, 180, 240)), ((130, 130, 150), (228, 226, 232), (255, 255, 255))]
def scene(W, H, tx):
    im = Image.new('RGB', (W, H)); P = im.load()
    def put(x, y, c):
        if 0 <= x < W and 0 <= y < H: P[x, y] = ds(c)
    def box(x0, y0, x1, y1, c):
        for y in range(y0, y1):
            for x in range(x0, x1): put(x, y, c)
    floor = H * 4 // 5; rail = floor - max(18, H // 6)
    # wall: three quiet indigo bands with a small diamond pattern one step apart
    for y in range(rail):
        for x in range(W):
            b = 0 if y < rail // 3 else 1 if y < rail * 2 // 3 else 2
            if (y in (rail // 3 - 2, rail * 2 // 3 - 2)) and x % 2: b += 1       # dithered seam
            if (x % 16, y % 16) in ((8, 7), (7, 8), (8, 8), (9, 8), (8, 9)): b = max(0, b - 1) if b else 1
            put(x, y, WALL[min(2, b)])
    # wainscot
    box(0, rail, W, rail + 1, INK); box(0, rail + 1, W, rail + 3, CREAM[2]); box(0, rail + 3, W, rail + 4, CREAM[0]); box(0, rail + 4, W, floor, PANEL[1])
    for x0 in range(4, W, 28):
        x1 = min(W - 4, x0 + 22); a, b = rail + 8, floor - 5
        if x1 - x0 < 8: continue
        for x in range(x0, x1): put(x, a, PANEL[0]); put(x, b, PANEL[2])
        for y in range(a, b + 1): put(x0, y, PANEL[0]); put(x1, y, PANEL[2])
    box(0, floor - 2, W, floor - 1, PANEL[3]); box(0, floor - 1, W, floor, INK)
    # floor boards
    for y in range(floor, H):
        r = (y - floor) // 7
        for x in range(W): put(x, y, FLOOR[0] if (y - floor) % 7 == 6 or ((x + r * 37) % 58 == 0) else FLOOR[2] if (y - floor) % 7 == 0 else FLOOR[1])
    # window: snow outside. Kept on the side away from the tree
    left = tx > W // 2; ww, wh = min(64, W // 4), min(66, rail - 26); wx = 14 if left else W - 14 - ww; wy = 18
    box(wx - 5, wy - 5, wx + ww + 5, wy + wh + 5, INK); box(wx - 4, wy - 4, wx + ww + 4, wy + wh + 4, CREAM[1]); box(wx - 4, wy - 4, wx + ww + 4, wy - 3, CREAM[2]); box(wx - 1, wy - 1, wx + ww + 1, wy + wh + 1, CREAM[0])
    for y in range(wh):
        for x in range(ww):
            c = NIGHT[min(2, y * 3 // wh)]
            hill = wh - 12 - 5 * math.sin((x + 6) / ww * math.pi)
            if y > hill: c = SNOW[1] if y < hill + 2 else SNOW[0]
            put(wx + x, wy + y, c)
    for k, (fx, fh) in enumerate(((ww // 5, 15), (ww // 5 + 9, 11), (ww * 4 // 5, 18))):       # small firs on the hill
        base = wh - 12
        for i in range(fh):
            for x in range(-(i % 5 + i // 4), i % 5 + i // 4 + 1): put(wx + fx + x, wy + base - fh + i, PANEL[0] if x > 0 else PANEL[1])
    for i in range(ww * wh // 90):
        h = (i + 1) * 2654435761 & 0xFFFFFFFF; put(wx + (h >> 20) % ww, wy + (h >> 8) % (wh - 8), SNOW[2] if i % 3 else SNOW[0])
    box(wx + ww // 2 - 1, wy, wx + ww // 2 + 1, wy + wh, CREAM[1]); box(wx, wy + wh // 2 - 1, wx + ww, wy + wh // 2 + 1, CREAM[1])
    for x in range(-7, ww + 7):                                                     # sill with snow
        put(wx + x, wy + wh + 4, INK); put(wx + x, wy + wh + 8, INK)
        for y in range(5, 8): put(wx + x, wy + wh + y, CREAM[2 if y == 5 else 1])
    for qx in (0, ww // 2 + 1):
        for x in range(ww // 2 - 1):
            for qy in (wh // 2 - 1, wh):
                t = 3 - abs(x - ww // 4) // 4
                for y in range(max(1, min(2, t))): put(wx + qx + x, wy + qy - 1 - y, SNOW[2 if y else 1])
    # fairy lights along the top, each with a one-step glow on the wall
    n = max(3, W // 64); prev = None
    for x in range(W):
        u = (x % (W / n)) / (W / n); y = int(3 + 9 * (1 - (2 * u - 1) ** 2))
        put(x, y, PANEL[0]); put(x, y + 1, INK)
        if x % 13 == 6:
            c = BULB[x // 13 % 4]
            for dx, dy in ((0, 2), (-1, 3), (0, 3), (1, 3), (-1, 4), (0, 4), (1, 4), (0, 5)): put(x + dx, y + dy, c)
            put(x - 1, y + 3, CREAM[2])
    # oval rug: the Pokemon stands here
    rx, ry = W * (0.40 if left else 0.60), (floor + H) / 2 + 1; rw, rh = W * 0.27, (H - floor) * 0.40
    for y in range(floor + 1, H):
        for x in range(W):
            d = ((x - rx) / rw) ** 2 + ((y - ry) / rh) ** 2
            if d <= 1: put(x, y, INK if d > 0.95 else GOLD[1] if d > 0.84 else RUG[0] if d > 0.74 else RUG[1])
    # tree, fully dressed
    t = tree(); tw, th = t['W'], t['H']; ox, oy = tx - tw // 2, floor + (H - floor) // 2 - th
    for x in range(-24, 25):
        for y in range(-3, 4):
            if (x / 24) ** 2 + (y / 3.5) ** 2 <= 1: put(tx + x, oy + th - 1 + y, FLOOR[0])
    for y in range(th):
        for x in range(tw):
            c = t['px'][y][x]
            if c: put(ox + x, oy + y, INK if c == 1 else t['PAL'][c])
    for (x, y), c in t['gar'].items(): put(ox + x, oy + y, t['PAL'][c])
    for x, y, c in t['SLOT']:
        a, b, hi = BAUBLE[c]
        for dy in range(-2, 3):
            for dx in range(-2, 3):
                if dx * dx + dy * dy <= 5: put(ox + x + dx, oy + y + dy, a if dx + dy > 1 else b)
        put(ox + x - 1, oy + y - 1, hi)
    star = ['....y....', '....y....', '...yYy...', 'yyyYYYyyy', '.yYYYYYy.', '..yYYYy..', '..yYyYy..', '.yy...yy.']
    for y, r in enumerate(star):
        for x, c in enumerate(r):
            if c != '.': put(tx - 4 + x, oy + 1 + y, GOLD[1] if c == 'y' else GOLD[2])
    # presents beside the pot
    def gift(x, y, w, h, body, rib):
        box(x, y - h, x + w, y, INK); box(x + 1, y - h + 1, x + w - 1, y - 1, body[1]); box(x + w * 2 // 3, y - h + 1, x + w - 1, y - 1, body[0]); box(x + 1, y - h + 1, x + w - 1, y - h + 3, body[2])
        m = x + w // 2; box(m - 1, y - h + 1, m + 1, y - 1, rib)
        for dx, dy in ((-4, -2), (-3, -3), (-2, -3), (-1, -1), (-3, -1), (-2, -1), (3, -2), (2, -3), (1, -3), (0, -1), (2, -1), (1, -1)): put(m + dx, y - h + dy, rib)
    g = oy + th + 2
    gift(tx - 40, g, 17, 13, (BAUBLE[2][0], BAUBLE[2][1], BAUBLE[2][2]), CREAM[2]); gift(tx + 21, g, 19, 11, (RUG[0], BULB[0], (240, 110, 96)), GOLD[2]); gift(tx + 17, g + 6, 12, 9, (CREAM[0], CREAM[1], CREAM[2]), BULB[0])
    return im
BADGE = ['.....y.....', '....yYy....', '.....K.....', '....KgK....', '...KgGgK...', '..KwgGrgK..', '...KgGgK...', '..KggGGgK..', '.KgrgGGwgK.', '.KKKKtKKKK.', '....KtK....']
BPAL = {'y': GOLD[1], 'Y': GOLD[2], 'K': (16, 44, 44), 'g': (62, 150, 84), 'G': (28, 104, 66), 'w': SNOW[2], 'r': BULB[0], 't': (124, 78, 58)}
def badge():
    im = Image.new('RGBA', (11, 11), (0, 0, 0, 0))
    for y, r in enumerate(BADGE):
        for x, c in enumerate(r):
            if c != '.': im.putpixel((x, y), ds(BPAL[c]) + (255,))
    return im
if __name__ == '__main__':
    W, H = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (256, 192)
    im = scene(W, H, int(sys.argv[4]) if len(sys.argv) > 4 else W * 3 // 4)
    n = len(im.getcolors(4096)); assert n <= 64, n
    print('scene %dx%d, %d colours' % (W, H, n)); im.resize((W * 4, H * 4), 0).save(sys.argv[1])
