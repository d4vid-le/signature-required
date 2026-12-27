#!/usr/bin/env python3
"""Verify a staged UE Wasm build before deploying it.

Checks every entry in wasm-manifest.json and wasm-cache.json against the files on
disk (size and SHA-1), rejects paths that escape the stage, and verifies the
precompressed .br siblings listed by wasm-cache.json. Structural hosting checks
(COOP/COEP headers, debug-file placement, release scan, ...) remain the job of
the engine's check_stage.py; run that too when it is available.

Usage: verify_stage.py <stage-dir>
"""
from __future__ import annotations

import hashlib
import json
import os
import sys
from pathlib import Path


def fail(message: str) -> None:
    print(f"FAIL {message}", file=sys.stderr)
    raise SystemExit(1)


def load_list(root: Path, name: str) -> list[dict]:
    path = root / name
    if not path.is_file():
        fail(f"missing {name}")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        fail(f"cannot read {name}: {exc}")
    if not isinstance(data, list) or not data:
        fail(f"{name} is not a non-empty list")
    return data


def safe_rel(root: Path, url: str) -> Path:
    if not isinstance(url, str) or not url or url.startswith("/") or "\\" in url:
        fail(f"unsafe path in stage list: {url!r}")
    rel = Path(url)
    if any(part in ("", ".", "..") for part in rel.parts):
        fail(f"unsafe path in stage list: {url!r}")
    path = root / rel
    if os.path.islink(path):
        fail(f"symlink not allowed in stage: {url}")
    try:
        path.resolve().relative_to(root.resolve())
    except ValueError:
        fail(f"path escapes stage: {url}")
    return path


def sha1(path: Path) -> str:
    digest = hashlib.sha1()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def verify_entry(root: Path, entry: dict, *, cache: bool) -> None:
    url = entry.get("url")
    path = safe_rel(root, url)
    if not path.is_file():
        fail(f"missing file: {url}")
    size = entry.get("size")
    if not isinstance(size, int) or path.stat().st_size != size:
        fail(f"size mismatch: {url} (expected {size}, got {path.stat().st_size})")
    expected = entry.get("sha1")
    if not isinstance(expected, str) or len(expected) != 40:
        fail(f"bad sha1 in list for {url}")
    actual = sha1(path)
    if actual != expected:
        fail(f"sha1 mismatch: {url} (expected {expected}, got {actual})")
    if cache:
        br = entry.get("br", 0)
        br_path = path.with_name(path.name + ".br")
        if br:
            if not br_path.is_file():
                fail(f"missing precompressed sibling: {url}.br")
            if br_path.stat().st_size != br:
                fail(f"size mismatch: {url}.br (expected {br}, got {br_path.stat().st_size})")
            if br_path.stat().st_mtime < path.stat().st_mtime:
                fail(f"stale precompressed sibling: {url}.br")
            if br >= size:
                fail(f"precompressed sibling is not smaller: {url}.br")
        elif br_path.exists():
            fail(f"unlisted precompressed sibling: {url}.br")


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    root = Path(argv[1]).resolve()
    if not root.is_dir():
        fail(f"not a directory: {root}")
    for required in ("index.html", "sw.js"):
        if not (root / required).is_file():
            fail(f"missing {required}")

    manifest = load_list(root, "wasm-manifest.json")
    cache = load_list(root, "wasm-cache.json")
    for entry in manifest:
        verify_entry(root, entry, cache=False)
    for entry in cache:
        verify_entry(root, entry, cache=True)

    total = sum(e["size"] for e in manifest)
    print(f"OK stage verified: {len(manifest)} manifest files, {len(cache)} cached files, {total / (1 << 20):.1f} MiB in manifest")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
