"""Draws our own lettering for the name AEROWRIGHT, after the A on the logo's ball: strokes that taper
like a swept wing, tips cut straight, and crossbars that float free. Only the name's nine letters.

    python tools/make-wordmark.py      (run make-icon.py first; needs fonttools)

Writes resources/AerowrightTitle.ttf for the app, and for the website and the PDF's cover
website/images/aerowright.svg, aerowright-dark.svg and logo.svg (the ball with the name beside it).
"""
import math
import pathlib

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.reverseContourPen import ReverseContourPen
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen

ROOT = pathlib.Path(__file__).resolve().parent.parent
IMAGES = ROOT / "website/images"
NAME = "AEROWRIGHT"
EM, CAP = 2000, 1400
K = CAP / 47.5              # the wing in make-icon.py is 47.5 long
STEM, BAR, GAP = 224, 177, 80  # upright strokes, level strokes, and the space round a floating bar
MID = 612                   # the underside of the floating bars
OVER = 20                   # round letters reach a little past the straight ones
SWEEP = math.tan(math.radians(60))
ROUND = 0.63                # how full the curves are (0.55 is a circle)
ASCENT, DESCENT = 1500, 500


# A shape is a list of points; an entry of three points is a curve to the last of them.
def end(x, y0, y1):
    """The end of a level stroke, swept back like the wing."""
    return [(x, y0), (x - (y1 - y0) / SWEEP, y1)]


