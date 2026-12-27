#!/usr/bin/env python3
"""Static file server for an Unreal Engine 5 Wasm stage.

Implements the hosting contract from Engine/Platforms/Wasm/Docs/Deploy.md:

  * COOP same-origin / COEP require-corp / CORP cross-origin + Cache-Control: no-cache
    on every response (the page is cross-origin isolated for wasm threads; sw.js
    versions every file by its sha1, so URLs must revalidate)
  * MIME: .wasm -> application/wasm, .js -> text/javascript, .json -> application/json,
    .ucas/.utoc/.pak (and anything unknown) -> application/octet-stream
  * Range requests are answered 206 from the raw file, never compressed
  * precompressed <file>.br siblings are served (Content-Encoding: br,
    Vary: Accept-Encoding) only for whole-file GET/HEAD without Range that accepts br
  * no on-the-fly compression, no directory listing, direct .br/_headers -> 404

Pure stdlib, read-only, threads. Runs fine as PID 1 in python:3.12-alpine.
"""

from __future__ import annotations

import argparse
import os
import re
import sys
import urllib.parse
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

TYPES = {
    "html": "text/html; charset=utf-8",
    "htm": "text/html; charset=utf-8",
    "js": "text/javascript",
    "mjs": "text/javascript",
    "wasm": "application/wasm",
    "json": "application/json",
    "webmanifest": "application/manifest+json",
    "css": "text/css",
    "txt": "text/plain; charset=utf-8",
    "png": "image/png",
    "jpg": "image/jpeg",
    "jpeg": "image/jpeg",
    "webp": "image/webp",
    "svg": "image/svg+xml",
    "ico": "image/x-icon",
}
DEFAULT_TYPE = "application/octet-stream"

_Q_RE = re.compile(r"^(?:0(?:\.[0-9]{0,3})?|1(?:\.0{0,3})?)$")
_RANGE_RE = re.compile(r"^bytes=(\d*)-(\d*)$")


def content_type_for(name: str) -> str:
    ext = name.rsplit(".", 1)[-1].lower() if "." in name else ""
    return TYPES.get(ext, DEFAULT_TYPE)


def accepts_brotli(header: str | None) -> bool:
    """RFC 9110 Accept-Encoding check for br (q-values honoured, * fallback)."""
    if not header or len(header) > 4096:
        return False
    weights: dict[str, float] = {}
    for item in header.split(","):
        parts = item.split(";")
        coding = parts[0].strip().lower()
        if not coding:
            continue
        q = 1.0
        for param in parts[1:]:
            name, sep, value = param.partition("=")
            if name.strip().lower() == "q":
                value = value.strip() if sep else ""
                quality = float(value) if _Q_RE.match(value) else 0.0
                q = min(q, quality)
        weights[coding] = min(q, weights.get(coding, q))
    if "br" in weights:
        return weights["br"] > 0
    return weights.get("*", 0.0) > 0


