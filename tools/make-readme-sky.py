"""Records the website's opening (the flying wing in the sky) as the moving picture at the top of
the README on GitHub.

    python tools/make-readme-sky.py      (writes docs/readme/sky.webp; needs Pillow and Edge or Chrome)

It runs the website's own drawing code in a hidden browser, changed so that the motion repeats
exactly and the picture loops without a jump.
"""
import functools
import http.server
import io
import os
import pathlib
import subprocess
import tempfile
import threading

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
SITE = ROOT / "website"
WIDTH, HEIGHT = 1140, 460
SECONDS, FPS = 8, 15
COUNT = SECONDS * FPS

source = (SITE / "site.js").read_text("utf-8")
source = source[source.index("const smooth ="):source.index("  let seen = true, running = false;")]


def change(old, new):
    global source
    assert source.count(old) == 1, old
    source = source.replace(old, new)


# The same gusts, but they start again after each loop. The wind covers 7 lengths per loop.
change("const wander = (t, rate, seed) => 2 * noise(t * rate, seed * 17.3 + 0.5) - 1;", f"""
const LOOP = {SECONDS}, WIND = 7;
const again = (x, cells, y) => {{
  x = ((x % cells) + cells) % cells;
  const i = Math.floor(x), j = Math.floor(y);
  let t = x - i, u = y - j;
  t = t * t * (3 - 2 * t); u = u * u * (3 - 2 * u);
  const a = hash2(i, j), b = hash2((i + 1) % cells, j), c = hash2(i, j + 1), d = hash2((i + 1) % cells, j + 1);
  return a + (b - a) * t + (c - a) * u + (a - b - c + d) * t * u;
}};
const wander = (t, rate, seed) => {{ const n = Math.max(3, Math.round(rate * LOOP)); return 2 * again(t / LOOP * n, n, seed * 17.3 + 0.5) - 1; }};
const ripple = (x, rate, seed) => {{ const n = Math.round(rate * WIND); return 2 * again(x / WIND * n, n, seed * 17.3 + 0.5) - 1; }};""")
change("wander(x - travelled, 2.6", "ripple(x - travelled, 2.6")
change("wander(x - travelled, 2.1", "ripple(x - travelled, 2.1")
change("travelled += step * (0.85 + 0.30 * wander(t, 0.5, 11));", "travelled = now / LOOP * WIND;")
change("(travelled * (0.85 + 0.3 * hash2(i, 5)) + hash2(i, 6) * way) % way",
       "(now / LOOP * Math.round(WIND * (0.85 + 0.3 * hash2(i, 5)) / way) * way + hash2(i, 6) * way) % way")
change("scale = 0.29 * Math.min(Math.max(w, 1.1 * Math.min(h, 560)), 1.6 * h); cx = 0.5 * w; cy = 0.57 * h;",
       "scale = 0.84 * h; cx = 0.49 * w; cy = 0.49 * h;")
change("const clear = smooth(cy - 0.72 * scale, cy - 0.45 * scale, to[1]);", "const clear = 1;")
change("{ antialias: true, alpha: true }", "{ antialias: true, alpha: true, preserveDrawingBuffer: true }")

PAGE = f"""<!DOCTYPE html><meta charset="utf-8"><style>body{{margin:0}}#hero{{position:relative;width:{WIDTH}px;height:{HEIGHT}px}}canvas{{position:absolute}}</style>
<div id="hero"><canvas id="behind"></canvas><canvas id="wing"></canvas><canvas id="front"></canvas></div>
<script>
{source}
  fit();
  const sky = new Image(); sky.src = "images/sky.webp"; await sky.decode();
  const all = document.createElement("canvas"); all.width = w; all.height = h;
  const all2d = all.getContext("2d"); all2d.imageSmoothingQuality = "high";
  const tall = w * sky.naturalHeight / sky.naturalWidth;
  for (let i = 0; i < {COUNT}; i++) {{
    draw(i / {FPS});
    all2d.drawImage(sky, 0, -0.22 * (tall - h), w, tall);
    all2d.drawImage(behind, 0, 0, w, h);
    all2d.drawImage(canvas, cx - scale, cy - scale, 2 * scale, 2 * scale);
    all2d.drawImage(front, 0, 0, w, h);
    const png = await new Promise((done) => all.toBlob(done, "image/png"));
    await fetch("/frame/" + i, {{ method: "POST", body: png }});
  }}
  await fetch("/done", {{ method: "POST" }});
}}
fly().catch((e) => fetch("/failed", {{ method: "POST", body: String(e) }}));
</script>"""

frames, finished, problem = {}, threading.Event(), []


class Studio(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/record":
            return super().do_GET()
        body = PAGE.encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        if self.path.startswith("/frame/"):
            frames[int(self.path.split("/")[-1])] = Image.open(io.BytesIO(body)).convert("RGB")
        else:
            if self.path == "/failed":
                problem.append(body.decode("utf-8", "replace"))
            finished.set()
        self.send_response(204)
        self.end_headers()

    def log_message(self, *args):
        pass


places = [pathlib.Path(os.environ.get(v, "")) / p for v in ("ProgramFiles(x86)", "ProgramFiles")
          for p in ("Microsoft/Edge/Application/msedge.exe", "Google/Chrome/Application/chrome.exe")]
browser = next(p for p in places if p.is_file())
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Studio, directory=str(SITE)))
threading.Thread(target=server.serve_forever, daemon=True).start()
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
    window = subprocess.Popen([str(browser), "--headless=new", "--no-first-run", f"--user-data-dir={profile}", "--force-device-scale-factor=2",
                               f"--window-size={WIDTH},{HEIGHT + 200}", f"http://127.0.0.1:{server.server_port}/record"],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finished.wait(80)
    window.terminate()
    window.wait(10)
server.shutdown()
assert not problem, problem
assert len(frames) == COUNT, f"only {len(frames)} of {COUNT} frames"

out = ROOT / "docs" / "readme" / "sky.webp"
pictures = [frames[i] for i in range(COUNT)]
pictures[0].save(out, save_all=True, append_images=pictures[1:], duration=round(1000 / FPS), loop=0, quality=74, method=4)
print(f"{out.relative_to(ROOT)}: {COUNT} frames, {out.stat().st_size / 1e6:.1f} MB")
