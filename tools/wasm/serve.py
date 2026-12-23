#!/usr/bin/env python3
"""Serves a folder of a web build on localhost, for development.

    python3 tools/wasm/serve.py <folder> [<port>]

It is `python3 -m http.server` with one header added: `Cache-Control: no-cache`,
which has the browser ask the server whether a file has changed before it uses
its own copy (the answer for an unchanged file is a short "304 Not Modified").
Without the header a browser decides for itself how long its copy stays good,
from the file's age, so a reload after a rebuild can show the old runtime, or an
old copy of a script that was edited.
"""

import functools
import http.server
import sys


class Handler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    folder = sys.argv[1]
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8000
    handler = functools.partial(Handler, directory=folder)
    with http.server.ThreadingHTTPServer(("127.0.0.1", port), handler) as server:
        print(f"Serving {folder} at http://127.0.0.1:{port}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
