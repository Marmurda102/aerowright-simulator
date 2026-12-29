"""Draws the logo, a swept wing that reads as an A, on a lit ball: resources/Aerowright.ico for the program,
website/images/icon.svg and icon.png for the website, and website/favicon.ico for the PDF's browser tab.

    python tools/make-icon.py      (needs Pillow and numpy)
"""
import math
import pathlib

import numpy as np
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
IMAGES = ROOT / "website/images"
SIZE, C, R = 64, 32.0, 31.0

# Half of the wing, seen from above, nose up: front edge from root to tip, then the back edge.
ROOT_FRONT, TIP_FRONT, ROOT_BACK, TIP_BACK = (0, 0), (21.5, 37.5), (0, 18.5), (21.5, 47.5)
BAR = (30.6, 36.6)  # the crossbar: from, to
GAP = 3.75          # between the crossbar's ends and the wing
MIDDLE, LONG = 24.55, 28.6  # the wing's centre of area goes in the middle of the ball; LONG: the length that counts as 1
WRAP = 1.05         # how far the wing reaches round the ball (0 = flat)
REACH = 0.85        # how far out the nose and tips go (1 = the edge)

# The ball: colours from the lit side to the far edge, the light's place, a gloss and light from behind.
BALL = [(0.0, "#78aef0"), (0.28, "#4585d6"), (0.60, "#2a62ad"), (0.85, "#1b4683"), (1.0, "#12305f")]
BALL_AT, BALL_R = (22.5, 17.5), 47.0
WING = [(0.0, "#ffffff"), (0.55, "#ffffff"), (1.0, "#bcd3f0")]
GLOSS_AT, GLOSS_R, GLOSS_TURN = (21.0, 13.5), (14.5, 8.5), -34
GLOSS = [(0.0, 0.62), (0.45, 0.26), (1.0, 0.0)]
RIM_AT, RIM_R, RIM = (24.0, 22.0), 43.0, [(0.0, 0.0), (0.86, 0.0), (1.0, 0.30)]
RIM_COLOUR = "#4f95ea"


def mix(a, b, t):
    return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t


def shapes():
    """The wing in one piece, and the crossbar, on the ball."""
    half = (BAR[0] - ROOT_BACK[1]) / (TIP_BACK[1] - ROOT_BACK[1]) * TIP_BACK[0] - GAP
    low = (BAR[1] - ROOT_BACK[1]) / (TIP_BACK[1] - ROOT_BACK[1]) * TIP_BACK[0] - GAP
    right = [ROOT_FRONT, TIP_FRONT, TIP_BACK, ROOT_BACK]
    wing = right + [(-x, y) for x, y in right[2:0:-1]]
    bar = [(-half, BAR[0]), (half, BAR[0]), (low, BAR[1]), (-low, BAR[1])]
    out = []
    for q in (wing, bar):
        ring = []
        for i in range(len(q)):
            for step in range(8):
                x, y = mix(q[i], q[(i + 1) % len(q)], step / 8)
                x, y = x / LONG, (y - MIDDLE) / LONG
                r = math.hypot(x, y)
                k = math.sin(WRAP * r) / (math.sin(WRAP) * r) if r > 1e-9 else WRAP / math.sin(WRAP)
                ring.append((C + REACH * R * k * x, C + REACH * R * k * y))
        out.append(ring)
    return out


def path(points):
    return "M" + "L".join(f"{x:.2f} {y:.2f}" for x, y in points) + "Z"


