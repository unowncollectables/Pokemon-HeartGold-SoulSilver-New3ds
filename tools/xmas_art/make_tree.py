#!/usr/bin/env python3
"""Original Christmas tree art for the Pokegear tree page. Everything is drawn here from scratch (no game pixels are read).
usage: make_tree.py [out header] [preview.png]
Writes soulsilver3ds/platform/ss3ds_xmas_art.h: one indexed picture of the bare tree, a garland mask layer, the bauble slots."""
import math, os, sys
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__))
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', '..', 'soulsilver3ds', 'platform', 'ss3ds_xmas_art.h')
W, H, CX = 88, 124, 44
PAL = [(0, 0, 0), (10, 38, 34), (16, 66, 48), (24, 94, 58), (40, 124, 66), (76, 158, 78), (134, 194, 98),   # 0 clear, 1 outline, 2-6 greens
       (164, 194, 226), (214, 230, 246), (255, 255, 255),                                                  # 7-9 snow
       (64, 36, 28), (104, 62, 40), (146, 94, 58),                                                         # 10-12 trunk
       (110, 24, 36), (168, 36, 46), (214, 66, 62),                                                        # 13-15 pot
       (156, 98, 26), (226, 166, 48), (255, 224, 120)]                                                     # 16-18 gold
px = [[0] * W for _ in range(H)]
def put(x, y, c):
    if 0 <= x < W and 0 <= y < H: px[y][x] = c
# apex y, bottom y, half width, number of scallops
TIERS = [(88 - 28, 106, 41, 7), (44, 86, 35, 6), (29, 67, 28, 5), (17, 49, 21, 4), (8, 31, 13, 3)]
def bottom(t, x):
    a, b, w, n = TIERS[t]
    u = (x - CX) / w
    if abs(u) > 1: return -1
    # boughs droop in scallops; the outer ones hang a little higher, like a real skirt of branches
    return b - 5.0 * u * u + 3.2 * abs(math.sin((u + 1) * n * math.pi / 2)) - 1.5
def halfw(t, y):
    a, b, w, n = TIERS[t]
    k = (y - a) / (b - 4 - a)
    return -1 if k < 0 else min(w, 1.0 + (w - 1.0) * (k ** 0.92))
# trunk and pot first
for y in range(100, 113):
    for x in range(CX - 5, CX + 5):
        put(x, y, 10 if x in (CX - 5, CX + 4) else 12 if x < CX - 1 else 11)
