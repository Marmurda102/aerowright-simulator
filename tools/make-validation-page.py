"""Builds website/validation.html and its graphs: Aerowright next to real wind tunnel tests.

    cmake --build --preset release --target aerowright_accuracy
    build/release/tests/aerowright_accuracy.exe > build/curves.json
    python tools/make-validation-page.py      (needs matplotlib)

The measured points come from tests/data, our curves from build/curves.json, and
every number in the text is worked out here from those two. The Live air numbers
are from Aerowright.exe --validate lbm.
"""
import json
import pathlib
import re as regex
import statistics
import tempfile

import matplotlib
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

import website_parts

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib import font_manager  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
SITE = ROOT / "website"
GRAPHS = SITE / "images/graphs"
DOCUMENT = ROOT / "docs/documentation/figures"
IN_DOCUMENT = {"naca-0012-lift", "naca-0012-drag", "tapered-wing-lift", "tapered-wing-drag"}
GRAPHS.mkdir(parents=True, exist_ok=True)
OURS = json.loads((ROOT / "build/curves.json").read_text())


def data(name):
    lines = (ROOT / "tests/data" / name).read_text().splitlines()
    return [line.split(",") for line in lines if line and not line.startswith("#")]


def numbers(name):
    return [[float(x) for x in row] for row in data(name)]


def at(curve, x, i=0, j=1):
    """The curve's column j where column i passes x (first crossing)."""
    for a, b in zip(curve, curve[1:]):
        if a[i] <= x <= b[i] and b[i] != a[i]:
            return a[j] + (x - a[i]) / (b[i] - a[i]) * (b[j] - a[j])
    return None


def mean(values):
    return statistics.mean(values)


def signed(percent):
    return f"{percent:+.0f}%".replace("-", "\u2212") if round(percent) else "0%"


def minus(text):
    return regex.sub(r"-(?=\d)", "\u2212", str(text))


# ---------------------------------------------------------------- graphs

def add_typeface():
    """The website's typeface in the two weights the graphs need (matplotlib cannot vary a font's weight)."""
    for weight in (400, 700):
        font = instancer.instantiateVariableFont(TTFont(SITE / "fonts/source-sans-3.woff2"), {"wght": weight})
        font.flavor = None
        font["OS/2"].usWeightClass = weight
        file = pathlib.Path(tempfile.gettempdir()) / f"aerowright-graphs-{weight}.ttf"
        font.save(file)
        font_manager.fontManager.addfont(file)
    ours = [f for f in font_manager.fontManager.ttflist if "aerowright-graphs" in f.fname]
    font_manager.fontManager.ttflist = [f for f in font_manager.fontManager.ttflist if f not in ours] + ours
    return ours[0].name


TYPEFACE = add_typeface()
plt.rcParams.update({
    "font.size": 11, "axes.titlesize": 12.5, "axes.titleweight": "bold", "axes.linewidth": 0.9,
    "xtick.direction": "in", "xtick.major.pad": 7, "ytick.major.pad": 6, "ytick.direction": "in", "xtick.top": True, "ytick.right": True, "xtick.minor.visible": True,
    "ytick.minor.visible": True, "axes.grid": True, "grid.color": "#d4d7dc", "grid.linewidth": 0.6, "axes.axisbelow": True,
    "legend.frameon": True, "legend.edgecolor": "#8a8f98", "legend.fancybox": False, "legend.framealpha": 1, "axes.unicode_minus": True,
})
BLUE = "#1f5fae"


def graph(name, title, xlabel, ylabel, xlim, ylim, line=None, dots=None, measured="Measured", ours="Aerowright", place="best", extra=None, note=""):
    """note: under the graph, what it shows and what its error is."""
    # The website has its own typeface; the documentation keeps Arial.
    targets = [([TYPEFACE, "Arial"], GRAPHS)] + ([(["Arial"], DOCUMENT)] if name in IN_DOCUMENT else [])
    for typeface, folder in targets:
        plt.rcParams["font.family"] = typeface
        fig, ax = plt.subplots(figsize=(7, 4.6), dpi=200)
        if line:
            ax.plot([p[0] for p in line], [p[1] for p in line], color=BLUE, linewidth=1.8, label=ours, zorder=3)
        if dots:
            ax.plot([p[0] for p in dots], [p[1] for p in dots], "o", markersize=5, markerfacecolor="white", markeredgecolor="black",
                    markeredgewidth=1.1, label=measured, zorder=4)
        if extra:
            extra(ax)
        ax.set(title=title, xlabel=xlabel, ylabel=ylabel, xlim=xlim, ylim=ylim)
        ax.legend(loc=place)
        fig.tight_layout()
        fig.savefig(folder / f"{name}.png")
        plt.close(fig)
    return (f'<figure><img src="images/graphs/{name}.png" width="1400" height="920" loading="lazy" alt="Graph: {title}">'
            f"<figcaption>{minus(note)}</figcaption></figure>")