def parse_range(header: str, size: int):
    """Parse a single byte range. Returns (start, end), 'unsatisfiable', or None to ignore."""
    value = header.strip()
    if "," in value:
        return None  # multiple ranges: ignore, send the whole file
    m = _RANGE_RE.match(value)
    if not m:
        return None
    first, last = m.groups()
    if not first and not last:
        return None
    if size == 0:
        return "unsatisfiable"
    if first == "":
        suffix = int(last)
        if suffix <= 0:
            return "unsatisfiable"
        start = max(size - suffix, 0)
        end = size - 1
    else:
        start = int(first)
        if start >= size:
            return "unsatisfiable"
        end = int(last) if last else size - 1
        if end < start:
            return "unsatisfiable"
        end = min(end, size - 1)
    return (start, end)


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"  # keep-alive: the engine issues many small range reads
    timeout = 60
    server_version = ""
    sys_version = ""
    root_real = "."

    # ---- plumbing ---------------------------------------------------------

    def log_message(self, fmt, *args):
        sys.stderr.write("serve: " + (fmt % args) + "\n")

    def send_response(self, code, message=None):
        # same as BaseHTTPRequestHandler but without the Server banner
        self.send_response_only(code, message)
        self.send_header("Date", self.date_time_string())

    def _log(self, status: int, sent: int) -> None:
        sys.stderr.write(f"serve: {self.command} {self.path} {status} {sent}\n")

    def _common_headers(self) -> None:
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cross-Origin-Resource-Policy", "cross-origin")
        self.send_header("Cache-Control", "no-cache")
        self.send_header("X-Content-Type-Options", "nosniff")

    def _fail(self, status: HTTPStatus, text: str, head: bool = False, extra=()) -> None:
        body = (text + "\n").encode("utf-8")
        self.send_response(status)
        self._common_headers()
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        for name, value in extra:
            self.send_header(name, value)
        self.send_header("Connection", "close")
        self.close_connection = True
        self.end_headers()
        if not head:
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass
        self._log(int(status), 0 if head else len(body))

    def _copy(self, path: str, start: int, count: int) -> None:
        try:
            with open(path, "rb") as f:
                if start:
                    f.seek(start)
                remaining = count
                while remaining > 0:
                    chunk = f.read(min(65536, remaining))
                    if not chunk:
                        break
                    self.wfile.write(chunk)
                    remaining -= len(chunk)
        except (BrokenPipeError, ConnectionResetError):
            self.close_connection = True

    # ---- request handling -------------------------------------------------

    def do_GET(self):
        self._serve(head=False)

    def do_HEAD(self):
        self._serve(head=True)

    def _method_not_allowed(self):
        self._fail(HTTPStatus.METHOD_NOT_ALLOWED, "method not allowed",
                   extra=(("Allow", "GET, HEAD"),))

    do_POST = do_PUT = do_DELETE = do_PATCH = do_OPTIONS = _method_not_allowed

    def _serve(self, head: bool) -> None:
        raw_path = urllib.parse.urlsplit(self.path).path
        try:
            decoded = urllib.parse.unquote(raw_path, errors="strict")
        except UnicodeDecodeError:
            return self._fail(HTTPStatus.BAD_REQUEST, "bad path", head)
        if "\x00" in decoded or "\\" in decoded:
            return self._fail(HTTPStatus.NOT_FOUND, "not found", head)
        parts = [p for p in decoded.split("/") if p not in ("", ".")]
        if any(p == ".." or p.startswith(".") for p in parts):
            return self._fail(HTTPStatus.NOT_FOUND, "not found", head)
        if parts == ["_headers"] or (parts and parts[-1].lower().endswith(".br")):
            return self._fail(HTTPStatus.NOT_FOUND, "not found", head)
        if not parts:
            parts = ["index.html"]

        candidate = os.path.join(self.root_real, *parts)
        if os.path.isdir(candidate):
            candidate = os.path.join(candidate, "index.html")
        real = os.path.realpath(candidate)
        if (os.path.commonpath([self.root_real, real]) != self.root_real
                or not os.path.isfile(real)):
            return self._fail(HTTPStatus.NOT_FOUND, "not found", head)

        ctype = content_type_for(parts[-1])
        range_header = self.headers.get("Range")
        is_range = range_header is not None and range_header.strip() != ""

        # Choose the representation: .br sidecar only for whole-file GET/HEAD without Range.
        send_path = real
        encoding = None
        if not is_range and accepts_brotli(self.headers.get("Accept-Encoding")):
            br_real = os.path.realpath(real + ".br")
            if (os.path.commonpath([self.root_real, br_real]) == self.root_real
                    and os.path.isfile(br_real)):
                send_path = br_real
                encoding = "br"

        try:
            st = os.stat(send_path)
        except OSError:
            return self._fail(HTTPStatus.NOT_FOUND, "not found", head)
        length = st.st_size
        etag = f'"{st.st_mtime_ns:x}-{length:x}' + ("-br" if encoding else "") + '"'

        # Conditional revalidation (ETag of the selected representation).
        if not is_range:
            inm = self.headers.get("If-None-Match")
            if inm is not None and (inm.strip() == "*" or etag in [t.strip() for t in inm.split(",")]):
                self.send_response(HTTPStatus.NOT_MODIFIED)
                self._common_headers()
                self.send_header("ETag", etag)
                self.send_header("Vary", "Accept-Encoding")
                if encoding:
                    self.send_header("Content-Encoding", encoding)
                self.end_headers()
                return self._log(int(HTTPStatus.NOT_MODIFIED), 0)

        # Byte ranges: raw file only (encoding is always None here).
        if is_range:
            parsed = parse_range(range_header, length)
            if parsed == "unsatisfiable":
                self.send_response(HTTPStatus.REQUESTED_RANGE_NOT_SATISFIABLE)
                self._common_headers()
                self.send_header("Content-Range", f"bytes */{length}")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return self._log(int(HTTPStatus.REQUESTED_RANGE_NOT_SATISFIABLE), 0)
            if parsed is not None:
                start, end = parsed
                n = end - start + 1
                self.send_response(HTTPStatus.PARTIAL_CONTENT)
                self._common_headers()
                self.send_header("Content-Type", ctype)
                self.send_header("Content-Length", str(n))
                self.send_header("Content-Range", f"bytes {start}-{end}/{length}")
                self.send_header("Accept-Ranges", "bytes")
                self.send_header("ETag", etag)
                self.end_headers()
                if not head:
                    self._copy(send_path, start, n)
                return self._log(int(HTTPStatus.PARTIAL_CONTENT), 0 if head else n)

        # Whole file (200) or raw full body for an ignored/malformed Range header.
        self.send_response(HTTPStatus.OK)
        self._common_headers()
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(length))
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("ETag", etag)
        if encoding:
            self.send_header("Content-Encoding", encoding)
        if not is_range:
            self.send_header("Vary", "Accept-Encoding")
        self.end_headers()
        if not head:
            self._copy(send_path, 0, length)
        self._log(int(HTTPStatus.OK), 0 if head else length)


class StageServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True
    request_queue_size = 128

    def handle_error(self, request, client_address):
        exc = sys.exc_info()[1]
        if isinstance(exc, (BrokenPipeError, ConnectionResetError, TimeoutError)):
            return
        super().handle_error(request, client_address)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Static server for an Unreal Engine Wasm stage")
    parser.add_argument("--root", default="/srv", help="stage directory (default /srv)")
    parser.add_argument("--bind", default="0.0.0.0", help="address to bind (default 0.0.0.0)")
    parser.add_argument("--port", type=int, default=8080, help="port (default 8080)")
    args = parser.parse_args(argv)

    root = os.path.realpath(args.root)
    if not os.path.isdir(root):
        parser.error(f"--root {root} is not a directory")
    Handler.root_real = root
    server = StageServer((args.bind, args.port), Handler)
    sys.stderr.write(f"serve: {root} on http://{args.bind}:{args.port}\n")
    sys.stderr.flush()
    try:
        server.serve_forever(poll_interval=0.5)
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
