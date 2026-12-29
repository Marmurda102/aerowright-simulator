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
    return str(text).replace("-", "\u2212")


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


def graph(name, title, xlabel, ylabel, xlim, ylim, line=None, dots=None, measured="Measured", ours="Aerowright", place="best", extra=None):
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
    return f'<img src="images/graphs/{name}.png" width="1400" height="920" loading="lazy" alt="Graph: {title}">'


def table(head, rows):
    h = "".join(f"<th>{c}</th>" for c in head)
    b = "\n".join("<tr>" + "".join(f"<td>{minus(c)}</td>" for c in r) + "</tr>" for r in rows)
    return f'<div class="scroll"><table>\n<thead><tr>{h}</tr></thead>\n<tbody>\n{b}\n</tbody></table></div>'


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
full = (graph("naca-0012-lift", "NACA 0012, Reynolds number 6 million", PITCH, CL, (-5, 20), (-0.6, 1.8),
              [(p[0], p[1]) for p in c12], [(a, l) for a, l, _ in ladson], "Ladson, NASA (1988)", place="upper left")
        + graph("naca-0012-drag", "NACA 0012, Reynolds number 6 million", CL, CD, (-1.4, 1.4), (0, 0.016),
                [(p[1], p[2]) for p in rising], abbott, "Abbott and von Doenhoff (1959)", place="lower right"))

# ---------------------------------------------------------------- NACA 2415, model size

small_lift = numbers("naca2415_uiuc_lift.csv")
small_drag = numbers("naca2415_uiuc.csv")
key_of = {59700: "2415@59.7k", 100600: "2415@100.6k", 200600: "2415@200.6k", 301100: "2415@301.1k"}
UIUC = "University of Illinois (1996)"


def small(re_lift, re, name, tag):
    c = OURS["sections"][key_of[re]]
    title = f"NACA 2415, Reynolds number {name}"
    return (graph(f"naca-2415-lift-{tag}", title, PITCH, CL, (-7, 20), (-0.6, 1.5), [(p[0], p[1]) for p in c],
                  [(a, l) for r, a, l in small_lift if r == re_lift], UIUC, place="lower right")
            + graph(f"naca-2415-drag-{tag}", title, PITCH, CD, (-7, 13), (0, 0.045), [(p[0], p[2]) for p in c if p[0] <= 13],
                    [(a, d) for r, a, _, d in small_drag if r == re], UIUC, place="upper left"))


small_gap, small_cd = {}, {}
for re, key in key_of.items():
    c, pts = OURS["sections"][key], [(a, l, d) for r, a, l, d in small_drag if r == re]
    small_gap[re] = mean(abs(at(c, a) - l) for a, l, _ in pts)
    small_cd[re] = mean(100 * (at(c, a, 0, 2) / d - 1) for a, _, d in pts)
model = small(302500, 301100, "300,000", "300k") + small(101100, 100600, "100,000", "100k")

# ---------------------------------------------------------------- tapered wings

wings = numbers("naca_tn_1270.csv")
curve1 = OURS["tn1270"][0]["curve"]
wing_drag = numbers("naca_tn_1270_wing1_drag.csv")
wing_cd = mean(100 * (at(curve1, l, 1, 2) / d - 1) for l, d in wing_drag if 0.1 <= l <= 1.0)
TAPERED = "Tapered wing, aspect ratio 8, Reynolds number 4.3 million"
whole = (graph("tapered-wing-lift", TAPERED, PITCH, CL, (-6, 24), (-0.4, 1.8), [(p[0], p[1]) for p in curve1],
               numbers("naca_tn_1270_wing1_lift.csv"), "NACA TN 1270 (1947)", place="lower right")
         + graph("tapered-wing-drag", TAPERED, CL, CD, (-0.2, 1.6), (0, 0.15), [(p[1], p[2]) for p in curve1 if p[1] <= 1.55 and p[0] < 21],
                 wing_drag, "NACA TN 1270 (1947)", place="upper left"))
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


many = (graph("airfoils-most-lift", "Maximum lift coefficient, Reynolds number 3 million", "Measured, NACA Report 460 (1933)", "Aerowright",
              (0.8, 2.1), (0.8, 2.1), dots=[(m[0], o["wing"]["most"]) for _, m, o in report], measured="Airfoil", place="upper left", extra=exact)
        + graph("airfoils-lift-slope", "Lift-curve slope", "Airfoil thickness (% of chord)", "Difference from measured (%)",
                (4, 27), (-15, 35), dots=[(int(n[2:]), 100 * (o["section"]["slope"] / m[3] - 1)) for n, m, o in report],
                measured="Airfoil", place="upper left", extra=none_off))


def off(lo, hi, part, key, i):
    return mean(100 * (o[part][key] / m[i] - 1) for n, m, o in report if lo <= int(n[2:]) <= hi)


# ---------------------------------------------------------------- sweep

DATCOM = [(0, .90), (10, .87), (20, .835), (30, .795), (40, .735)]  # figure 4.1.3.4-21, rounded airfoils
sweep = OURS["sweep"]
swept = graph("swept-wings", "Maximum lift of a swept wing", "Leading-edge sweep (degrees)", "Maximum lift (% of unswept)", (0, 42), (60, 105),
              [(a, 100 * l / sweep[0][1]) for a, l in sweep], [(a, 100 * v / .90) for a, v in DATCOM], "USAF DATCOM (1978)", place="lower left")

