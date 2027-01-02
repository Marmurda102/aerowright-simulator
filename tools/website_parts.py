"""The parts of the website that are the same on every page or change with a release: the links
at the top, the footer, and the frames on the Download and Documentation pages.

    python tools/website_parts.py      (writes them into website/*.html)

The page you are on is left out of the links at the top. make-validation-page.py uses these too.
The releases are the zips in website/downloads, each with its documentation beside it. The newest
is in the frame and the others are under "Previous versions".

The Download buttons give the copies on GitHub, because GitHub counts them. So a version needs its
release on GitHub before the website links to it.
"""
import pathlib
import re

WEBSITE = pathlib.Path(__file__).resolve().parent.parent / "website"
DOWNLOADS = WEBSITE / "downloads"
GITHUB = "https://github.com/MarVitruvian102/aerowright-simulator/releases/download/v{0}/"
PAGES = [("index.html", "Home"), ("download.html", "Download"), ("handbook.html", "Handbook"), ("documentation.html", "Documentation"),
         ("validation.html", "Validation"), ("about.html", "About")]
LEGAL = [("https://github.com/MarVitruvian102/aerowright-simulator", "GitHub"), ("privacy.html", "Privacy Policy"), ("terms.html", "Terms of Use")]


def top(page):
    return "<nav>" + "".join(f'<a href="{to}">{name}</a>' for to, name in PAGES if to != page) + "</nav>"


def footer():
    def links(items):
        return "<ul>" + "".join(f'<li><a href="{to}">{name}</a></li>' for to, name in items) + "</ul>"

    return ('<footer><div class="in">'
            '<a class="name" href="index.html"><img src="images/logo.svg" alt="Aerowright" width="246" height="38"></a>'
            '<p class="copyright">© 2026 <br>Marsaad Khan</p>'
            f'<nav>{links(PAGES)}{links(LEGAL)}</nav></div></footer>')


def releases():
    found = [m[1] for f in DOWNLOADS.glob("*.zip") if (m := re.fullmatch(r"Aerowright-([0-9.]+)-win64\.zip", f.name))]
    return sorted(found, key=lambda v: [int(n) for n in v.split(".")], reverse=True)


def size(name):
    return f"{round((DOWNLOADS / name).stat().st_size / 2**20, 1):g} MB"


NEW_TAB = ' target="_blank" rel="noopener"'  # the PDFs open beside the website


def previous(versions, name, link, more=""):
    items = "".join(f'\n      <li><a href="{link.format(v)}"{more}>{name} {v}</a></li>' for v in versions)
    return ("  <details>\n    <summary>Previous versions</summary>\n    "
            + (f"<ul>{items}\n    </ul>" if items else "<p>None yet.</p>") + "\n  </details>")


def download_frame():
    new, *old = releases()
    file = "Aerowright-{0}-win64.zip"
    return f"""<div class="download">
  <div>
    <h2>Aerowright {new}</h2>
    <p>Windows 10 and 11, 64-bit. {size(file.format(new))} zip.</p>
  </div>
  <a class="button" href="{(GITHUB + file).format(new)}">Download</a>
{previous(old, "Aerowright", GITHUB + file)}
</div>"""


def documentation_frame():
    import pymupdf

    new, *old = releases()
    file = "Aerowright-{}-documentation.pdf"
    for v in old:
        assert (DOWNLOADS / file.format(v)).exists(), f"no documentation for {v}"
    with pymupdf.open(DOWNLOADS / file.format(new)) as pdf:
        pages = len(pdf)
    return f"""<div class="download">
  <div>
    <h2>Documentation for {new}</h2>
    <p>PDF, {pages} pages, {size(file.format(new))}.</p>
  </div>
  <a class="button" href="downloads/{file.format(new)}"{NEW_TAB}>View</a>
{previous(old, "Documentation for", "downloads/" + file, NEW_TAB)}
</div>"""


FRAMES = {"download.html": download_frame, "documentation.html": documentation_frame}


def fill(html, page):
    if page in FRAMES:
        html, frames = re.subn(r"(<!-- release -->\n).*?(\n<!-- /release -->)", lambda m: m[1] + FRAMES[page]() + m[2], html, flags=re.S)
        assert frames == 1, page
    html, tops = re.subn(r"<nav>.*?</nav>", lambda _: top(page), html, count=1, flags=re.S)
    html, feet = re.subn(r"<footer>.*?</footer>", lambda _: footer(), html, flags=re.S)
    assert tops == 1 and feet == 1, page
    return html


if __name__ == "__main__":
    for file in sorted(WEBSITE.glob("*.html")):
        text = file.read_bytes().decode("utf-8")
        file.write_bytes(fill(text, file.name).encode("utf-8"))
        print(file.name)
