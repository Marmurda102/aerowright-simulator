"""Serves the website folder at http://localhost:8420, always fresh: the browser keeps no old copies.

    python tools/serve-website.py
"""
import functools
import http.server
import pathlib


class Fresh(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()


site = pathlib.Path(__file__).resolve().parent.parent / "website"
http.server.ThreadingHTTPServer(("127.0.0.1", 8420), functools.partial(Fresh, directory=str(site))).serve_forever()