def error(what, percent):
    """The last line of a note: what the percent error is of, and which way it goes."""
    way = "" if round(percent) == 0 else " (too low)" if percent < 0 else " (too high)"
    return f"<b>{what}: {signed(percent)}{way}.</b>"


def table(head, rows):
    h = "".join(f"<th>{c}</th>" for c in head)
    b = "\n".join("<tr>" + "".join(f"<td>{minus(c)}</td>" for c in r) + "</tr>" for r in rows)
    return f'<div class="scroll"><table>\n<thead><tr>{h}</tr></thead>\n<tbody>\n{b}\n</tbody></table></div>'


def lift_error(curve, points, below):
    return mean(abs(at(curve, a) - l) for a, l in points if curve[0][0] <= a < below)


PITCH, CL, CD = "Pitch (degrees)", "Lift coefficient", "Drag coefficient"

# ---------------------------------------------------------------- NACA 0012, full size

c12 = OURS["sections"]["0012"]
ladson = sorted(numbers("naca0012_ladson.csv"))
abbott = numbers("naca0012_abbott_drag.csv")
top12 = max(c12, key=lambda p: p[1])
rising = [p for p in c12 if -16 <= p[0] <= 15.5]
lift_gap = max(abs(at(c12, a) - l) for a, l, _ in ladson if a < 12.5)
drag_gap = mean(100 * (at(rising, l, 1, 2) / d - 1) for l, d in abbott if l >= 0)
most12, at12 = max((l, a) for a, l, _ in ladson)
full = (graph("naca-0012-lift", "NACA 0012: lift at each pitch", PITCH, CL, (-5, 20), (-0.6, 1.8),
              [(p[0], p[1]) for p in c12], [(a, l) for a, l, _ in ladson], "Measured, NASA (1988)", place="upper left",
              note=f"How much the airfoil lifts as it is pitched up. Up to 12° the line is never more than {lift_gap:.2f} from a point. "
                   + error("Error in maximum lift, the top of the curve", 100 * (top12[1] / most12 - 1)))
        + graph("naca-0012-drag", "NACA 0012: drag at each amount of lift", CL, CD, (-1.4, 1.4), (0, 0.016),
                [(p[1], p[2]) for p in rising], abbott, "Measured, Abbott and von Doenhoff (1959)", place="lower right",
                note="How much drag comes with each amount of lift. " + error("Average error in drag at the same lift", drag_gap)))

# ---------------------------------------------------------------- NACA 2415, model size

small_lift = numbers("naca2415_uiuc_lift.csv")
small_drag = numbers("naca2415_uiuc.csv")
key_of = {59700: "2415@59.7k", 100600: "2415@100.6k", 200600: "2415@200.6k", 301100: "2415@301.1k"}
UIUC = "Measured, University of Illinois (1996)"


small_gap, small_cd = {}, {}
for re, key in key_of.items():
    c, pts = OURS["sections"][key], [(a, l, d) for r, a, l, d in small_drag if r == re]
    small_gap[re] = mean(abs(at(c, a) - l) for a, l, _ in pts)
    small_cd[re] = mean(100 * (at(c, a, 0, 2) / d - 1) for a, _, d in pts)
def small(re_lift, re, name, tag):
    c = OURS["sections"][key_of[re]]
    title = f"NACA 2415, Reynolds number {name}: "
    return (graph(f"naca-2415-lift-{tag}", title + "lift at each pitch", PITCH, CL, (-7, 20), (-0.6, 1.5), [(p[0], p[1]) for p in c],
                  [(a, l) for r, a, l in small_lift if r == re_lift], UIUC, place="lower right",
                  note=f"Average distance between the line and the points, up to 10°: {lift_error(c, [(a, l) for r, a, l in small_lift if r == re_lift], 10):.2f}. "
                       + error("Error in maximum lift", 100 * (max(p[1] for p in c) / max(l for r, _, l in small_lift if r == re_lift) - 1)))
            + graph(f"naca-2415-drag-{tag}", title + "drag at each pitch", PITCH, CD, (-7, 13), (0, 0.045), [(p[0], p[2]) for p in c if p[0] <= 13],
                    [(a, d) for r, a, _, d in small_drag if r == re], UIUC, place="upper left",
                    note=error("Average error in drag at the same pitch", small_cd[re])))


model = small(302500, 301100, "300,000", "300k") + small(101100, 100600, "100,000", "100k")

# ---------------------------------------------------------------- tapered wings