# ---------------------------------------------------------------- page

glance = table(["Case", "Lift", "Drag"], [
    ["NACA 0012, Reynolds number 6 million", f"Coefficient within {lift_gap:.2f} up to 12°; maximum {signed(100 * (top12[1] / most12 - 1))}", signed(drag_gap)],
    ["NACA 2415, Reynolds number 200,000 to 300,000", f"Coefficient within {max(small_gap[200600], small_gap[301100]):.2f} on average",
     f"{signed(small_cd[200600])} to {signed(small_cd[301100])}"],
    ["NACA 2415, Reynolds number 60,000 to 100,000", f"Coefficient within {max(small_gap[59700], small_gap[100600]):.2f} on average",
     f"{signed(small_cd[59700])} to {signed(small_cd[100600])}"],
    ["Tapered wings, root thickness up to 16%", f"Maximum {signed(min(usual))} to {signed(max(usual))}".replace("+2% to +2%", "+2%"), signed(wing_cd)],
    ["Tapered wings, root thickness 18 to 24%", f"Maximum {signed(min(thick))} to {signed(max(thick))}", "Low"],
    ["68 airfoils, thickness 9 to 15%", f"Maximum {signed(off(9, 15, 'wing', 'most', 0))}; slope {signed(off(9, 15, 'section', 'slope', 3))}", "Not compared"],
])
live = table(["Case", "Published", "Aerowright"], [
    ["Cylinder in a channel, steady: drag coefficient", "5.57 to 5.59", "5.60"],
    ["Cylinder in a channel, vortex shedding: maximum drag coefficient", "3.22 to 3.24", "3.26"],
    ["Cylinder in a channel, vortex shedding: Strouhal number", "0.295 to 0.305", "0.302"],
    ["Cylinder in a square duct: drag coefficient", "6.05 to 6.25", "6.22"],
    ["Sphere, Reynolds number 100: drag coefficient", "1.09", "1.14"],
    ["NACA 0012, Reynolds number 1,000: drag coefficient", "0.119", "0.120"],
])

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
<div class="page-top"><div class="bar"><a class="name" href="index.html"><picture><source media="(max-width: 560px)" srcset="images/icon.svg" width="38" height="38"><img src="images/logo.svg" alt="Aerowright" width="207" height="38"></picture></a><nav><a href="download.html">Download</a><a href="documentation.html">Documentation</a><a href="validation.html" aria-current="page">Validation</a><a href="about.html">About</a></nav></div></div>
<main class="report">
<h1>Validation</h1>
<p>Percentages are the difference from the measured value.</p>
{glance}

<h2>NACA 0012</h2>
<div class="graphs">{full}</div>

<h2>NACA 2415</h2>
<div class="graphs">{model}</div>

<h2>Tapered wings</h2>
<div class="graphs">{whole}</div>
{wing_table}

<h2>68 airfoils</h2>
<div class="graphs">{many}</div>
<p>Drag is not compared: the Report 460 tunnel was turbulent and measured too much of it.</p>

<h2>Swept wings</h2>
<div class="graphs">{swept}</div>

<h2>Live air</h2>
{live}
<p>Live air shows the flow at low Reynolds numbers. Lift and drag in the wind tunnel do not come from it.</p>

<h2>Calibration</h2>
<p>The stall was fitted to published data for the NACA 0012, 2412, 2415 and 4412 at Reynolds numbers of 3 to 9 million, and the effect of sweep to DATCOM. Agreement there is not independent. Lift below the stall, drag and low Reynolds numbers were not fitted.</p>

<h2>Limitations</h2>
<ul>
<li>Lift is too high for airfoils 18% thick or more.</li>
<li>Maximum lift is too high for airfoils about 6% thick.</li>
<li>Drag is typically 5 to 15% low, and lower still below a Reynolds number of 100,000.</li>
<li>Vortex lift on delta wings is not modelled.</li>
<li>Transonic and supersonic flow is not modelled.</li>
<li>Complete aircraft have not been compared with measurements.</li>
</ul>

<h2>Sources</h2>
<ul>
<li>Ladson, NASA TM 4074 (1988), and Abbott and von Doenhoff, <i>Theory of Wing Sections</i> (1959), from <a href="https://tmbwg.github.io/turbmodels/naca0012_val.html">NASA's Turbulence Modeling Resource</a>.</li>
<li>Selig, Lyon, Giguère, Ninham and Guglielmo, <i>Summary of Low-Speed Airfoil Data, Vol. 2</i>, SoarTech Publications (1996). This data was produced under the UIUC Low-Speed Airfoil Test program (<a href="https://m-selig.ae.illinois.edu/pd.html">data and terms</a>).</li>
<li>Neely, Bollech, Westrick and Graham, <a href="https://ntrs.nasa.gov/citations/19930081871">NACA TN 1270</a> (1947). Points digitised from figure 4(a).</li>
<li>Jacobs, Ward and Pinkerton, <a href="https://ntrs.nasa.gov/citations/19930091108">NACA Report 460</a> (1933).</li>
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
