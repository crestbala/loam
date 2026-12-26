"""Static server for vidget's test media, with what real video hosts do.

    python3 fixture_server.py <dir> <port>

On top of `python3 -m http.server`:
  * Range requests (206), so ffmpeg can seek into a file for a trim.
  * /gated.html sets a session cookie. /gated/clip.mp4 answers 410 Gone
    without it and redirects to /clip.mp4 with it, the way a page's
    `get_file` link behaves on video sites.
"""

import http.server
import os
import re
import sys

SESSION_COOKIE = "vg_session=ok"


class FixtureHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        pass

    def do_GET(self):
        if self.path.startswith("/gated.html"):
            self.send_file("gated.html", extra_headers=[("Set-Cookie", SESSION_COOKIE + "; Path=/")])
            return
        if self.path.startswith("/gated/clip.mp4"):
            if SESSION_COOKIE in self.headers.get("Cookie", ""):
                self.send_response(302)
                self.send_header("Location", "/clip.mp4")
                self.send_header("Content-Length", "0")
                self.end_headers()
            else:
                self.send_error(410, "Gone")
            return
        self.send_file(self.path.split("?", 1)[0].lstrip("/"))

    def do_HEAD(self):
        self.do_GET()

    def send_file(self, relative_path, extra_headers=()):
        path = self.translate_path("/" + relative_path)
        if os.path.isdir(path) or not os.path.isfile(path):
            self.send_error(404, "Not Found")
            return
        size = os.path.getsize(path)
        first, last = 0, size - 1
        ranged = re.match(r"bytes=(\d*)-(\d*)$", self.headers.get("Range", ""))
        if ranged and (ranged.group(1) or ranged.group(2)):
            if ranged.group(1):
                first = int(ranged.group(1))
                if ranged.group(2):
                    last = min(int(ranged.group(2)), size - 1)
            else:
                first = max(size - int(ranged.group(2)), 0)
            if first > last:
                self.send_response(416)
                self.send_header("Content-Range", "bytes */%d" % size)
                self.end_headers()
                return
            self.send_response(206)
            self.send_header("Content-Range", "bytes %d-%d/%d" % (first, last, size))
        else:
            self.send_response(200)
        self.send_header("Content-Type", self.guess_type(path))
        self.send_header("Content-Length", str(last - first + 1))
        self.send_header("Accept-Ranges", "bytes")
        for name, value in extra_headers:
            self.send_header(name, value)
        self.end_headers()
        if self.command == "HEAD":
            return
        with open(path, "rb") as media:
            media.seek(first)
            left = last - first + 1
            while left > 0:
                chunk = media.read(min(left, 65536))
                if not chunk:
                    break
                try:
                    self.wfile.write(chunk)
                except (BrokenPipeError, ConnectionResetError):
                    return
                left -= len(chunk)


if __name__ == "__main__":
    serve_dir, port = sys.argv[1], int(sys.argv[2])
    os.chdir(serve_dir)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), FixtureHandler)
    server.serve_forever()
