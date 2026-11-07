#!/usr/bin/env python3
"""Serve the JOJO module repository and its generated package index."""

from __future__ import annotations

import argparse
import json
import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parent
DEFAULT_MODULES = ROOT / "modules" / "repository"


def read_manifest(path: Path) -> dict[str, str] | None:
    values: dict[str, str] = {}
    commands: list[str] = []
    try:
        for raw_line in path.read_text(encoding="utf-8").splitlines():
            line = raw_line.strip()
            if not line or line.startswith("#"):
                continue
            key, _, value = line.partition(" ")
            value = value.strip()
            if key in {"module", "version", "description"}:
                values[key] = value
            elif key == "command":
                command = value.split(maxsplit=1)
                if command:
                    commands.append(command[0])
    except (OSError, UnicodeError):
        return None

    if not values.get("module"):
        return None
    return {
        "name": values["module"],
        "version": values.get("version", "1.0.0"),
        "description": values.get("description", ""),
        "entry": values["module"],
        "commands": ", ".join(commands),
        "filename": path.name,
    }


def create_handler(modules_root: Path, public_url: str | None):
    class ModuleRepositoryHandler(BaseHTTPRequestHandler):
        server_version = "JOJO-Module-Repository/1.0"

        def send_bytes(self, status: int, content_type: str, body: bytes) -> None:
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(body)

        def do_HEAD(self) -> None:
            self.do_GET()

        def do_GET(self) -> None:
            request_path = unquote(urlsplit(self.path).path)
            if request_path in {"/", "/index.json"}:
                base = (public_url or f"http://{self.headers.get('Host', '127.0.0.1')}").rstrip("/")
                packages = []
                if modules_root.is_dir():
                    for path in sorted(modules_root.glob("*.pkg")):
                        manifest = read_manifest(path)
                        if manifest is None:
                            continue
                        manifest["url"] = f"{base}/modules/{path.name}"
                        packages.append(manifest)
                body = (json.dumps(packages, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
                self.send_bytes(200, "application/json; charset=utf-8", body)
                return

            if request_path.startswith("/modules/"):
                filename = request_path.removeprefix("/modules/")
                if not filename or Path(filename).name != filename or not filename.endswith(".pkg"):
                    self.send_error(404, "Module not found")
                    return
                package = modules_root / filename
                if not package.is_file():
                    self.send_error(404, "Module not found")
                    return
                try:
                    self.send_bytes(200, "application/octet-stream", package.read_bytes())
                except OSError:
                    self.send_error(500, "Could not read module")
                return

            self.send_error(404, "Not found")

        def log_message(self, fmt: str, *args: object) -> None:
            print(f"[{self.log_date_time_string()}] {fmt % args}")

    return ModuleRepositoryHandler


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default=os.environ.get("JOJO_PACKAGE_HOST", "127.0.0.1"))
    parser.add_argument("--port", type=int, default=int(os.environ.get("JOJO_PACKAGE_PORT", "8080")))
    parser.add_argument("--modules", type=Path, default=DEFAULT_MODULES)
    parser.add_argument(
        "--public-url",
        default=os.environ.get("JOJO_PACKAGE_PUBLIC_URL"),
        help="Public HTTP(S) base URL used in generated package download links.",
    )
    args = parser.parse_args()
    modules_root = args.modules.resolve()
    modules_root.mkdir(parents=True, exist_ok=True)
    server = ThreadingHTTPServer(
        (args.host, args.port), create_handler(modules_root, args.public_url)
    )
    print(f"JOJO module index: http://{args.host}:{args.port}/index.json")
    print(f"Serving modules from: {modules_root}")
    if args.host not in {"127.0.0.1", "::1", "localhost"}:
        print("Warning: network binding enabled; use a trusted network and HTTPS reverse proxy.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping JOJO module repository.")
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