wings = numbers("naca_tn_1270.csv")
curve1 = OURS["tn1270"][0]["curve"]
wing_drag = numbers("naca_tn_1270_wing1_drag.csv")
wing_cd = mean(100 * (at(curve1, l, 1, 2) / d - 1) for l, d in wing_drag if 0.1 <= l <= 1.0)
whole = (graph("tapered-wing-lift", "Tapered wing: lift at each pitch", PITCH, CL, (-6, 24), (-0.4, 1.8), [(p[0], p[1]) for p in curve1],
               numbers("naca_tn_1270_wing1_lift.csv"), "Measured, NACA TN 1270 (1947)", place="lower right",
               note=error("Error in maximum lift, the top of the curve", 100 * (OURS["tn1270"][0]["summary"]["most"] / wings[0][11] - 1)))
         + graph("tapered-wing-drag", "Tapered wing: drag at each amount of lift", CL, CD, (-0.2, 1.6), (0, 0.15), [(p[1], p[2]) for p in curve1 if p[1] <= 1.55 and p[0] < 21],
                 wing_drag, "Measured, NACA TN 1270 (1947)", place="upper left",
                 note=error("Average error in drag at the same lift", wing_cd)))
wing_rows, usual, thick = [], [], []
for m, o in zip(wings, OURS["tn1270"]):
    s = o["summary"]
    lift_off, ld_off = 100 * (s["most"] / m[11] - 1), 100 * (s["ld"] / m[8] - 1)
    (usual if m[2] <= 16 else thick).append(lift_off)
    wing_rows.append([f"{m[1]:.0f}", f"{m[2]:g}%", f"{m[11]:.2f}", f"{s['most']:.2f}", signed(lift_off), f"{m[8]:.1f}", f"{s['ld']:.1f}", signed(ld_off)])
wing_table = table(["Aspect ratio", "Root thickness", "Maximum lift, measured", "Aerowright", "Difference", "Maximum lift / drag, measured", "Aerowright",
                    "Difference"], wing_rows)

# ---------------------------------------------------------------- 68 airfoils

report = [(r[0], [float(x) for x in r[1:]], OURS["report460"][r[0]]) for r in data("naca_report_460.csv")]


def exact(ax):
    ax.plot([0.8, 2.1], [0.8, 2.1], color="#555", linewidth=1.1, linestyle=(0, (6, 4)), label="Exact match", zorder=2)


def none_off(ax):
    ax.axhline(0, color="#555", linewidth=1.1, linestyle=(0, (6, 4)), label="Exact match", zorder=2)


def off(lo, hi, part, key, i):
    return mean(100 * (o[part][key] / m[i] - 1) for n, m, o in report if lo <= int(n[2:]) <= hi)


many = (graph("airfoils-most-lift", "Maximum lift coefficient of 68 airfoils", "Measured, NACA Report 460 (1933)", "Calculated by Aerowright",
              (0.8, 2.1), (0.8, 2.1), dots=[(m[0], o["wing"]["most"]) for _, m, o in report], measured="One airfoil", place="upper left", extra=exact,
              note="Each airfoil is placed by its measured maximum lift (across) and Aerowright's (up). On the dashed line the two are equal. Below it, Aerowright is too low. "
                   + error("Average error in maximum lift, airfoils 9 to 15% thick", off(9, 15, "wing", "most", 0)))
        + graph("airfoils-lift-slope", "Error in the lift gained per degree of pitch", "Airfoil thickness (% of chord)", "Aerowright above or below the measurement (%)",
                (4, 27), (-15, 35), dots=[(int(n[2:]), 100 * (o["section"]["slope"] / m[3] - 1)) for n, m, o in report],
                measured="One airfoil", place="upper left", extra=none_off,
                note="For each airfoil: how much too fast (above 0) or too slowly (below 0) its lift grows with pitch in Aerowright. "
                     + error("Average error in lift per degree, airfoils 9 to 15% thick", off(9, 15, "section", "slope", 3))))


# ---------------------------------------------------------------- sweep

DATCOM = [(0, .90), (10, .87), (20, .835), (30, .795), (40, .735)]  # figure 4.1.3.4-21, rounded airfoils
sweep = OURS["sweep"]
swept = graph("swept-wings", "Maximum lift against sweep", "Leading-edge sweep (degrees)", "Maximum lift (% of unswept)", (0, 42), (60, 105),
              [(a, 100 * l / sweep[0][1]) for a, l in sweep], [(a, 100 * v / .90) for a, v in DATCOM], "Published, USAF DATCOM (1978)", place="lower left",
              note="The most lift a swept wing makes, as a share of the same wing without sweep.")

# ---------------------------------------------------------------- complete aircraft

PLANES = OURS["aircraft"]
MOMENT = "Pitching moment coefficient"


