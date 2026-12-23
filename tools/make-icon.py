"""Draws the icon, a white A with an airfoil for its crossbar: resources/Aerowright.ico for the program,
website/images/icon.svg and icon.png for the website, and website/favicon.ico for the PDF's browser tab.

    python tools/make-icon.py      (needs Pillow)
"""
import math
import pathlib

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
IMAGES = ROOT / "website/images"
SIZE, GAP = 64, 2.2  # the see-through gap that keeps the airfoil apart from the letter
CAMBER, CAMBER_AT, THICKNESS = 0.05, 0.4, 0.23  # thicker than most real ones, to read in a browser tab
NOSE, TAIL, HEIGHT = 0.5, 63.5, 44.5  # the airfoil: from, to, and how far down the letter

LETTER = [(24.5, 2.5), (39.5, 2.5), (59, 61.5), (45.5, 61.5), (32, 18), (18.5, 61.5), (5, 61.5)]


def airfoil(n=40):
    upper, lower = [], []
    for i in range(n + 1):
        x = (1 - math.cos(math.pi * i / n)) / 2
        t = 5 * THICKNESS * (0.2969 * math.sqrt(x) - 0.1260 * x - 0.3516 * x**2 + 0.2843 * x**3 - 0.1036 * x**4)
        p, m = CAMBER_AT, CAMBER
        y = m / p**2 * (2 * p * x - x * x) if x < p else m / (1 - p) ** 2 * (1 - 2 * p + 2 * p * x - x * x)
        a = math.atan(2 * m / p**2 * (p - x) if x < p else 2 * m / (1 - p) ** 2 * (p - x))
        upper.append((x - t * math.sin(a), y + t * math.cos(a)))
        lower.append((x + t * math.sin(a), y - t * math.cos(a)))
    chord = TAIL - NOSE
    return [(NOSE + x * chord, HEIGHT - y * chord) for x, y in upper + lower[-2:0:-1]]


def path(points):
    return "M" + "L".join(f"{x:.2f} {y:.2f}" for x, y in points) + "Z"


def picture(size, fit=1.0, gap=GAP, background=(255, 255, 255, 0)):
    k = max(4, 1024 // size) * size / SIZE  # drawn large, then scaled down smoothly
    shape = Image.new("L", (round(SIZE * k),) * 2, 0)
    draw = ImageDraw.Draw(shape)
    at = [[(((x - 32) * fit + 32) * k, ((y - 32) * fit + 32) * k) for x, y in s] for s in (LETTER, airfoil())]
    draw.polygon(at[0], fill=255)
    if gap:
        draw.line(at[1] + at[1][:2], fill=0, width=round(2 * gap * fit * k), joint="curve")
    draw.polygon(at[1], fill=255)
    out = Image.new("RGBA", (size, size), background)
    white = Image.new("RGBA", (size, size), "white")
    white.putalpha(shape.resize((size, size), Image.LANCZOS))
    return Image.alpha_composite(out, white) if out.getpixel((0, 0))[3] else white


def main():
    letter, wing = path(LETTER), path(airfoil())
    (IMAGES / "icon.svg").write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {SIZE} {SIZE}" fill="#fff">'
        f'<mask id="gap"><path d="M0 0H{SIZE}V{SIZE}H0Z"/><path d="{wing}" fill="#000" stroke="#000" stroke-width="{2 * GAP:g}"/></mask>'
        f'<path d="{letter}" mask="url(#gap)"/><path d="{wing}"/></svg>\n', encoding="utf-8", newline="\n")

    # Phones' home screens fill see-through icons with black, so this one has the website's sky blue behind it.
    picture(180, 0.74, background="#5f97da").convert("RGB").save(IMAGES / "icon.png", optimize=True)

    # The program's icon, drawn once for each size Windows asks for. The smallest need a wider gap to show.
    sizes = [256, 128, 64, 48, 40, 32, 24, 20, 16]
    drawn = [picture(s, gap=GAP if s > 24 else 3) for s in sizes]
    drawn[0].save(ROOT / "resources/Aerowright.ico", sizes=[(s, s) for s in sizes], append_images=drawn[1:])
    small = [i for i in drawn if i.width in (48, 32, 16)]
    small[0].save(ROOT / "website/favicon.ico", sizes=[i.size for i in small], append_images=small[1:])


if __name__ == "__main__":
    main()
