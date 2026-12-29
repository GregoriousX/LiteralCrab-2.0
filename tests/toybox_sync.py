# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the production WinHTTP client against a changing loopback catalogue."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import subprocess
import sys
import threading


class Catalogue(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/index.txt':
            self.server.round += 1
            body = b'box.zip\n' if self.server.round <= 2 else b''
        elif self.path == '/box.zip':
            body = b'original' if self.server.round == 1 else b'replaced'
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Last-Modified', self.date_time_string(1700000000 + self.server.round * 60))
        self.end_headers()
        self.wfile.write(body)


with HTTPServer(('localhost', 0), Catalogue) as server:
    server.round = 0
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        subprocess.run([sys.argv[1], '--mirror', f'http://{server.server_address[0]}:{server.server_port}/'], check=True, timeout=35)
    finally:
        server.shutdown()