def slope(points, j):
    """Slope of column j against pitch from -4 to 8.4 degrees."""
    pts = [(p[0], p[j]) for p in points if -4.1 <= p[0] <= 8.4]
    mx, my = mean(p[0] for p in pts), mean(p[1] for p in pts)
    return sum((x - mx) * (y - my) for x, y in pts) / sum((x - mx) ** 2 for x, _ in pts)


def plane(key, file, title, source, x, tag):
    real, bare = numbers(f"{file}_complete.csv"), [[a, l, 0, m] for a, l, m in numbers(f"{file}_no_tail.csv")]
    c, c_bare = PLANES[key], PLANES[key + "NoTail"]
    # ours at the measured angles, so both slopes come from the same points
    ours, ours_bare = ([[r[0]] + [at(k, r[0], 0, j) for j in (1, 2, 3)] for r in rows] for k, rows in ((c, real), (c_bare, bare)))

    def no_tail(ax):
        ax.plot([p[0] for p in c_bare], [p[3] for p in c_bare], color=BLUE, linewidth=1.8, linestyle=(0, (5, 3)), label="Aerowright, no tail", zorder=3)
        ax.plot([p[0] for p in bare], [p[3] for p in bare], "s", markersize=5, markerfacecolor="white", markeredgecolor="black", markeredgewidth=1.1,
                label="Measured, no tail", zorder=4)

    lift = 100 * (slope(ours, 1) / slope(real, 1) - 1)
    low = [100 * (at(c, p[1], 1, 2) / p[2] - 1) for p in real if 0.1 <= p[1] <= 1.0]
    margins = [-100 * slope(k, 3) / slope(k, 1) for k in (real, ours)]
    tail = 100 * ((slope(ours, 3) - slope(ours_bare, 3)) / (slope(real, 3) - slope(bare, 3)) - 1)
    top = 100 * (max(p[1] for p in ours) / max(p[1] for p in real) - 1)  # over the measured pitches
    high = mean(abs(o[1] - r[1]) for o, r in zip(ours, real) if r[0] <= 11)
    values = [[at(k, 4), max(p[1] for p in m), at(k, 0.5, 1, 2)] for k, m in ((real, real), (c, ours))]
    balance = [next(a[0] + (b[0] - a[0]) * a[3] / (a[3] - b[3]) for a, b in zip(k, k[1:]) if a[3] >= 0 > b[3]) for k in (real, ours)]
    graphs = [graph(f"{tag}-lift", f"{title}: lift at each pitch", PITCH, CL, x, (-0.4, 1.8), [(p[0], p[1]) for p in c], [(p[0], p[1]) for p in real], source, place="upper left",
                    note=f"Average distance between the line and the points, up to 11°: {high:.2f}. " + error("Error in maximum lift", top)),
              graph(f"{tag}-drag", f"{title}: drag at each pitch", PITCH, CD, x, (0, 0.4), [(p[0], p[2]) for p in c], [(p[0], p[2]) for p in real], source, place="upper left",
                    note=error("Average error in drag at the same lift", mean(low)) + " (The graph shows drag at the same pitch.)"),
              graph(f"{tag}-moment", f"{title}: pitching moment at each pitch", PITCH, MOMENT, x, (-0.5, 0.5), [(p[0], p[3]) for p in c], [(p[0], p[3]) for p in real], source,
                    place="upper right", extra=no_tail, note="The steeper the line falls, the more stable the aircraft. " + error("Error in how much the tail steepens it", tail))]
    return graphs, {"lift": lift, "high": high, "top": top, "drag": mean(low), "tail": tail, "margins": margins, "balance": balance, "values": values}


twin_graphs, twin = plane("twin", "nasa_tn_d4983", "Light twin", "Measured, NASA (1969)", (-5, 20), "light-twin")
single_graphs, single = plane("single", "nasa_tn_d5857", "Light single", "Measured, NASA (1970)", (-5, 23), "light-single")
swept_rows = numbers("naca_report_1096.csv")
swept_pairs = [(r[4], o[0]) for r, o in zip(swept_rows, PLANES["swept"])]
swept_gaps = [100 * abs(o[0] - r[4]) / o[1] for r, o in zip(swept_rows, PLANES["swept"])]
swept_gap, swept_most = mean(swept_gaps), max(swept_gaps)


def exact_slope(ax):
    ax.plot([-0.022, 0.008], [-0.022, 0.008], color="#555", linewidth=1.1, linestyle=(0, (6, 4)), label="Exact match", zorder=2)


tails = graph("swept-tails", "Pitching moment gained per degree of pitch", "Measured, NACA Report 1096 (1952)", "Calculated by Aerowright", (-0.022, 0.008), (-0.022, 0.008),
              dots=swept_pairs, measured="One model", place="upper left", extra=exact_slope,
              note="On the dashed line the two are equal. The lower a point, the more stable that model. "
                   + f"<b>Average difference in stability margin: {swept_gap:.0f}% of the chord.</b>")


