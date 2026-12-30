"""Builds the documentation, website/downloads/Aerowright-<version>-documentation.pdf, from docs/documentation/documentation.typ.

    python tools/make-documentation.py             typeset the PDF
    python tools/make-documentation.py --data      work out the presets table again (build aerowright_documentation_data first)
    python tools/make-documentation.py --figures   take every figure again from build/release/Aerowright.exe
    python tools/make-documentation.py --figures side,live    only these
    python tools/make-documentation.py --pages     also draw each page as a PNG in build/documentation-pages, to look over

Needs: pip install typst pymupdf pillow. The text is set in Windows' Arial.
"""

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "docs" / "documentation"
FIGURES = SOURCE / "figures"
SHOTS = ROOT / "build" / "documentation-shots"
APP = ROOT / "build" / "release" / "Aerowright.exe"
VERSION = re.search(r'app-version = "([^"]+)"', (SOURCE / "style.typ").read_text(encoding="utf-8"))[1]
RELEASE = re.fullmatch(r"[0-9.]+", VERSION)  # a test version (-rc1) stays off the website
OUTPUT = ROOT / ("website/downloads" if RELEASE else "build") / f"Aerowright-{VERSION}-documentation.pdf"

PLANE = ["--template-wing", "11"]  # light plane, high wing, with its wing
WING = ["--template", "0"]         # tapered wing
SCROLL = ["--wheel", "-30"]
EDITOR = []                        # designs open in the 3D editor
TUNNEL = ["--panel", "Wind Tunnel"]
PICTURE = (379, 150, 1380, 659)    # the wind tunnel's picture in a 1924 x 1170 window
SECTION = (380, 150, 1379, 690)    # the same, Airfoil section, without its caption
CENTRE = (367, 28, 1393, 1140)     # the wind tunnel or the 3D editor
RIGHT = (1394, 28, 1924, 1140)     # the graphs, or a panel opened in their place

# name: (the app's options, the part of the window to keep: left, top, right, bottom)
FIGURE_LIST = {
    "home": (["--home"], None),
    "start": (["--home-card", "5"], (280, 20, 1644, 1110)),
    "settings": (["--home-card", "2"], (500, 200, 1424, 820)),
    "main": (PLANE + ["--angle", "4"], None),
    "parts": (PLANE + ["--angle", "4"], (0, 28, 367, 494)),
    "add": (PLANE + EDITOR + ["--angle", "2", "--click", "538,82"], (367, 28, 990, 330)),
    "editor": (PLANE + EDITOR + ["--angle", "2"], CENTRE),
    "handles": (WING + EDITOR + ["--angle", "4"], (400, 215, 1270, 760)),
    "properties-body": (PLANE + ["--angle", "2"], (0, 496, 367, 1140)),
    "properties-wing": (WING + ["--angle", "4"], (0, 496, 367, 1140)),
    "properties-wing-more": (WING + ["--angle", "4", "--click", "60,1040"] + SCROLL, (0, 496, 367, 1140)),
    "view-menu": (PLANE + EDITOR + ["--angle", "2", "--click", "1310,332"], (1303, 326, 1581, 906)),
    "tunnel": (PLANE + TUNNEL + ["--angle", "4"], CENTRE),
    "attached": (WING + TUNNEL + ["--angle", "4"], SECTION),
    "stalled": (WING + TUNNEL + ["--angle", "18"], SECTION),
    "top": (PLANE + TUNNEL + ["--angle", "4", "--airframe-view", "2"], PICTURE),
    "nose": (PLANE + TUNNEL + ["--angle", "8", "--airframe-view", "4"], PICTURE),
    "numbers": (PLANE + TUNNEL + ["--angle", "4"], (372, 666, 1388, 1130)),
    "pitch-graphs": (PLANE + ["--angle", "4"], RIGHT),
    "altitude-test": (PLANE + ["--angle", "2", "--tunnel-test", "altitude"], RIGHT),
    "balance": (PLANE + ["--panel", "Balance"], RIGHT),
    "envelope": (PLANE + ["--panel", "Envelope"], RIGHT),
    "structure": (PLANE + EDITOR + ["--angle", "10", "--panel", "Structure"], (367, 28, 1920, 1140)),
    "span": (PLANE + ["--angle", "4", "--panel", "Lift along span"], RIGHT),
    "cover": (PLANE + TUNNEL + ["--angle", "4"], (379, 150, 1250, 618)),
    "live": (WING + TUNNEL + ["--angle", "6", "--tunnel", "2"], (367, 28, 1393, 800)),
    "results": (PLANE + ["--angle", "2", "--panel", "Results"], RIGHT),
    "plots": (WING + ["--angle", "4", "--panel", "Outlines"], RIGHT),
}
FRAMES = {"live": 5000}  # enough for the air to settle