def box(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def quarter(a, b, upright):
    """A quarter of an oval from a to b, leaving a upright or level."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    if upright:
        return ((a[0], a[1] + ROUND * dy), (b[0] - ROUND * dx, b[1]), b)
    return ((a[0] + ROUND * dx, a[1]), (b[0], b[1] - ROUND * dy), b)


def oval(x0, y0, x1, y1):
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    r, t, l, b = (x1, cy), (cx, y1), (x0, cy), (cx, y0)
    return [r, quarter(r, t, True), quarter(t, l, False), quarter(l, b, True), quarter(b, r, False)]


def split(a, curve, x):
    """A curve from a, cut in two where it is at x."""
    def mix(u, v, t):
        return u[0] + (v[0] - u[0]) * t, u[1] + (v[1] - u[1]) * t

    p, low, high = [a, *curve], 0.0, 1.0
    for _ in range(40):
        t = (low + high) / 2
        q = [mix(p[i], p[i + 1], t) for i in range(3)]
        r = [mix(q[0], q[1], t), mix(q[1], q[2], t)]
        at = mix(*r, t)
        low, high = (t, high) if (at[0] > x) == (a[0] > x) else (low, t)
    return (q[0], r[0], at), (r[1], q[2], p[3])


def letter_a():
    w = 43 * K
    half = lambda y: ((y - 18.5) / 29 * 21.5 - 3.75) * K
    c, top, low = w / 2, half(30.6), half(36.6)
    y1, y0 = CAP - 30.6 * K, CAP - 36.6 * K
    return w, [[(0, 0), (c, CAP - 18.5 * K), (w, 0), (w, 10 * K), (c, CAP), (0, 10 * K)],
               [(c - low, y0), (c + low, y0), (c + top, y1), (c - top, y1)]]


def letter_e():
    return 930, [[(0, 0), *end(930, 0, BAR), (STEM, BAR), (STEM, CAP - BAR), *end(900, CAP - BAR, CAP), (0, CAP)],
                 [(STEM + GAP, MID), *end(840, MID, MID + BAR), (STEM + GAP, MID + BAR)]]


def letter_r():
    w, low, right, r = 1120, 540, 1050, 430
    mid = (low + CAP) / 2
    a, b, c = (right - r, low), (right, mid), (right - r, CAP)
    d, e, f = (right - r, CAP - BAR), (right - STEM, mid), (right - r, low + BAR)
    y = low - 78
    return w, [[(0, 0), (STEM, 0), (STEM, low), a, quarter(a, b, False), quarter(b, c, True), (0, CAP)],
               [(STEM, low + BAR), f, quarter(f, e, False), quarter(e, d, True), (STEM, CAP - BAR)],
               [(430, y), (w, 0), (w, 10 * K * 0.72), (430 + 375, y)]]  # the wing's right half, smaller


def letter_o():
    w = 1360
    return w, [oval(0, -OVER, w, CAP + OVER), oval(STEM, BAR + 8 - OVER, w - STEM, CAP + OVER - BAR - 8)]


def letter_w():
    n, tip, root = 920, 10 * K, 18.5 * K  # two wings upside down, side by side
    return 2 * n, [[(0, CAP), (0, CAP - tip), (n / 2, 0), (n, CAP - tip), (1.5 * n, 0), (2 * n, CAP - tip), (2 * n, CAP),
                    (1.5 * n, root), (n, CAP), (n / 2, root)]]


def letter_i():
    return STEM, [box(0, 0, STEM, CAP)]


def letter_g():
    w, x, y = 1300, 1010, MID - 78  # the opening is cut straight up and down at x; the ring stops at y, under the bar
    r, *o = oval(0, -OVER, w, CAP + OVER)
    s, *i = oval(STEM, BAR + 8 - OVER, w - STEM, CAP + OVER - BAR - 8)
    t, l, b = (c[2] for c in i[:3])
    before, after = split(r, o[0], x)
    ring = [before[2], after, o[1], o[2], quarter(o[2][2], (w, y), False),
            (w - STEM, y), quarter((w - STEM, y), b, True), quarter(b, l, False), quarter(l, t, True), split(t, quarter(t, s, False), x)[0]]
    return w, [ring, box(w / 2 + 20, MID, w, MID + BAR)]


def letter_h():
    w = 1100
    return w, [box(0, 0, STEM, CAP), box(w - STEM, 0, w, CAP), box(STEM + GAP, MID, w - STEM - GAP, MID + BAR)]


def letter_t():
    w, c = 1080, 540
    back = end(w, CAP - BAR, CAP)
    return w, [[(c - STEM / 2, 0), (c + STEM / 2, 0), (c + STEM / 2, CAP - BAR), *back, (w - back[1][0], CAP), (0, CAP - BAR), (c - STEM / 2, CAP - BAR)]]


LETTERS = {"A": letter_a, "E": letter_e, "R": letter_r, "O": letter_o, "W": letter_w, "I": letter_i, "G": letter_g, "H": letter_h, "T": letter_t}
HOLES = "RO"  # letters whose second shape is a hole
# The space on the left and right of each letter, set by eye for this one name.
SPACE = {"A": (40, 74), "E": (130, 90), "R": (130, 76), "O": (92, 84), "W": (50, 84), "I": (130, 130), "G": (92, 130), "H": (130, 90), "T": (40, 40)}


def path(pen, shape):
    pen.moveTo(shape[0])
    for p in shape[1:]:
        pen.curveTo(*p) if isinstance(p[0], tuple) else pen.lineTo(p)
    pen.closePath()


def build():
    """The font, and the name as one path with y pointing down: its width and the path."""
    glyphs, widths = {}, {}
    for name in [".notdef", "space", *LETTERS]:
        pen, wide = TTGlyphPen(None), 700
        if name in LETTERS:
            wide, shapes = LETTERS[name]()
            left, right = SPACE[name]
            curves = Cu2QuPen(TransformPen(pen, (1, 0, 0, 1, left, 0)), 0.6, reverse_direction=True)
            for i, shape in enumerate(shapes):
                hole = i == 1 and name in HOLES
                path(ReverseContourPen(curves) if hole else curves, shape)
            wide += left + right
        glyphs[name], widths[name] = pen.glyph(), round(wide)
    font = FontBuilder(EM, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap({32: "space", **{ord(c): c for c in LETTERS}})
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics({n: (w, glyphs[n].xMin if glyphs[n].numberOfContours else 0) for n, w in widths.items()})
    font.setupHorizontalHeader(ascent=ASCENT, descent=-DESCENT)
    font.setupNameTable({"familyName": "Aerowright Title", "styleName": "Regular", "copyright": "Marsaad Khan"})
    font.setupOS2(sTypoAscender=ASCENT, sTypoDescender=-DESCENT, usWinAscent=ASCENT, usWinDescent=DESCENT, sCapHeight=CAP)
    font.setupPost()
    font.font["head"].created = font.font["head"].modified = 0  # the same file every time
    font.font.recalcTimestamp = False
    font.save(ROOT / "resources/AerowrightTitle.ttf")

    x, paths, drawn = -SPACE[NAME[0]][0], [], font.font.getGlyphSet()
    for letter in NAME:
        pen = SVGPathPen(drawn, ntos=lambda v: f"{v:.0f}")
        drawn[letter].draw(TransformPen(pen, (1, 0, 0, -1, x, 0)))
        paths.append(pen.getCommands())
        x += widths[letter]
    return x - SPACE[NAME[-1]][1], "".join(paths)


def main():
    wide, name = build()
    edge = 40  # room for the round letters and smooth edges
    for file, colour in (("aerowright.svg", "#fff"), ("aerowright-dark.svg", "#1d2530")):
        (IMAGES / file).write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{-edge} {-CAP - edge} {wide + 2 * edge} {CAP + 2 * edge}" '
                                   f'fill="{colour}"><path d="{name}"/></svg>\n', encoding="utf-8", newline="\n")

    # The ball is taller than the name, and its middle is level with the middle of the letters.
    ball, gap = round(1.78 * CAP), round(0.36 * CAP)
    top = -CAP / 2 - ball / 2
    icon = (IMAGES / "icon.svg").read_text(encoding="utf-8")
    inside = icon[icon.index(">") + 1:icon.rindex("</svg>")]
    (IMAGES / "logo.svg").write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 {top:.0f} {ball + gap + wide + edge} {ball}">'
        f'<g transform="translate(0 {top:.0f}) scale({ball / 64:.4f})">{inside}</g>'
        f'<path transform="translate({ball + gap} 0)" fill="#1d2530" d="{name}"/></svg>\n', encoding="utf-8", newline="\n")
    print(f"name {wide + 2 * edge} x {CAP + 2 * edge}, logo {ball + gap + wide + edge} x {ball}")


if __name__ == "__main__":
    main()
