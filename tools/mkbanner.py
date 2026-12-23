#!/usr/bin/env python3
# Multivania III. Copyright (C) 2026 the Multivania contributors.
# SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY.
# Draws the README banner (docs/images/banner.png): an original design, a clock tower on a hill
# above a pine forest under a blood-red moon, with four small adventurers in the players' colours.
# Usage: python3 tools/mkbanner.py   (needs Pillow and GNU FreeFont, package fonts-freefont-ttf)
import os, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 1280, 400
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, '..', 'docs', 'images', 'banner.png')
os.makedirs(os.path.dirname(out), exist_ok=True)
FONT_DIR = '/usr/share/fonts/truetype/freefont/'

img = Image.new('RGBA', (W, H))
d = ImageDraw.Draw(img)
for y in range(H):                                   # night sky
    t = y / H
    d.line([(0, y), (W, y)], fill=(int(28 + 110 * t ** 1.6), int(10 + 22 * t), int(46 + 12 * (1 - t)), 255))
random.seed(3)
for _ in range(90):                                  # stars
    x, y = random.randrange(W), random.randrange(int(H * 0.55))
    b = random.randrange(120, 230)
    d.point((x, y), fill=(b, b, min(255, b + 20), 255))

glow = Image.new('RGBA', (W, H), (0, 0, 0, 0))     # moon and glow
ImageDraw.Draw(glow).ellipse([1060, -40, 1310, 210], fill=(255, 90, 60, 110))
img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(45)))
d = ImageDraw.Draw(img)
d.ellipse([1120, 16, 1250, 146], fill=(214, 58, 44, 255))
d.ellipse([1148, 42, 1176, 66], fill=(190, 44, 36, 255))
d.ellipse([1195, 92, 1228, 121], fill=(190, 44, 36, 255))

ink = (6, 14, 18, 255)
d.pieslice([-300, 300, 1580, 760], 180, 360, fill=ink)        # hill
d.rectangle([1000, 110, 1080, 340], fill=ink)                 # a clock tower, right side
d.polygon([(988, 116), (1092, 116), (1040, 30)], fill=ink)
d.rectangle([1036, 6, 1044, 40], fill=ink)
d.rectangle([1080, 250, 1200, 340], fill=ink)                 # a wall with battlements
for x in range(1080, 1200, 24): d.rectangle([x, 236, x + 13, 250], fill=ink)
d.ellipse([1018, 150, 1062, 194], fill=(230, 200, 120, 255))   # the lit clock face
d.ellipse([1024, 156, 1056, 188], fill=(250, 232, 170, 255))
d.line([(1040, 172), (1040, 160)], fill=ink, width=3); d.line([(1040, 172), (1050, 178)], fill=ink, width=3)
for (x, y) in [(1032, 220), (1032, 270), (1120, 280), (1160, 280)]:
    d.rounded_rectangle([x, y, x + 10, y + 18], radius=4, fill=(255, 190, 100, 255))
for k in range(11):                                           # pines
    x = 20 + k * 40 + random.randint(-6, 6)
    h = random.randint(90, 140)
    for tier in range(3):
        w = 26 - tier * 5
        y0 = 350 - 20 - tier * (h // 4)
        d.polygon([(x - w, y0 + 18), (x + w, y0 + 18), (x, y0 - h // 3)], fill=ink)
def bat(x, y, s):
    d.polygon([(x, y), (x - 30 * s, y - 18 * s), (x - 55 * s, y - 4 * s), (x - 40 * s, y + 2 * s), (x - 28 * s, y - 2 * s),
               (x - 16 * s, y + 10 * s), (x, y + 6 * s), (x + 16 * s, y + 10 * s), (x + 28 * s, y - 2 * s), (x + 40 * s, y + 2 * s),
               (x + 55 * s, y - 4 * s), (x + 30 * s, y - 18 * s)], fill=ink)
bat(900, 150, 0.7); bat(990, 60, 0.5); bat(1230, 300, 0.45)

# four small adventurers walking toward the mansion, in the default player colours
colours = [(225, 60, 50), (80, 200, 80), (90, 150, 255), (190, 90, 230)]
for i, c in enumerate(colours):
    x, y = 600 + i * 50, 346 - abs(1.5 - i) * 3
    d.ellipse([x + 6, y - 44, x + 18, y - 32], fill=c)                 # head
    d.polygon([(x + 4, y - 31), (x + 20, y - 31), (x + 22, y - 12), (x + 2, y - 12)], fill=c)   # cloak
    d.rectangle([x + 5, y - 12, x + 9, y], fill=c); d.rectangle([x + 15, y - 12, x + 19, y], fill=c)   # legs
    d.line([(x + 21, y - 26), (x + 40, y - 34)], fill=c, width=3)    # whip held up

title = ImageFont.truetype(FONT_DIR + 'FreeSerifBold.ttf', 104)
sub = ImageFont.truetype(FONT_DIR + 'FreeSansBold.ttf', 27)
shadow = Image.new('RGBA', (W, H), (0, 0, 0, 0))
ImageDraw.Draw(shadow).text((66, 66), 'MULTIVANIA III', font=title, fill=(0, 0, 0, 200))
img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(6)))
d = ImageDraw.Draw(img)
d.text((60, 58), 'MULTIVANIA III', font=title, fill=(235, 242, 226, 255))
d.text((66, 182), "Dracula's Curse, recompiled  ·  co-op for up to 8 players", font=sub, fill=(170, 235, 190, 255))
d.text((66, 222), 'macOS  ·  Windows  ·  Linux', font=sub, fill=(215, 200, 225, 255))

mask = Image.new('L', (W, H), 0)                                       # rounded corners
ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, H - 1], radius=28, fill=255)
final = Image.new('RGBA', (W, H), (0, 0, 0, 0))
final.paste(img, (0, 0), mask)
final.save(out)
print('wrote', out)
