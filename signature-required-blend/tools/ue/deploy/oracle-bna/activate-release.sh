#!/usr/bin/env bash
# Server-side release activation for Signature Required on bna-prod.
# Run as root on bna-prod: activate-release.sh <release-name> [keep-count]
# Atomically points ./current at releases/<name>, recreates only the static web
# container, waits for its health check, and rolls back on failure.
set -Eeuo pipefail

BASE="/opt/games/signature-required"
if [[ $# -lt 1 || $# -gt 2 ]]; then
  echo "usage: $0 <release-name> [keep-count]" >&2
  exit 2
fi
REL="$1"
KEEP="${2:-2}"
case "$REL" in
  ""|.*|*/*|current|releases) echo "invalid release name: $REL" >&2; exit 2 ;;
esac
if ! [[ "$KEEP" =~ ^[0-9]+$ ]] || (( KEEP < 1 )); then
  echo "keep-count must be a positive integer" >&2
  exit 2
fi
if [[ "$(id -u)" -ne 0 ]]; then
  echo "run as root (sudo)" >&2
  exit 1
fi

cd "$BASE"
test -d "releases/$REL" || { echo "release not found: $REL" >&2; exit 1; }
test -f "releases/$REL/index.html" || { echo "release has no index.html: $REL" >&2; exit 1; }
test -f "releases/$REL/wasm-manifest.json" || { echo "release has no wasm-manifest.json: $REL" >&2; exit 1; }
test -f ".env" || { echo "missing $BASE/.env" >&2; exit 1; }

prev="$(readlink current 2>/dev/null || true)"
rollback() {
  local rc=$?
  trap - ERR
  echo "activation failed (exit $rc); restoring ${prev:-no previous release}" >&2
  docker logs --tail 40 signature-required-web 2>&1 >&2 || true
  if [[ -n "$prev" && -d "$BASE/$prev" ]]; then
    ln -sfn "$prev" "$BASE/.current.rollback"
    mv -Tf "$BASE/.current.rollback" "$BASE/current"
    docker compose -p signature-required up -d --force-recreate web >/dev/null 2>&1 || true
  fi
  exit "$rc"
}
trap rollback ERR

docker compose -p signature-required config -q
ln -sfn "releases/$REL" "$BASE/.current.new"
mv -Tf "$BASE/.current.new" "$BASE/current"
docker compose -p signature-required up -d --force-recreate web

status="missing"
for _ in $(seq 1 30); do
  status="$(docker inspect -f '{{if .State.Health}}{{.State.Health.Status}}{{else}}{{.State.Status}}{{end}}' signature-required-web 2>/dev/null || echo missing)"
  [[ "$status" == "healthy" ]] && break
  sleep 1
done
if [[ "$status" != "healthy" ]]; then
  echo "web container did not become healthy (status: $status)" >&2
  false
fi
# Start the tunnel too if this is the first activation on a fresh host; an
# already-running unchanged tunnel is left alone by Compose.
docker compose -p signature-required up -d
trap - ERR

# Keep the active release plus the newest (KEEP - 1) previous releases.
current_target="$(readlink current)"
pruned=0
previous_kept=0
while IFS= read -r name; do
  [[ -z "$name" ]] && continue
  if [[ "releases/$name" == "$current_target" ]]; then
    continue
  fi
  previous_kept=$((previous_kept + 1))
  if (( previous_kept >= KEEP )); then
    rm -rf -- "releases/$name"
    echo "pruned old release: $name"
    pruned=$((pruned + 1))
  fi
done < <(find releases -mindepth 1 -maxdepth 1 -type d -printf '%f\n' | sort -r)

echo "active release: $(readlink current)"
echo "kept releases: $(find releases -mindepth 1 -maxdepth 1 -type d | wc -l) (limit $KEEP), pruned $pruned"
