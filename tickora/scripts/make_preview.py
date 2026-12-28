"""Builds docs/preview.png: the 1280x640 card used at the top of the README and as GitHub's social preview.

Usage: python3 -I tickora/scripts/make_preview.py <portfolio-screenshot.png>
Take the screenshot with:  Tickora --size 1440x900 --load-csv <csv> --screenshots <dir>
(--load-csv fills in made-up prices, so the card says "sample data").
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

root = Path(__file__).resolve().parent.parent
W, H = 1280, 640
fonts = root / "resources/fonts"


def ease(t):
    return 4 * t ** 3 if t < 0.5 else 1 - (-2 * t + 2) ** 3 / 2


# Background: eased gradient between two neutral greys from the theme (#111111 -> #000000).
bg = Image.new("RGB", (W, H))
px = bg.load()
for y in range(H):
    v = round(0x11 * (1 - ease(y / (H - 1))))
    for x in range(W):
        px[x, y] = (v, v, v)
img = bg.convert("RGBA")
d = ImageDraw.Draw(img)

# Logo and words on the left.
logo = Image.open(root / "resources/icons/tickora.png").convert("RGBA").resize((150, 150), Image.LANCZOS)
img.alpha_composite(logo, (56, 92))
bold = ImageFont.truetype(str(fonts / "JetBrainsMono-Bold.ttf"), 64)
semi = ImageFont.truetype(str(fonts / "JetBrainsMono-SemiBold.ttf"), 26)
reg = ImageFont.truetype(str(fonts / "JetBrainsMono-Regular.ttf"), 20)
d.text((72, 270), "TICKORA", font=bold, fill="#f5a623")
d.text((72, 356), "Your portfolio,", font=semi, fill="#e8e8e8")
d.text((72, 392), "explained.", font=semi, fill="#e8e8e8")
for i, line in enumerate(["Local AI or your own key.", "Analysis only. Never trades.", "Free and open source (AGPL)."]):
    d.text((72, 452 + i * 32), line, font=reg, fill="#b7b7b7")

# Screenshot on the right, with a soft neutral shadow (the shot itself is neutral grey).
shot = Image.open(sys.argv[1]).convert("RGBA").crop((200, 55, 1440, 870))
sw = 700
shot = shot.resize((sw, round(shot.height * sw / shot.width)), Image.LANCZOS)
mask = Image.new("L", shot.size, 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, shot.width - 1, shot.height - 1], radius=14, fill=255)
x0, y0 = 520, 70
shadow = Image.new("L", (W, H), 0)
shadow.paste(mask.point(lambda v: v * 0.7), (x0 + 6, y0 + 18))
shadow = shadow.filter(ImageFilter.GaussianBlur(22))
img.alpha_composite(Image.composite(Image.new("RGBA", (W, H), (0, 0, 0, 255)), Image.new("RGBA", (W, H), (0, 0, 0, 0)), shadow))
img.paste(shot, (x0, y0), mask)
ImageDraw.Draw(img).rounded_rectangle([x0, y0, x0 + shot.width - 1, y0 + shot.height - 1], radius=14, outline="#262626", width=2)
d = ImageDraw.Draw(img)
d.text((x0, y0 + shot.height + 14), "Sample data. Prices are delayed.", font=ImageFont.truetype(str(fonts / "JetBrainsMono-Regular.ttf"), 16), fill="#8c8c8c")

out = root.parent / "docs/preview.png"
out.parent.mkdir(exist_ok=True)
img.convert("RGB").save(out, optimize=True)
print("wrote", out)
