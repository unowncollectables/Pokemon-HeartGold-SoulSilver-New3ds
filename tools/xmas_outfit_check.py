#!/usr/bin/env python3
"""Check of the outfit frames in soulsilver3ds/platform/ss3ds_xmas_outfits.h, without the ROM.
usage: xmas_outfit_check.py [header] [sheet.png]
A hole = clear pixels (index 0) enclosed by the sprite: the ground shows through the trainer there, usually a stock pixel (eye, fringe, hair) that was dropped
instead of kept. Exit code 1 if a frame has a hole of 2 or more pixels in the head rows (the first 60 percent of the figure). Body gaps are only listed,
because a gap between an arm and the coat can be right.
Also fails when an outfit lost the colours that make it that outfit (NEED, average pixels per frame), or when more than half of the body rows (65 percent with a bike, a surf mount or a rod) are still KEEP
(the stock clothes show through as speckles). A state that cannot be drawn well should have no entry at all: it then stays stock. sheet.png: every frame, holes in magenta, KEEP pixels in one flat skin tone (stock pixels are not known here)."""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
src = open(sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', 'soulsilver3ds', 'platform', 'ss3ds_xmas_outfits.h')).read()
arr = {m.group(1): [int(v, 0) for v in re.findall(r'0x[0-9A-Fa-f]+|\d+', m.group(2))] for m in re.finditer(r'(kXoP(?:al|ix)_\w+)\[\d*\] = \{(.*?)\};', src, re.S)}
def hue(c):
    r, g, b = (c >> s & 31 for s in (0, 5, 10))
    if min(r, g, b) >= 24: return 'white'
    if r >= 24 and g >= 18 and b <= 14: return 'gold'
    if r >= 16 and g <= 12 and b <= 12: return 'red'
    if r >= 18 and b >= 10 and r > g + 5: return 'pink'
    if g >= 12 and g > r + 3 and g > b + 3: return 'green'
    return 'other'
NEED = {'santa': {'red': 60, 'white': 12, 'gold': 0.1}, 'elf': {'green': 60, 'red': 8, 'gold': 1.5}, 'snow': {'white': 25, 'red': 25},
        'sweet': {'pink': 12}, 'royal': {'red': 8, 'gold': 5}, 'cupid': {'white': 20, 'gold': 8},
        'devil': {'red': 20}}
bad = 0; rows = []
for mid, pal, pix, nfr in re.findall(r'\{ \d+, (\d+), (kXoPal_\w+), (kXoPix_\w+), (\d+) \}', src):
    name, r, i = pix[7:], arr[pix], 0; frames = []; head = body = 0; worst = []; have = {}; kept = figure = 0
    for f in range(int(nfr)):
        px = []
        while len(px) < 1024: px += [r[i + 1]] * r[i]; i += 2
        assert len(px) == 1024, (name, f + 1)
        out, st = set(), [k for k in range(1024) if px[k] == 0 and (k % 32 in (0, 31) or k // 32 in (0, 31))]
        while st:
            k = st.pop()
            if k in out: continue
            out.add(k); st += [n for n, ok in ((k - 1, k % 32), (k + 1, k % 32 < 31), (k - 32, k > 31), (k + 32, k < 992)) if ok and px[n] == 0 and n not in out]
        holes = [k for k in range(1024) if px[k] == 0 and k not in out]; ys = [k // 32 for k in range(1024) if px[k]]
        lim = min(ys) + (max(ys) - min(ys)) * 0.6; h = sum(k // 32 <= lim for k in holes); head += h; body += len(holes) - h
        if h >= 2: worst.append(f + 1)
        for v in px:
            if 0 < v < 16: c = hue(arr[pal][v]); have[c] = have.get(c, 0) + 1
        low = [v for k, v in enumerate(px) if v and k // 32 > lim]; figure += len(low); kept += sum(v == 16 for v in low)
        frames.append((px, set(holes)))
    # Santa's buckle is out of view on the bike and from behind
    miss = [c for c, n in NEED.get(name.split('_')[0], {}).items() if have.get(c, 0) < n * int(nfr) and not (name.startswith('santa') and c == 'gold' and name.endswith(('_cycle', '_heal')))]; share = 100 * kept // max(1, figure)
    if worst or miss or share > (65 if name.endswith(('_cycle', '_surf', '_fish')) else 50): bad += 1
    if os.environ.get('XO_COUNTS'): print(name, {k: round(v / int(nfr), 1) for k, v in have.items()})
    print('%-22s %2s frames  head holes %3d px  body gaps %3d px  body KEEP %2d%%%s%s' % (name, nfr, head, body, share, '  <- too little ' + ', '.join(miss) if miss else '', '  <- frames ' + ','.join(map(str, worst)) if worst else ''))
    rows.append((arr[pal], frames))
if len(sys.argv) > 2:
    from PIL import Image
    im = Image.new('RGB', (34 * max(len(f) for _, f in rows), 34 * len(rows)), (120, 160, 110))
    for y, (pal, frames) in enumerate(rows):
        for x, (px, holes) in enumerate(frames):
            for k, v in enumerate(px):
                c = (255, 0, 255) if k in holes else (235, 190, 160) if v == 16 else tuple((pal[v] >> s & 31) * 255 // 31 for s in (0, 5, 10)) if v else None
                if c: im.putpixel((x * 34 + 1 + k % 32, y * 34 + 1 + k // 32), c)
    im.resize((im.width * 3, im.height * 3), 0).save(sys.argv[2])
print('%d of %d sprites fail' % (bad, len(rows))); sys.exit(1 if bad else 0)
