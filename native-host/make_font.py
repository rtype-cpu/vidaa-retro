"""Makes font.h: a bitmap of printable ASCII in DejaVu Sans Mono Bold (a free font, in ../fonts with its
licence), used by the game list. Run on the PC from this folder; needs Pillow."""
import os
from PIL import Image, ImageDraw, ImageFont
f = ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "fonts", "DejaVuSansMono-Bold.ttf"), 20)
W = int(round(f.getlength("M")))
asc, desc = f.getmetrics()
H = asc + desc
out = ["/* Bitmap font for the game list: DejaVu Sans Mono Bold 20 (see fonts/DejaVu-LICENSE), made by make_font.py. 8-bit coverage per pixel. */",
       "#define FONT_W %d" % W, "#define FONT_H %d" % H, "static const unsigned char font_bits[95][FONT_W * FONT_H] = {"]
for ch in range(32, 127):
    im = Image.new("L", (W, H), 0)
    ImageDraw.Draw(im).text((0, 0), chr(ch), font=f, fill=255)
    out.append("  {" + ",".join(str(v) for v in im.getdata()) + "},")
out.append("};")
open("font.h", "w", newline="\n").write("\n".join(out) + "\n")
