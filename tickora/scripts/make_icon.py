"""Draws Tickora's app icon (resources/icons/tickora.png, resources/tickora.icns, docs preview mark).

Design rules (same as the app, see .claude/skills/tickora-ui-checks):
- colours come from the app theme (src/core/Theme.cpp); every shade of a colour keeps that colour's hue
- gradients are eased, never linear
- shadows on a coloured shape are tinted with that shape's hue, not plain black
- the green trend line passes through the T, with a dark cut-out where they cross
"""
import colorsys
import math
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

root = Path(__file__).resolve().parent.parent
SS = 4                      # supersampling
S = 1024 * SS

ACCENT = "#f5a623"          # theme Accent
UP = "#2fd07a"              # theme Up
PANEL = "#111111"           # theme PanelHead
BG = "#000000"              # theme Bg
BORDER = "#262626"          # theme Border


def rgb(hexstr):
    return tuple(int(hexstr[i:i + 2], 16) for i in (1, 3, 5))


def shade(hexstr, lightness, alpha=255):
    """Same hue and saturation as hexstr, new lightness (0..1)."""
    r, g, b = [c / 255 for c in rgb(hexstr)]
    h, _, s = colorsys.rgb_to_hls(r, g, b)
    r, g, b = colorsys.hls_to_rgb(h, lightness, s)
    return (round(r * 255), round(g * 255), round(b * 255), alpha)


def ease(t):
    """Smooth ease-in-out (cubic), used for every gradient."""
    return 4 * t ** 3 if t < 0.5 else 1 - (-2 * t + 2) ** 3 / 2


def vertical_gradient(size, top, bottom):
    w, h = size
    col = Image.new("RGBA", (1, h))
    for y in range(h):
        t = ease(y / (h - 1))
        col.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    return col.resize((w, h))


def rounded_mask(box, radius):
    m = Image.new("L", (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle(box, radius=radius, fill=255)
    return m


def t_mask(dx=0, dy=0):
    """The T as two rounded bars (crossbar + stem)."""
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    u = S / 1024
    r = 26 * u
    d.rounded_rectangle([(262 + dx) * u, (236 + dy) * u, (762 + dx) * u, (366 + dy) * u], radius=r, fill=255)
    d.rounded_rectangle([(447 + dx) * u, (300 + dy) * u, (577 + dx) * u, (790 + dy) * u], radius=r, fill=255)
    return m


def trend_points():
    u = S / 1024
    pts = [(196, 760), (330, 660), (420, 700), (512, 548), (604, 566), (700, 400), (812, 312)]
    return [(x * u, y * u) for x, y in pts]


def line_mask(width, extra=0):
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    u = S / 1024
    pts = trend_points()
    d.line(pts, fill=255, width=round((width + extra) * u), joint="curve")
    for x, y in (pts[0], pts[-1]):
        r = (width + extra) / 2 * u
        d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    x, y = pts[-1]
    r = (width * 0.95 + extra) * u
    d.ellipse([x - r, y - r, x + r, y + r], fill=255)   # end dot: "today"
    return m


def fill(mask, colour_img):
    layer = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    layer.paste(colour_img, (0, 0), mask)
    return layer


def solid(c):
    return Image.new("RGBA", (S, S), c)


u = S / 1024
pad = 92 * u
tile = [pad, pad, S - pad, S - pad]
tile_mask = rounded_mask(tile, 200 * u)

img = Image.new("RGBA", (S, S), (0, 0, 0, 0))

# 1. Drop shadow under the tile (neutral: the tile is neutral grey).
sh = tile_mask.filter(ImageFilter.GaussianBlur(28 * u))
sh = ImageChops.offset(sh, 0, round(18 * u)).point(lambda v: v * 0.55)
img.alpha_composite(fill(sh, solid((0, 0, 0, 255))))

# 2. Tile: eased gradient from panel grey to black, thin border, soft top sheen.
grad = vertical_gradient((S, S), rgb(PANEL) + (255,), rgb(BG) + (255,))
img.alpha_composite(fill(tile_mask, grad))
inner = rounded_mask([pad + 8 * u, pad + 8 * u, S - pad - 8 * u, S - pad - 8 * u], 192 * u)
ring = ImageChops.subtract(tile_mask, inner)
img.alpha_composite(fill(ring, solid(rgb(BORDER) + (255,))))
sheen = vertical_gradient((S, S), (255, 255, 255, 18), (255, 255, 255, 0))
sheen_mask = ImageChops.multiply(inner, Image.new("L", (S, S), 255))
img.alpha_composite(fill(sheen_mask, sheen))

# 3. The T with depth: accent-tinted shadow, extruded side, then the front face.
tshadow = t_mask(10, 26).filter(ImageFilter.GaussianBlur(22 * u)).point(lambda v: v * 0.7)
img.alpha_composite(fill(tshadow, solid(shade(ACCENT, 0.06))))
for k in range(18, 0, -2):                       # extrusion, darker further back
    img.alpha_composite(fill(t_mask(k * 0.45, k), solid(shade(ACCENT, 0.22 + 0.012 * (18 - k)))))
face = vertical_gradient((S, S), shade(ACCENT, 0.66), shade(ACCENT, 0.50))
img.alpha_composite(fill(t_mask(), face))
# a thin lit edge along the top of the crossbar
edge = ImageChops.subtract(t_mask(), t_mask(0, 6))
img.alpha_composite(fill(edge, solid(shade(ACCENT, 0.80, 200))))

# 4. Trend line through the T: dark cut-out, green-tinted glow, line.
cut = line_mask(36, extra=26)
img.alpha_composite(fill(cut, solid((5, 5, 5, 255))))
glow = line_mask(36, extra=10).filter(ImageFilter.GaussianBlur(16 * u)).point(lambda v: v * 0.55)
img.alpha_composite(fill(glow, solid(shade(UP, 0.30))))
img.alpha_composite(fill(line_mask(36), vertical_gradient((S, S), shade(UP, 0.60), shade(UP, 0.44))))

# Clip everything to the tile + its shadow and downsample.
final = img.resize((1024, 1024), Image.LANCZOS)
(root / "resources/icons").mkdir(parents=True, exist_ok=True)
final.resize((512, 512), Image.LANCZOS).save(root / "resources/icons/tickora.png")
final.save(root / "resources/tickora.icns", sizes=[(16, 16), (32, 32), (64, 64), (128, 128), (256, 256), (512, 512), (1024, 1024)])
print("icon written")
