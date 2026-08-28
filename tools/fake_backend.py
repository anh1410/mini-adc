"""
Trivial test backend for MiniADC. Run several copies on different ports
to simulate a pool of real servers, e.g.:

    python fake_backend.py 9001
    python fake_backend.py 9002
    python fake_backend.py 9003
"""
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer

port = int(sys.argv[1]) if len(sys.argv) > 1 else 9001

class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        body = f"Hello from backend on port {port}, path={self.path}\n".encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *args):
        print(f"[backend:{port}]", fmt % args)

if __name__ == "__main__":
    HTTPServer(("127.0.0.1", port), Handler).serve_forever()