for y in range(110, 123):
    r = 15 - (y - 110) // 4
    for x in range(CX - r, CX + r):
        e = x in (CX - r, CX + r - 1) or y == 122
        put(x, y, 1 if e else 15 if x < CX - r // 2 else 14 if x < CX + r // 2 else 13)
for x in range(CX - 17, CX + 17):
    for y in range(109, 113): put(x, y, 1 if x in (CX - 17, CX + 16) or y in (109, 112) else 18 if x < CX - 6 else 17 if x < CX + 7 else 16)
owner = [[-1] * W for _ in range(H)]
for t in range(len(TIERS)):
    for y in range(H):
        hw = halfw(t, y)
        if hw < 0: continue
        for x in range(W):
            if abs(x - CX + 0.5) <= hw and y <= bottom(t, x): owner[y][x] = t
for y in range(H):
    for x in range(W):
        t = owner[y][x]
        if t < 0: continue
        a, b, w, n = TIERS[t]
        u = (x - CX) / max(1, halfw(t, y)); d = bottom(t, x) - y            # d = distance above this tier's hem
        v = 3.55 - 1.15 * u - d * 0.045                                      # light from the upper left, darker up inside the tier
        up = next((k for k in range(1, 9) if y - k >= 0 and owner[y - k][x] not in (t, -1)), 0)
        if up: v -= (9 - up) * 0.24                                          # shade cast by the tier above
        s = (x * 2 + (y if u < 0 else -y) * 3) % 11                          # needle strokes that fan outwards
        if s in (0, 1): v += 0.75
        elif s == 5: v -= 0.7
        c = max(2, min(6, int(round(v))))
        put(x, y, c)
# snow resting on the hems, thicker on the lit side, never a full stripe
for t in range(len(TIERS)):
    a, b, w, n = TIERS[t]
    for x in range(W):
        ys = [y for y in range(H) if owner[y][x] == t]
        if not ys: continue
        y = ys[-1]; u = (x - CX) / w; ph = abs(math.sin((u + 1) * n * math.pi / 2))
        if y < bottom(t, x) - 2: continue
        th = 3 if ph > 0.72 else 2 if ph > 0.42 else 0
        if u > 0.45 and th: th -= 1
        for k in range(th): put(x, y - k, 7 if k == 0 else 8 if (k == 1 and u > -0.2) else 9)
# outline
snap = [r[:] for r in px]
for y in range(H):
    for x in range(W):
        if snap[y][x] == 0 or owner[y][x] < 0: continue
        if any(not (0 <= x + dx < W and 0 <= y + dy < H) or snap[y + dy][x + dx] == 0 for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
            if snap[y][x] < 7: put(x, y, 1)
# garland: one sagging gold strand per tier, two shades, kept as its own layer
gar = {}
for t, (yy, w, sag) in enumerate([(92, 33, 7), (72, 28, 6), (54, 22, 5), (38, 15, 4)]):
    for x in range(CX - w, CX + w):
        u = (x - CX) / w; y = int(round(yy + sag * (1 - u * u) - 4 * u))
        if owner[min(H - 1, y)][x] >= 0 and owner[y + 1][x] >= 0:
            k = (x + t) % 4
            gar[(x, y)] = 18 if k < 2 else 17
            gar[(x, y + 1)] = 17 if k < 2 else 16
# bauble slots, bottom to top so the tree fills up from its skirt; 24 places, 5 colours
SLOT = [(20, 100, 0), (66, 98, 1), (43, 104, 2), (32, 93, 3), (55, 92, 0), (11, 97, 4), (74, 94, 3), (24, 80, 1), (62, 78, 2), (43, 85, 0),
        (16, 78, 2), (68, 77, 0), (35, 73, 4), (53, 71, 3), (28, 61, 0), (59, 59, 1), (43, 65, 2), (21, 60, 3), (63, 58, 4), (36, 47, 1),
        (51, 45, 0), (29, 44, 2), (43, 53, 3), (43, 32, 4)]
bad = [(x, y) for x, y, c in SLOT if min(owner[y][x], owner[y][x - 3], owner[y][x + 3]) < 0]
assert not bad, bad
with open(out, 'w') as f:
    f.write('/* generated by tools/xmas_art/make_tree.py: original art, drawn by that script. Do not edit by hand. */\n#pragma once\n#include <stdint.h>\n')
    f.write('enum { kXtW = %d, kXtH = %d, kXtStarX = %d, kXtStarY = 8, kXtSlots = %d };\n' % (W, H, CX, len(SLOT)))
    f.write('static const uint32_t kXtPal[%d] = { %s };\n' % (len(PAL), ', '.join('0x%02X%02X%02Xu' % (b, g, r) for r, g, b in PAL)))
    f.write('/* rows of (run length, palette index) pairs, 0 length ends a row */\nstatic const uint8_t kXtRle[] = {\n')
    n = 0
    for r in px:
        o = []; x = 0
        while x < W:
            k = x
            while k < W and r[k] == r[x]: k += 1
            o += [k - x, r[x]]; x = k
        o.append(0); n += len(o); f.write('  ' + ', '.join(map(str, o)) + ',\n')
    f.write('};\nstatic const uint8_t kXtGar[][3] = { %s };\n' % ', '.join('{%d,%d,%d}' % (x, y, c) for (x, y), c in sorted(gar.items(), key=lambda q: (q[0][0], q[0][1]))))
    f.write('static const uint8_t kXtSlot[kXtSlots][3] = { %s };\n' % ', '.join('{%d,%d,%d}' % s for s in SLOT))
print('tree %dx%d, %d RLE bytes, %d garland pixels, %d slots' % (W, H, n, len(gar), len(SLOT)))
if len(sys.argv) > 2:
    im = Image.new('RGB', (W, H), (60, 84, 130))
    for y in range(H):
        for x in range(W):
            if px[y][x]: im.putpixel((x, y), PAL[px[y][x]])
    im.resize((W * 6, H * 6), 0).save(sys.argv[2])
