#!/usr/bin/env python3
"""Stand-in 6x11 font (Pillow's built-in bitmap font) for tools/xmas_ui_preview.cpp. Never used in the game."""
import sys
from PIL import Image, ImageDraw, ImageFont
f = ImageFont.load_default_imagefont() if hasattr(ImageFont, 'load_default_imagefont') else ImageFont.load_default()
with open(sys.argv[1], 'w') as o:
    o.write('static const unsigned char kXtFont[96][11] = {\n')
    for c in range(32, 128):
        im = Image.new('1', (6, 11)); ImageDraw.Draw(im).text((0, 0), chr(c) if c < 127 else ' ', font=f, fill=1)
        o.write('  {' + ','.join(str(sum((im.getpixel((x, y)) != 0) << (5 - x) for x in range(6))) for y in range(11)) + '},\n')
    o.write('};\n')