def svg():
    def stops(list_, colour=None):
        return "".join(f'<stop offset="{o:g}" stop-color="{colour or v}"' + (f' stop-opacity="{v:g}"' if colour else "") + "/>" for o, v in list_)

    def radial(name, at, r, inside, more=""):
        return f'<radialGradient id="{name}" gradientUnits="userSpaceOnUse" cx="{at[0]:g}" cy="{at[1]:g}" r="{r:g}"{more}>{inside}</radialGradient>'

    turn = f' gradientTransform="translate({GLOSS_AT[0]:g} {GLOSS_AT[1]:g}) rotate({GLOSS_TURN}) scale({GLOSS_R[0]:g} {GLOSS_R[1]:g})"'
    ball = f'<circle cx="{C:g}" cy="{C:g}" r="{R:g}" fill="url(#%s)"/>'
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {SIZE} {SIZE}"><defs>'
            + radial("ball", BALL_AT, BALL_R, stops(BALL)) + radial("wing", BALL_AT, BALL_R, stops(WING))
            + radial("rim", RIM_AT, RIM_R, stops(RIM, RIM_COLOUR)) + radial("gloss", (0, 0), 1, stops(GLOSS, "#fff"), turn)
            + "</defs>" + ball % "ball" + ball % "rim"
            + f'<path fill="url(#wing)" d="{"".join(path(p) for p in shapes())}"/>' + ball % "gloss" + "</svg>\n")


def rgb(colour):
    return [int(colour[i:i + 2], 16) for i in (1, 3, 5)]


def picture(size, margin=0.0, background=None):
    n = size * max(4, 1024 // size)  # drawn large, then scaled down smoothly
    unit = SIZE / n / (1 - 2 * margin)
    x = (np.arange(n) + 0.5) * unit - SIZE * margin / (1 - 2 * margin)
    x, y = np.meshgrid(x, x)

    def ramp(t, stops):
        at = [o for o, _ in stops]
        if isinstance(stops[0][1], str):
            return np.stack([np.interp(t, at, [rgb(c)[k] for _, c in stops]) for k in range(3)], -1)
        return np.interp(t, at, [v for _, v in stops])[..., None]

    def over(under, colour, alpha):
        return under * (1 - alpha) + np.asarray(colour) * alpha

    far = np.hypot(x - BALL_AT[0], y - BALL_AT[1]) / BALL_R
    out = ramp(far, BALL)
    out = over(out, rgb(RIM_COLOUR), ramp(np.hypot(x - RIM_AT[0], y - RIM_AT[1]) / RIM_R, RIM))
    mask = Image.new("L", (n, n), 0)
    draw = ImageDraw.Draw(mask)
    for p in shapes():
        draw.polygon([(px / unit + n * margin, py / unit + n * margin) for px, py in p], fill=255)
    out = over(out, ramp(far, WING), np.asarray(mask)[..., None] / 255)
    a = math.radians(GLOSS_TURN)
    gx, gy = x - GLOSS_AT[0], y - GLOSS_AT[1]
    out = over(out, [255] * 3, ramp(np.hypot((gx * math.cos(a) + gy * math.sin(a)) / GLOSS_R[0], (gy * math.cos(a) - gx * math.sin(a)) / GLOSS_R[1]), GLOSS))
    inside = Image.fromarray(((np.hypot(x - C, y - C) <= R) * 255).astype("uint8"))
    small = (size, size)
    ball = Image.fromarray(np.clip(out + 0.5, 0, 255).astype("uint8")).resize(small, Image.LANCZOS)
    ball.putalpha(inside.resize(small, Image.LANCZOS))
    return Image.alpha_composite(Image.new("RGBA", small, background), ball) if background else ball


def main():
    (IMAGES / "icon.svg").write_text(svg(), encoding="utf-8", newline="\n")
    # The same drawing for browser tabs and search results, which keep the address they already know.
    (IMAGES / "icon-small.svg").write_text(svg(), encoding="utf-8", newline="\n")
    # Phones' home screens fill see-through icons with black, so this one has white behind it.
    picture(180, margin=0.08, background="#ffffff").convert("RGB").save(IMAGES / "icon.png", optimize=True)

    # The program's icon, drawn once for each size Windows asks for.
    sizes = [256, 128, 64, 48, 40, 32, 24, 20, 16]
    drawn = [picture(s) for s in sizes]
    drawn[0].save(ROOT / "resources/Aerowright.ico", sizes=[(s, s) for s in sizes], append_images=drawn[1:])
    small = [i for i in drawn if i.width in (48, 32, 16)]
    small[0].save(ROOT / "website/favicon.ico", sizes=[i.size for i in small], append_images=small[1:])


if __name__ == "__main__":
    main()