def take_figures(names):
    from PIL import Image

    SHOTS.mkdir(parents=True, exist_ok=True)
    FIGURES.mkdir(parents=True, exist_ok=True)
    taken = {}  # the same options give the same picture: take it once
    where_file = FIGURES / "figures.json"
    where = json.loads(where_file.read_text(encoding="utf-8")) if where_file.exists() else {}
    for name in names:
        options, crop = FIGURE_LIST[name]
        key = tuple(options)
        if key not in taken:
            shot = SHOTS / f"{name}.png"
            subprocess.run([str(APP), "--screenshot", str(shot), "--frames", str(FRAMES.get(name, 70)), "--fresh-layout",
                            "--size", "2400x1500", "--theme", "light", *options],
                           check=True, timeout=600, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            taken[key] = shot
        image = Image.open(taken[key]).convert("RGB")
        if image.size != (1924, 1170):
            sys.exit(f"{name}: the window came out {image.size}, but the crops are for 1924 x 1170")
        box = crop or (0, 0, *image.size)
        cut = image.crop(box)
        photo = name in ("home", "start", "settings")  # the sky: far smaller as a JPEG
        file = FIGURES / f"{name}.{'jpg' if photo else 'png'}"
        cut.save(file, **({"quality": 90} if photo else {"optimize": True}))
        where[name] = {"file": file.name, "x": box[0], "y": box[1], "w": cut.width, "h": cut.height}
        print(f"{name}: {file.stat().st_size // 1024} KB")
    where_file.write_text(json.dumps(where, indent=1, sort_keys=True) + "\n", encoding="utf-8", newline="\n")


def export_data():
    tool = ROOT / "build" / "release" / "tests" / "aerowright_documentation_data.exe"
    data = json.loads(subprocess.run([str(tool)], check=True, capture_output=True, timeout=300).stdout.decode("utf-8"))
    (SOURCE / "presets.json").write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8", newline="\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--figures", nargs="?", const="all")
    parser.add_argument("--data", action="store_true")
    parser.add_argument("--pages", action="store_true")
    args = parser.parse_args()
    if args.figures:
        take_figures(list(FIGURE_LIST) if args.figures == "all" else args.figures.split(","))
    if args.data:
        export_data()

    import typst

    typst.compile(str(SOURCE / "documentation.typ"), output=str(OUTPUT), root=str(ROOT), font_paths=["C:/Windows/Fonts"])

    import pymupdf

    with pymupdf.open(OUTPUT) as pdf:
        print(f"{OUTPUT.relative_to(ROOT)}: {len(pdf)} pages, {OUTPUT.stat().st_size / 1e6:.1f} MB")
        if args.pages:
            folder = ROOT / "build" / "documentation-pages"
            folder.mkdir(parents=True, exist_ok=True)
            for old in folder.glob("page-*.png"):
                old.unlink()
            for i, page in enumerate(pdf, 1):
                page.get_pixmap(dpi=100).save(folder / f"page-{i:02d}.png")


if __name__ == "__main__":
    main()
