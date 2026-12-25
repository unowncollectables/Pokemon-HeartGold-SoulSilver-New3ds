#!/usr/bin/env python3
"""Check of the outfit frames in soulsilver3ds/platform/ss3ds_xmas_outfits.h, without the ROM.
usage: xmas_outfit_check.py [header] [sheet.png]
A hole = clear pixels (index 0) enclosed by the sprite: the ground shows through the trainer there, usually a stock pixel (eye, fringe, hair) that was dropped
instead of kept. Exit code 1 if a frame has a hole of 2 or more pixels in the head rows (the first 60 percent of the figure). Body gaps are only listed,
because a gap between an arm and the coat can be right. sheet.png: every frame, holes in magenta, KEEP pixels in one flat skin tone (stock pixels are not known here)."""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
src = open(sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', 'soulsilver3ds', 'platform', 'ss3ds_xmas_outfits.h')).read()
arr = {m.group(1): [int(v, 0) for v in re.findall(r'0x[0-9A-Fa-f]+|\d+', m.group(2))] for m in re.finditer(r'(kXoP(?:al|ix)_\w+)\[\d*\] = \{(.*?)\};', src, re.S)}
bad = 0; rows = []
for mid, pal, pix, nfr in re.findall(r'\{ \d+, (\d+), (kXoPal_\w+), (kXoPix_\w+), (\d+) \}', src):
    name, r, i = pix[7:], arr[pix], 0; frames = []; head = body = 0; worst = []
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
        frames.append((px, set(holes)))
    if worst: bad += 1
    print('%-22s %2s frames  head holes %3d px  body gaps %3d px%s' % (name, nfr, head, body, '  <- frames ' + ','.join(map(str, worst)) if worst else ''))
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
print('%d of %d sprites have holes in the head' % (bad, len(rows))); sys.exit(1 if bad else 0)
