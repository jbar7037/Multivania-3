# Multivania III. Copyright (C) 2026 the Multivania contributors.
# SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY.
# Draws the project's own app icon (an original design: a clock tower on a crag under a blood-red
# moon, with bats) and writes mac/icon/AppIcon.png, AppIcon.icns and multivania3.ico.
# Usage: python3 tools/mkicon.py
import os, random, subprocess, shutil
from PIL import Image, ImageDraw, ImageFilter

S = 1024
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, '..', 'mac', 'icon')
os.makedirs(out, exist_ok=True)

img = Image.new('RGBA', (S, S), (0, 0, 0, 0))
bg = Image.new('RGBA', (S, S))
d = ImageDraw.Draw(bg)
for y in range(S):                                   # dusk: deep violet to ember red
    t = y / S
    d.line([(0, y), (S, y)], fill=(int(30 + 120 * t ** 1.6), int(10 + 20 * t), int(48 + 10 * (1 - t)), 255))
mask = Image.new('L', (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle([40, 40, S - 40, S - 40], radius=200, fill=255)
img.paste(bg, (0, 0), mask)

glow = Image.new('RGBA', (S, S), (0, 0, 0, 0))       # the moon and its glow
ImageDraw.Draw(glow).ellipse([340, 120, 860, 640], fill=(255, 90, 60, 140))
glow = glow.filter(ImageFilter.GaussianBlur(80))
img.alpha_composite(Image.composite(glow, Image.new('RGBA', (S, S)), mask))
dr = ImageDraw.Draw(img)
dr.ellipse([420, 200, 780, 560], fill=(214, 58, 44, 255))
dr.ellipse([500, 280, 560, 340], fill=(190, 44, 36, 255))
dr.ellipse([640, 420, 700, 470], fill=(190, 44, 36, 255))

sil = Image.new('L', (S, S), 0)                      # a crag, a clock tower, a ruined wall
c = ImageDraw.Draw(sil)
c.polygon([(40, 1000), (40, 760), (180, 700), (300, 720), (420, 640), (560, 660), (700, 600), (860, 690), (990, 640), (990, 1000)], fill=255)
c.rectangle([250, 330, 400, 700], fill=255)          # the tower
c.polygon([(230, 340), (420, 340), (325, 170)], fill=255)
c.rectangle([316, 120, 334, 180], fill=255)          # its spire
c.rectangle([400, 560, 640, 660], fill=255)          # a wall with battlements
for x in range(400, 640, 48): c.rectangle([x, 530, x + 26, 560], fill=255)
random.seed(5)
for (bx, by, w) in [(640, 150, 60), (770, 260, 44), (560, 420, 36), (840, 120, 30), (180, 240, 40)]:   # bats
    c.polygon([(bx, by), (bx - w, by - w // 3), (bx - w // 2, by + w // 6), (bx - w // 4, by - w // 6),
               (bx, by + w // 4), (bx + w // 4, by - w // 6), (bx + w // 2, by + w // 6), (bx + w, by - w // 3)], fill=255)
dark = Image.new('RGBA', (S, S), (12, 6, 16, 255))
img.paste(dark, (0, 0), Image.composite(sil, Image.new('L', (S, S), 0), mask))
dr = ImageDraw.Draw(img)
dr.ellipse([280, 390, 370, 480], fill=(230, 200, 120, 255))      # the lit clock face
dr.ellipse([292, 402, 358, 468], fill=(250, 232, 170, 255))
dr.line([(325, 435), (325, 408)], fill=(40, 20, 20, 255), width=6)
dr.line([(325, 435), (346, 447)], fill=(40, 20, 20, 255), width=6)
for (x, y) in [(300, 560), (340, 600), (300, 640)]: dr.rectangle([x, y, x + 18, y + 30], fill=(240, 170, 80, 255))   # windows

img.save(os.path.join(out, 'AppIcon.png'))
img.resize((256, 256), Image.LANCZOS).save(os.path.join(out, 'multivania3.ico'), sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
if shutil.which('iconutil'):
    st = os.path.join(out, 'AppIcon.iconset'); os.makedirs(st, exist_ok=True)
    for s in (16, 32, 128, 256, 512):
        img.resize((s, s), Image.LANCZOS).save(os.path.join(st, 'icon_%dx%d.png' % (s, s)))
        img.resize((s * 2, s * 2), Image.LANCZOS).save(os.path.join(st, 'icon_%dx%d@2x.png' % (s, s)))
    subprocess.run(['iconutil', '-c', 'icns', st, '-o', os.path.join(out, 'AppIcon.icns')], check=True)
    shutil.rmtree(st)
else:
    print('iconutil (macOS) not found: AppIcon.icns left as it is (build.sh makes it from AppIcon.png on a Mac)')
