from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import os


ROOT = Path(__file__).resolve().parents[1] / "src" / "jojo" / "usr" / "downloads"
HOST = os.environ.get("JOJO_PACKAGE_HOST", "127.0.0.1")
PORT = int(os.environ.get("JOJO_PACKAGE_PORT", "8080"))


class RepositoryHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(ROOT), **kwargs)


if __name__ == "__main__":
    print(f"JOJO package repository: http://{HOST}:{PORT}/")
    print(f"Serving: {ROOT}")
    ThreadingHTTPServer((HOST, PORT), RepositoryHandler).serve_forever()