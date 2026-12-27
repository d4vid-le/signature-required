#!/usr/bin/env bash
# Deploy a validated UE Wasm stage to bna-prod and publish it at https://play.db-ui.com.
#
# Usage: deploy.sh <stage-dir> [keep-count]
#   stage-dir    directory containing index.html, wasm-manifest.json and wasm-cache.json
#                (normally <archive>/Wasm from a Shipping BuildCookRun)
#   keep-count   releases to keep including the active one (default 2)
#
# Environment overrides: SSH_TARGET (default bna-agent), PUBLIC_URL
# (default https://play.db-ui.com/). Requires SSH + sudo -n on the target.
set -Eeuo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SSH_TARGET="${SSH_TARGET:-bna-agent}"
PUBLIC_URL="${PUBLIC_URL:-https://play.db-ui.com/}"
BASE="/opt/games/signature-required"

if [[ $# -lt 1 || $# -gt 2 ]]; then
  echo "usage: $0 <stage-dir> [keep-count]" >&2
  exit 2
fi
STAGE="$(cd "$1" && pwd)"
KEEP="${2:-2}"
if ! [[ "$KEEP" =~ ^[0-9]+$ ]] || (( KEEP < 1 )); then
  echo "keep-count must be a positive integer" >&2
  exit 2
fi

for required in index.html sw.js wasm-manifest.json wasm-cache.json; do
  [[ -f "$STAGE/$required" ]] || { echo "stage missing $required: $STAGE" >&2; exit 1; }
done

python3 "$HERE/verify_stage.py" "$STAGE"

REL="$(date -u +%Y%m%d-%H%M%S)"
if ssh "$SSH_TARGET" "test -e '$BASE/releases/$REL'"; then
  echo "release already exists on target: $REL" >&2
  exit 1
fi

TMP="$(ssh "$SSH_TARGET" 'mktemp -d /tmp/sigreq-release.XXXXXX')"
case "$TMP" in
  /tmp/sigreq-release.*) ;;
  *) echo "unexpected remote temp path: $TMP" >&2; exit 1 ;;
esac
cleanup() {
  ssh "$SSH_TARGET" "rm -rf -- '$TMP'" >/dev/null 2>&1 || true
}
trap cleanup EXIT

echo "Uploading $STAGE -> $SSH_TARGET:$TMP"
rsync -a --delete --exclude='.DS_Store' "$STAGE"/ "$SSH_TARGET:$TMP/"

echo "Installing release $REL on $SSH_TARGET"
ssh "$SSH_TARGET" "sudo -n bash -s -- '$TMP' '$REL' '$KEEP'" <<'REMOTE'
set -Eeuo pipefail
TMP="$1"; REL="$2"; KEEP="$3"; BASE="/opt/games/signature-required"
test -d "$TMP"
test -f "$TMP/index.html"
test -f "$TMP/wasm-manifest.json"
install -d -o root -g root -m 0755 "$BASE/releases"
if [[ -e "$BASE/releases/$REL" ]]; then echo "release exists: $REL" >&2; exit 1; fi
mv -- "$TMP" "$BASE/releases/$REL"
chown -R root:root "$BASE/releases/$REL"
find "$BASE/releases/$REL" -type d -exec chmod 0755 {} +
find "$BASE/releases/$REL" -type f -exec chmod 0644 {} +
"$BASE/bin/activate-release.sh" "$REL" "$KEEP"
REMOTE

echo "Checking public URL: $PUBLIC_URL"
ok=""
for _ in $(seq 1 15); do
  if body="$(curl -fsS --max-time 20 "$PUBLIC_URL" 2>/dev/null)" && grep -Eq '<title>Signature ?Required' <<<"$body"; then
    ok=1
    break
  fi
  sleep 2
done
if [[ -z "$ok" ]]; then
  echo "public check failed for $PUBLIC_URL" >&2
  exit 1
fi
"$HERE/smoke.sh" "${PUBLIC_URL%/}"

echo "Deployed $REL -> $PUBLIC_URL"
