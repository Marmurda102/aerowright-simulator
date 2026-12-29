"""Draws the title "Aerowright" as shapes for the website, in the lettering the
app's home screen uses (Bahnschrift, which comes with Windows and can't be sent
along as a font). Writes website/images/aerowright.svg, and logo.svg:
the ball (from make-icon.py, run that first) with the name beside it. Needs fonttools."""
import pathlib

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

font = instantiateVariableFont(TTFont("C:/Windows/Fonts/bahnschrift.ttf"), {"wght": 500, "wdth": 100})
glyphs, names, advance = font.getGlyphSet(), font.getBestCmap(), font["hmtx"]
em = font["head"].unitsPerEm
kerning = {"ro": -0.01, "ow": -0.02}  # the typeface's own, in ems; the app's home screen has the same
x, paths, before = 0.0, [], ""
for letter in "Aerowright":
    x += kerning.get(before + letter, 0.0) * em
    before = letter
    name = names[ord(letter)]
    pen = SVGPathPen(glyphs, ntos=lambda v: f"{v:.0f}")
    glyphs[name].draw(TransformPen(pen, (1, 0, 0, -1, x, 0)))
    paths.append(pen.getCommands())
    x += advance[name][0]
top, bottom = 0.76 * em, 0.22 * em
svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 {-top:.0f} {x:.0f} {top + bottom:.0f}" fill="#fff"><path d="{"".join(paths)}"/></svg>\n'
images = pathlib.Path(__file__).resolve().parent.parent / "website/images"
(images / "aerowright.svg").write_text(svg, encoding="utf-8", newline="\n")
(images / "aerowright-dark.svg").write_text(svg.replace("#fff", "#1d2530"), encoding="utf-8", newline="\n")

# The ball is a little taller than the name, and its middle is level with the middle of the capital A.
ball = 1.18 * em
middle, gap = -0.35 * em, 0.24 * em
wide = ball + gap + x
icon = (images / "icon.svg").read_text(encoding="utf-8")
inside = icon[icon.index(">") + 1:icon.rindex("</svg>")]
logo = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 {middle - ball / 2:.0f} {wide:.0f} {ball:.0f}">'
        f'<g transform="translate(0 {middle - ball / 2:.0f}) scale({ball / 64:.4f})">{inside}</g>'
        f'<path transform="translate({ball + gap:.0f} 0)" fill="#1d2530" d="{"".join(paths)}"/></svg>\n')
(images / "logo.svg").write_text(logo, encoding="utf-8", newline="\n")
print(f"name {x:.0f} x {top + bottom:.0f}, logo {wide:.0f} x {ball:.0f}")