def pair(p, k):
    lift4, most, drag = p["values"][k]
    return [f"{lift4:.2f}", f"{most:.2f}", f"{drag:.3f}", f"{p['margins'][k]:.0f}% of chord", f"{p['balance'][k]:.1f}°"]


plane_table = table(["", "Light twin, measured", "Aerowright", "Light single, measured", "Aerowright"], [
    list(row) for row in zip(["Lift coefficient at 4° pitch", "Maximum lift coefficient", "Drag coefficient at a lift coefficient of 0.5", "Stability margin",
                              "Pitch at which it balances"], pair(twin, 0), pair(twin, 1), pair(single, 0), pair(single, 1))])
print("aircraft:", twin, single, f"swept model within {swept_gap:.1f}% chord on average")

# ---------------------------------------------------------------- page



# ---------------------------------------------------------------- Wing bending

hung = numbers("pazy_wing_bending.csv")
pazy = OURS["bending"]["pazy"]
bend_errors = [100 * (at(pazy, m) / d - 1) for m, d in hung]
bend_graph = graph("wing-bending", "How far the tip of a 0.55 m wing moves", "Weight on the tip (kg)", "Tip moves (% of the wing's length)", (0, 3.2), (0, 60),
                   line=pazy, dots=[(m, d) for m, d in hung], measured="Measured, AIAA Journal (2022)", place="upper left",
                   note=error("Average error in the tip's movement", mean(bend_errors)))
bend_mean, bend_first, bend_last = mean(bend_errors), bend_errors[0], bend_errors[-1]
airliner_rows = []
for name, load, measured, ours in OURS["bending"]["airliners"]:
    more = "A350" in name  # Airbus gives only a lower bound
    airliner_rows.append([name.replace("-", "&#45;"), f"{load:.2f}", ("more than " if more else "") + f"{measured:.1f} m", f"{ours:.1f} m", "Not known" if more else signed(100 * (ours / measured - 1))])
bend_table = table(["Aircraft", "Load (times the highest in service)", "Factory test", "Aerowright", "Difference"], airliner_rows)


def most_error(curve, points):
    return signed(100 * (max(p[1] for p in curve) / max(l for _, l in points) - 1))


def span_of(low, high):
    return signed(low) if signed(low) == signed(high) else f"{signed(low)} to {signed(high)}"


s300, s100 = ([(a, l) for r, a, l in small_lift if r == re] for re in (302500, 101100))
c300, c100 = OURS["sections"]["2415@301.1k"], OURS["sections"]["2415@100.6k"]
wing_lift = numbers("naca_tn_1270_wing1_lift.csv")
slope68, most68 = off(9, 15, "section", "slope", 3), off(9, 15, "wing", "most", 0)
glance = table(["Test", "Lift coefficient, average difference", "Error in maximum lift", "Error in drag"], [
    ["Airfoil at full-size speeds (NACA 0012)", f"{lift_error(c12, [(a, l) for a, l, _ in ladson], 12.5):.2f}", signed(100 * (top12[1] / most12 - 1)), signed(drag_gap)],
    ["Airfoil at model-aircraft speeds (NACA 2415, Reynolds number 300,000)", f"{lift_error(c300, s300, 10):.2f}", most_error(c300, s300), signed(small_cd[301100])],
    ["The same, slower (Reynolds number 100,000)", f"{lift_error(c100, s100, 10):.2f}", most_error(c100, s100), signed(small_cd[100600])],
    ["68 airfoils, 9 to 15% thick", f"{signed(slope68)} (per degree)", signed(most68), "Not compared"],
    ["Tapered wings, up to 16% thick", f"{lift_error(curve1, wing_lift, 12.5):.2f}", span_of(min(usual), max(usual)), signed(wing_cd)],
    ["Tapered wings, 18 to 24% thick", "Not compared", span_of(min(thick), max(thick)), "Not compared"],
    ["Complete aircraft, light twin", f"{twin['high']:.2f}", signed(twin["top"]), signed(twin["drag"])],
    ["Complete aircraft, light single", f"{single['high']:.2f}", signed(single["top"]), signed(single["drag"])],
])
terms = table(["Term", "Meaning"], [
    ["Pitch", "The angle between the wing or aircraft and the oncoming air (angle of attack)."],
    ["Lift and drag coefficients", "Lift and drag divided by the wing's area and the pressure of the moving air, so that tests at different sizes and speeds can be compared."],
    ["Maximum lift", "The highest lift coefficient reached. Beyond it the wing stalls. It sets the stall speed."],
    ["Reynolds number", "Size times speed, relative to how thick the air is. About 100,000 for a small model and several million for a light aircraft."],
    ["Stability margin", "How far the balance point is ahead of the point where the aircraft would stop being stable, as a share of the wing's chord (its width from front to back)."],
])
live = table(["Case", "Published", "Aerowright"], [
    ["Cylinder, steady flow: drag coefficient", "5.57 to 5.59", "5.60"],
    ["Cylinder, unsteady flow: maximum drag coefficient", "3.22 to 3.24", "3.26"],
    ["Cylinder, unsteady flow: rate of vortices (Strouhal number)", "0.295 to 0.305", "0.302"],
    ["Cylinder in a square duct, 3D: drag coefficient", "6.05 to 6.25", "6.22"],
    ["Sphere, Reynolds number 100: drag coefficient", "1.09", "1.14"],
    ["NACA 0012, Reynolds number 1,000: drag coefficient", "0.119", "0.120"],
])
drag_low, drag_high = sorted((-twin["drag"], -single["drag"]))
top_low, top_high = sorted((twin["top"], single["top"]))

html = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Aerowright validation</title>
<meta name="description" content="Aerowright compared with published wind tunnel data.">
<link rel="canonical" href="https://aerowright.dev/validation">
<meta property="og:type" content="website">
<meta property="og:title" content="Aerowright validation">
<meta property="og:description" content="Aerowright compared with published wind tunnel data.">
<meta property="og:url" content="https://aerowright.dev/validation">
<meta property="og:image" content="https://aerowright.dev/images/preview.jpg">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="images/icon-small.svg?v=4" type="image/svg+xml">
<link rel="apple-touch-icon" href="images/icon.png?v=5">
<link rel="preload" href="fonts/source-sans-3.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="style.css">
</head>
<body>
<div class="page-top"><div class="bar"><a class="name" href="index.html"><picture><source media="(max-width: 840px)" srcset="images/icon.svg" width="38" height="38"><img src="images/logo.svg" alt="Aerowright" width="246" height="38"></picture></a><nav><a href="download.html">Download</a><a href="documentation.html">Documentation</a><a href="validation.html" aria-current="page">Validation</a><a href="about.html">About</a></nav></div></div>
<main class="report">
<h1>Validation</h1>
<p>Aerowright's results are compared here with published wind tunnel tests, most of them by NASA and its predecessor, NACA. Each airfoil, wing or aircraft was built in Aerowright and run at the same pitch and Reynolds number as the real test. In the graphs, lines are Aerowright and points are measurements, unless the axes say otherwise.</p>

<h2>Summary</h2>
{glance}
<p><b>How the percent error is worked out:</b> Aerowright's value minus the measured value, divided by the measured value. If a real wing has 100 N of drag and Aerowright gives 93 N, the error is \u22127%. A plus sign means Aerowright is too high, a minus sign too low. The text under each graph says what its error is of.</p>
<p>Lift is compared at the same pitch, below the stall, and drag at the same lift or pitch. Differences in lift are given as a lift coefficient, because a percentage means little where lift is close to zero. For scale, most wings here stall at a lift coefficient between 1.2 and 1.6.</p>
<ul>
<li><b>Reliable:</b> lift of airfoils and wings below the stall, up to about 16% thick.</li>
<li><b>Good estimates:</b> their maximum lift and drag above a Reynolds number of about 200,000, the stability of an aircraft, and how far a wing bends.</li>
<li><b>Optimistic:</b> drag and maximum lift of a complete aircraft. The real aircraft has more drag and stalls sooner.</li>
</ul>

<h2>Terms</h2>
{terms}

<h2>Airfoil at full-size speeds</h2>
<p>The NACA 0012 is a symmetric airfoil, 12% as thick as it is long, and one of the most tested shapes in aviation. NASA measured it at a Reynolds number of 6 million, typical of a light aircraft.</p>
<div class="graphs">{full}</div>
<p><b>Result:</b> lift below the stall is almost exact. The stall comes slightly early, and drag is a little low.</p>

<h2>Airfoil at model-aircraft speeds</h2>
<p>At small sizes and low speeds the air close to the surface behaves differently, and drag is harder to predict. The University of Illinois measured the NACA 2415 at the Reynolds numbers of model aircraft and small drones.</p>
<div class="graphs">{model}</div>
<p><b>Result:</b> close at 300,000. The slower the air, the more the drag is underestimated. At a Reynolds number of 60,000 (not shown) it is {-small_cd[59700]:.0f}% too low.</p>

<h2>68 airfoils</h2>
<p>In 1933, NACA published tests of a whole family of airfoils. This comparison shows whether Aerowright holds up across many shapes, not only a few. Each point is one airfoil.</p>
<div class="graphs">{many}</div>
<p><b>Result:</b> lift is a good estimate for airfoils 9 to 15% thick. For thicker ones it grows too fast with pitch. Drag is not compared, because the air in that tunnel was turbulent and raised it.</p>

