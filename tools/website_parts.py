"""The links at the top and the footer, the same on every page of the website.

    python tools/website_parts.py      (writes them into website/*.html)

The page you are on is left out of the links at the top. make-validation-page.py uses these too.
"""
import pathlib
import re

WEBSITE = pathlib.Path(__file__).resolve().parent.parent / "website"
PAGES = [("index.html", "Home"), ("download.html", "Download"), ("aerowright-documentation.pdf", "Documentation"),
         ("validation.html", "Validation"), ("about.html", "About")]
LEGAL = [("privacy.html", "Privacy Policy"), ("terms.html", "Terms of Use")]


def top(page):
    return "<nav>" + "".join(f'<a href="{to}">{name}</a>' for to, name in PAGES if to != page) + "</nav>"


def footer():
    def links(items):
        return "<ul>" + "".join(f'<li><a href="{to}">{name}</a></li>' for to, name in items) + "</ul>"

    return ('<footer><div class="in">'
            '<a class="name" href="index.html"><img src="images/aerowright-dark.svg" alt="Aerowright" width="133" height="26"></a>'
            '<p class="copyright"><span>©</span> 2026 <br>Marsaad Khan</p>'
            f'<nav>{links(PAGES)}{links(LEGAL)}</nav></div></footer>')


def fill(html, page):
    html, tops = re.subn(r"<nav>.*?</nav>", lambda _: top(page), html, count=1, flags=re.S)
    html, feet = re.subn(r"<footer>.*?</footer>", lambda _: footer(), html, flags=re.S)
    assert tops == 1 and feet == 1, page
    return html


if __name__ == "__main__":
    for file in sorted(WEBSITE.glob("*.html")):
        text = file.read_bytes().decode("utf-8")
        file.write_bytes(fill(text, file.name).encode("utf-8"))
        print(file.name)
