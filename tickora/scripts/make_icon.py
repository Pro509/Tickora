"""Draws Tickora's app icon (resources/icons/tickora.png and resources/tickora.icns)."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parent.parent
S = 1024
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
pad = 92
d.rounded_rectangle([pad, pad, S - pad, S - pad], radius=190, fill=(11, 11, 11, 255), outline=(38, 38, 38, 255), width=10)
orange = (245, 166, 35, 255)
font = ImageFont.truetype(str(root / "resources/fonts/JetBrainsMono-Bold.ttf"), 560)
bbox = d.textbbox((0, 0), "T", font=font)
w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
d.text(((S - w) / 2 - bbox[0], 205 - bbox[1]), "T", font=font, fill=orange)
# a small rising tick line under the T
pts = [(250, 820), (390, 760), (500, 790), (640, 700), (775, 640)]
d.line(pts, fill=(47, 208, 122, 255), width=34, joint="curve")
for x, y in pts[-1:]:
    d.ellipse([x - 26, y - 26, x + 26, y + 26], fill=(47, 208, 122, 255))
(root / "resources/icons").mkdir(parents=True, exist_ok=True)
img.resize((512, 512), Image.LANCZOS).save(root / "resources/icons/tickora.png")
img.save(root / "resources/tickora.icns", sizes=[(16, 16), (32, 32), (64, 64), (128, 128), (256, 256), (512, 512), (1024, 1024)])
print("icon written")