<h2>Tapered wings</h2>
<p>A complete wing also loses lift and gains drag at its tips. NACA measured seven wings with a 15 ft span. The graphs show the first: aspect ratio 8 and 16% thick at the root.</p>
<div class="graphs">{whole}</div>
{wing_table}
<p><b>Result:</b> maximum lift is close for wings up to 16% thick at the root and too high for thicker ones, where the real flow separates earlier than Aerowright predicts.</p>

<h2>Swept wings</h2>
<p>Sweeping a wing back lowers its maximum lift. The reference is a chart from the US Air Force's design handbook (DATCOM), drawn from many tests.</p>
<div class="graphs">{swept}</div>
<p><b>Result:</b> Aerowright follows the chart, because this effect was taken from it. It confirms that the method works, but it is not independent evidence.</p>

<h2>Complete aircraft</h2>
<p>This is the hardest test, because the body, engines, wing and tail all affect each other. NASA put two real light aircraft in its full-scale tunnel at Langley: a twin-engine and a single-engine aircraft, both with low wings. Both were built in Aerowright from the drawings in the reports and compared with the tests made without propellers.</p>
<div class="graphs">{twin_graphs[0]}{single_graphs[0]}{twin_graphs[1]}{single_graphs[1]}</div>
{plane_table}
<p><b>Lift:</b> the twin's lift is close until it starts to stall. The single's is too high at every pitch. Its airfoils are variants (NACA 4415R and 6410R) whose shape the report does not give, so the standard ones were used. That may be the reason.</p>
<p><b>Drag and stall:</b> at the same lift, drag is {drag_low:.0f} to {drag_high:.0f}% low on average. (The single's drag looks closer in the graph only because its lift is too high at each pitch.) Maximum lift is {top_low:.0f} to {top_high:.0f}% high. Aerowright's aircraft are perfectly smooth. Real ones have gaps, rivets, windows and cooling air, and the flow separates early where the wing meets the body and engines. None of this is modelled.</p>
<p><b>Stability:</b> the margin is within {max(abs(p["margins"][1] - p["margins"][0]) for p in (twin, single)):.0f}% of the chord for both aircraft. The pitch at which they balance is about {min(abs(p["balance"][1] - p["balance"][0]) for p in (twin, single)):.0f} to {max(abs(p["balance"][1] - p["balance"][0]) for p in (twin, single)):.0f}° too low.</p>
<p>The next graphs show the pitching moment, the tendency to turn the nose up (+) or down (\u2212). A line that falls to the right means the aircraft is stable. Without the tail it is nearly flat: the tail provides the stability, and Aerowright predicts its effect to within {max(abs(twin["tail"]), abs(single["tail"])):.0f}%. The tests without a tail were made with the propellers turning at zero thrust.</p>
<div class="graphs">{twin_graphs[2]}{single_graphs[2]}</div>
<p>This comparison also exposed an error. In version 1.0.2 and earlier, drag caused by lift was too low for wings with both dihedral (raised tips) and incidence (a fixed nose-up angle). It was corrected in 1.0.3 and is now covered by an automatic test.</p>

<h2>Stability with different tails</h2>
<p>NACA tested a swept-wing model with bodies of three lengths and tails of different sizes and positions, 20 combinations in all. Each point is one combination. Lower values are more stable.</p>
<div class="graphs">{tails}</div>
<p><b>Result:</b> the stability margin is within {swept_gap:.0f}% of the chord on average and {swept_most:.0f}% at worst. The worst case is the longest body with no tail.</p>

<h2>Wing bending</h2>
<p>Aerowright treats the wing as a beam. The Technion in Israel built a very flexible wing, 0.55 m long, to test this kind of calculation: an aluminium strip with light plastic ribs around it. Weights were hung from its tip and the movement measured.</p>
<div class="graphs">{bend_graph}</div>
<p><b>Result:</b> the error is {bend_first:.0f}% with the smallest weight and {bend_last:.0f}% with the largest, where the tip moves by half the wing's length. Only the metal strip was modelled. The ribs of the real wing make it a little stiffer.</p>
<p>Before an airliner is certified, its wings are bent in the factory to 1.5 times the highest load expected in service. Three of these aircraft were rebuilt from their published span, wing area and mass.</p>
{bend_table}
<p>The structure inside these wings is not published. Aerowright gave each one the lightest spar that is strong enough, so the table shows that the bend is the right size, not that the wing is the same. The exact match for the A380 is partly chance. Its wing broke in this test, at 1.45 times instead of 1.5.</p>

<h2>Live air</h2>
<p>Live air is a separate simulation that moves the air itself, cell by cell. It is used to show the flow, not to calculate the lift and drag above. It is checked against standard cases for this kind of simulation.</p>
{live}

<h2>What was fitted to data</h2>
<p>The point where airfoils stall was tuned with published data for the NACA 0012, 2412, 2415 and 4412 at Reynolds numbers of 3 to 9 million, and the effect of sweep comes from DATCOM. Agreement in those areas is therefore expected. Lift below the stall, drag, low Reynolds numbers, complete aircraft, stability and wing bending were not fitted to any of these tests.</p>

<h2>Limitations</h2>
<ul>
<li>Lift is too high for airfoils 18% thick or more, and maximum lift is too high for airfoils about 6% thick.</li>
<li>Drag of airfoils and wings is typically 5 to 15% low, and lower still below a Reynolds number of 100,000.</li>
<li>For a complete aircraft, low drag makes top speed, climb and glide look better than they are.</li>
<li>The extra lift from vortices on delta wings is not modelled.</li>
<li>Effects near and above the speed of sound are not modelled.</li>
<li>Wings can bend but not twist, buckle or flutter, and the bend does not change the lift.</li>
<li>Aerowright uses NACA four-digit airfoils. The twin and the swept model used other types, which were replaced by the closest four-digit airfoil.</li>
<li>Most points from the older reports were read off printed graphs, to within about 0.01 in lift and 0.003 in drag for the complete aircraft.</li>
</ul>

<h2>Sources</h2>
<ul>
<li>Ladson, NASA TM 4074 (1988), and Abbott and von Doenhoff, <i>Theory of Wing Sections</i> (1959), from <a href="https://tmbwg.github.io/turbmodels/naca0012_val.html">NASA's Turbulence Modeling Resource</a>.</li>
<li>Selig, Lyon, Giguère, Ninham and Guglielmo, <i>Summary of Low-Speed Airfoil Data, Vol. 2</i>, SoarTech Publications (1996). This data was produced under the UIUC Low-Speed Airfoil Test program (<a href="https://m-selig.ae.illinois.edu/pd.html">data and terms</a>).</li>
<li>Neely, Bollech, Westrick and Graham, <a href="https://ntrs.nasa.gov/citations/19930081871">NACA TN 1270</a> (1947). Points digitised from figure 4(a).</li>
<li>Jacobs, Ward and Pinkerton, <a href="https://ntrs.nasa.gov/citations/19930091108">NACA Report 460</a> (1933).</li>
<li>Fink and Freeman, <a href="https://ntrs.nasa.gov/citations/19690007971">NASA TN D-4983</a> (1969), figures 5(a) and 10(a). Shivers, Fink and Ware, <a href="https://ntrs.nasa.gov/citations/19700022370">NASA TN D-5857</a> (1970), figures 4 and 12(a). Lichtenstein, <a href="https://ntrs.nasa.gov/citations/19930092137">NACA Report 1096</a> (1952), figures 9 and 10. Points digitised from the graphs.</li>
<li>Avin, Raveh, Drachinsky, Ben-Shmuel and Tur, <a href="https://doi.org/10.2514/1.J060621">AIAA Journal</a> (2022), values from the reference data of <a href="https://github.com/luizpancini/AeroBeams.jl">AeroBeams.jl</a>. Thickness of the strip from Mertens and others, AIAA 2022-1344.</li>
<li>Factory tests: <a href="https://boeing.mediaroom.com/2010-03-28-Boeing-Completes-Ultimate-Load-Wing-Test-on-787">Boeing 787</a> (2010), <a href="https://www.airframer.com/news/release/24493">Airbus A350</a> (2014) and <a href="https://www.flightglobal.com/ops-safety/2006/02/airbus-a380-test-wing-breaks-just-below-ultimate-load-target/">Airbus A380</a> (2006).</li>
<li>USAF DATCOM (1978), figure 4.1.3.4-21, from <a href="https://www.fzt.haw-hamburg.de/pers/Scholz/HOOU/AircraftDesign_8_HighLift.pdf">HAW Hamburg's aircraft design notes</a>.</li>
<li>Schäfer and Turek, <i>Benchmark computations of laminar flow around a cylinder</i> (1996). Sphere: Schiller and Naumann (1933). NACA 0012 at Reynolds number 1,000: <a href="https://arxiv.org/abs/2006.10487">arXiv 2006.10487</a>.</li>
</ul>
</main>
<footer><div class="in"><nav><a href="index.html">Home</a><a href="download.html">Download</a><a href="documentation.html">Documentation</a><a href="validation.html">Validation</a><a href="about.html">About</a></nav><p class="copyright">© 2026 Marsaad Khan</p></div></footer>
</body>
</html>
"""
(SITE / "validation.html").write_text(website_parts.fill(html, "validation.html"), encoding="utf-8", newline="\n")
print("website/validation.html and", len(list(GRAPHS.glob("*.png"))), "graphs")
