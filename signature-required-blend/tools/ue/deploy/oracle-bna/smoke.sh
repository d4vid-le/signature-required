#!/usr/bin/env bash
# Public HTTP contract check for Signature Required at https://play.db-ui.com.
# Usage: smoke.sh [base-url]
set -Eeuo pipefail

BASE="${1:-https://play.db-ui.com}"
BASE="${BASE%/}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

fail() { echo "FAIL: $*" >&2; exit 1; }
header_has() { grep -qiE "^$1:[[:space:]]*$2" "$3"; }
header_lacks() { if grep -qiE "^$1:" "$2"; then return 1; fi; }

# 1. Public page: HTTP 200 directly (no Access/login redirect), no cookies required.
code="$(curl -sS --max-time 30 -D "$TMP/index.headers" -o "$TMP/index.html" -w '%{http_code}' "$BASE/")"
[[ "$code" == 200 ]] || fail "GET / returned $code (expected 200)"
header_lacks 'location' "$TMP/index.headers" || fail "GET / redirected (login or other redirect)"
grep -Eq '<title>Signature ?Required' "$TMP/index.html" || fail "GET / did not return the game page"
header_has 'cross-origin-opener-policy' 'same-origin' "$TMP/index.headers" || fail "COOP missing/changed"
header_has 'cross-origin-embedder-policy' 'require-corp' "$TMP/index.headers" || fail "COEP missing/changed"
header_has 'cross-origin-resource-policy' 'cross-origin' "$TMP/index.headers" || fail "CORP missing/changed"
header_has 'cache-control' 'no-cache' "$TMP/index.headers" || fail "Cache-Control no-cache missing"

# 2. Static server refuses internal/raw files.
for path in serve_stage.py _headers wasm-manifest.json.br index.html.br; do
  code="$(curl -sS --max-time 20 -o /dev/null -w '%{http_code}' "$BASE/$path")"
  [[ "$code" == 404 ]] || fail "GET /$path returned $code (expected 404)"
done

# 3. Manifest is public; a byte-range read must be raw 206 (no compression).
code="$(curl -sS --max-time 20 -o "$TMP/manifest.json" -w '%{http_code}' "$BASE/wasm-manifest.json")"
[[ "$code" == 200 ]] || fail "GET /wasm-manifest.json returned $code"
grep -q 'SignatureRequired-Wasm.ucas' "$TMP/manifest.json" || fail "manifest does not list the main container"

UCAS="/SignatureRequired/Content/Paks/SignatureRequired-Wasm.ucas"
code="$(curl -sS --max-time 30 -r 0-99 -D "$TMP/range.headers" -o "$TMP/range.bin" -w '%{http_code}' "$BASE$UCAS")"
[[ "$code" == 206 ]] || fail "range GET $UCAS returned $code (expected 206)"
bytes="$(wc -c < "$TMP/range.bin" | tr -d ' ')"
[[ "$bytes" == 100 ]] || fail "range GET returned $bytes bytes (expected 100)"
header_has 'content-range' 'bytes 0-99/[0-9]+' "$TMP/range.headers" || fail "Content-Range header missing/changed"
header_lacks 'content-encoding' "$TMP/range.headers" || fail "range response was compressed"

echo "OK public smoke test passed: $BASE"
