#!/usr/bin/env python3
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Test page for the containers (ADR 16): python scripts/containers-test-server.py

The first visit from a cookie jar gets a random name, kept in a cookie, in
localStorage and in the title. Two tabs with the same name share their data.
"""

import http.server
import secrets
from http.cookies import SimpleCookie

PORT = 8016

PAGE = """<!doctype html><meta charset="utf-8"><title>{jar}</title>
<h1>cookie: {jar}</h1><h2 id="local"></h2><p>path: {path}</p>
<p><a href="/same">same tab</a>
<p><a href="/blank" target="_blank">target=_blank (noopener)</a>
<p><a href="/opener" target="_blank" rel="opener">target=_blank rel=opener</a>
<p><button onclick="window.open('/window-open')">window.open</button>
<p><button onclick="window.open('/window-noopener','','noopener')">window.open noopener</button>
<p><button onclick="window.open('/popup','','width=400,height=400')">popup</button>
<p><a href="http://localhost:{port}/other-site">other site (localhost)</a>
<script>
localStorage.name ||= {jar!r};
document.getElementById('local').textContent = 'localStorage: ' + localStorage.name;
</script>"""


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/favicon.ico":
            self.send_error(404)
            return
        cookie = SimpleCookie(self.headers.get("Cookie", "")).get("jar")
        # Only names made here are written back into the page.
        jar = cookie.value if cookie and cookie.value.isalnum() else None
        path = self.path if self.path[1:].replace("-", "").isalnum() else "/"
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        if not jar:
            jar = secrets.token_hex(3)
            self.send_header("Set-Cookie", f"jar={jar}; Max-Age=864000; Path=/")
        self.end_headers()
        self.wfile.write(PAGE.format(jar=jar, path=path, port=PORT).encode())


if __name__ == "__main__":
    print(f"http://127.0.0.1:{PORT}/")
    http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Handler).serve_forever()
