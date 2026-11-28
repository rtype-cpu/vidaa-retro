"""Makes a tile icon in the same label style as the others: 260x260, a dark panel with the title in
white, and a coloured band with the system's name. 64 colours so it stays a few KB when embedded.

Usage: python make_icon.py <out.png> "<LINE 1|LINE 2>" "<BAND TEXT>" <band colour, e.g. f08a2c>
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

out, title, band, colour = sys.argv[1:5]
rgb = tuple(int(colour[i:i + 2], 16) for i in (0, 2, 4))
S = 260
img = Image.new("RGB", (S, S), rgb)
d = ImageDraw.Draw(img)
top, bottom = tuple(c // 5 for c in rgb), tuple(c // 14 for c in rgb)
for y in range(6, 206):
    t = (y - 6) / 199
    d.line([(6, y), (S - 7, y)], fill=tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)))


def font(size):
    # DejaVu Sans Bold: a free font, kept in ../fonts with its licence
    return ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "fonts", "DejaVuSans-Bold.ttf"), size)


lines = title.split("|")
size = 44
while size > 16 and max(d.textlength(l, font=font(size)) for l in lines) > S - 30:
    size -= 2
f = font(size)
gap = int(size * 1.15)
y = 106 - gap * len(lines) // 2
for l in lines:
    w = d.textlength(l, font=f)
    d.text(((S - w) / 2 + 2, y + 2), l, font=f, fill=(0, 0, 0))
    d.text(((S - w) / 2, y), l, font=f, fill=(255, 255, 255))
    y += gap
size = 24
while size > 12 and d.textlength(band, font=font(size)) > S - 20:
    size -= 1
f = font(size)
w = d.textlength(band, font=f)
d.text(((S - w) / 2, 232 - size / 2 - 2), band, font=f, fill=(0, 0, 0))
img.quantize(64).save(out, optimize=True)
print("written", out)
