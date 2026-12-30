"""Draws the pictures only the README on GitHub uses: the logo for dark pages, the buttons,
and the airfoil that tilts from 0 to 20 degrees.

    python tools/make-readme-images.py      (writes docs/readme; needs fonttools, brotli and Pillow)

GitHub shows a README in a light or a dark theme, so most of these come in both.
"""
import pathlib

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
IMAGES = ROOT / "website" / "images"
OUT = ROOT / "docs" / "readme"
OUT.mkdir(parents=True, exist_ok=True)

INK, PALE, BLUE = "#1d2530", "#f0f3f6", "#2a62ad"

# The name is dark on light pages and white on dark ones. The ball stays the same.
logo = (IMAGES / "logo.svg").read_text("utf-8")
assert logo.count(f'fill="{INK}"') == 1
(OUT / "logo-light.svg").write_text(logo, "utf-8", newline="\n")
(OUT / "logo-dark.svg").write_text(logo.replace(f'fill="{INK}"', 'fill="#ffffff"'), "utf-8", newline="\n")

# GitHub doesn't load our font, so the letters on the buttons are drawn as shapes.
font = instantiateVariableFont(TTFont(ROOT / "website" / "fonts" / "source-sans-3.woff2"), {"wght": 600})
glyphs, letters = font.getGlyphSet(), font.getBestCmap()
SIZE, HEIGHT, SIDE = 17, 42, 22


def button(name, text, fill, edge, colour):
    scale, x, shapes = SIZE / font["head"].unitsPerEm, SIDE, []
    for letter in text:
        glyph, pen = glyphs[letters[ord(letter)]], SVGPathPen(glyphs, lambda v: f"{v:.2f}".rstrip("0").rstrip("."))
        glyph.draw(TransformPen(pen, (scale, 0, 0, -scale, x, HEIGHT / 2 + 5.6)))
        shapes.append(pen.getCommands())
        x += glyph.width * scale
    width = round(x + SIDE)
    (OUT / f"{name}.svg").write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{HEIGHT}" viewBox="0 0 {width} {HEIGHT}">'
        f'<rect x="0.5" y="0.5" width="{width - 1}" height="{HEIGHT - 1}" fill="{fill}" stroke="{edge}"/>'
        f'<path fill="{colour}" d="{"".join(shapes)}"/></svg>\n', "utf-8", newline="\n")


button("download", "Download", BLUE, BLUE, "#ffffff")
for text in ("Website", "Handbook", "Documentation"):
    button(f"{text.lower()}-light", text, "none", "#8c959f", INK)
    button(f"{text.lower()}-dark", text, "none", "#6e7681", PALE)

# Up to 20 degrees and back down, resting a little at each end
frames = [Image.open(IMAGES / f"pitch-{p:02}.webp").convert("RGB").resize((720, 328), Image.LANCZOS) for p in range(0, 21, 2)]
order = [*range(11), *range(9, 0, -1)]
frames[0].save(OUT / "airfoil.webp", save_all=True, append_images=[frames[i] for i in order[1:]],
               duration=[1200 if i in (0, 10) else 260 for i in order], loop=0, quality=72, method=6)
