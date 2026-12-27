#!/usr/bin/env bash
# Deploy a packaged Wasm stage to dbserver-agent (/opt/dblab) behind host Caddy.
#
#   ./deploy.sh [stage-dir]        # default: <repo>/WebBuildTest/Wasm
#
# What it does:
#   1. rsync the stage into /opt/dblab/releases/<UTC-ish local stamp>/
#   2. atomically repoint /opt/dblab/current -> releases/<stamp>
#   3. docker compose up -d --force-recreate (bind mount of ./current is resolved at create)
#   4. install/refresh the Caddy drop-in only when changed, validate + reload (never restart)
#
# Rollback: point current at the previous release and recreate:
#   ssh dbserver-agent 'cd /opt/dblab && ln -sfn releases/<old> current && docker compose up -d --force-recreate'
set -euo pipefail

HOST=dbserver-agent
DOMAIN=signature-required.100.86.50.107.nip.io
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
STAGE="${1:-$ROOT/WebBuildTest/Wasm}"
REMOTE=/opt/dblab

[ -f "$STAGE/index.html" ] || { echo "no stage at $STAGE" >&2; exit 1; }
[ -f "$STAGE/wasm-manifest.json" ] || { echo "not a Wasm stage: $STAGE" >&2; exit 1; }

STAMP="$(date +%Y%m%d-%H%M%S)"
echo "== release $STAMP from $STAGE"

ssh -o BatchMode=yes "$HOST" "sudo -n mkdir -p $REMOTE/releases && sudo -n chown \$(id -un):\$(id -gn) $REMOTE $REMOTE/releases"

rsync -a --delete -z --exclude=.DS_Store "$STAGE/" "$HOST:$REMOTE/releases/$STAMP/"
rsync -a "$HERE/serve_stage.py" "$HERE/docker-compose.yml" "$HERE/$DOMAIN.caddy" "$HOST:$REMOTE/"

ssh -o BatchMode=yes "$HOST" "set -e
cd $REMOTE
ln -sfn releases/$STAMP current
docker compose up -d --force-recreate >/dev/null
if ! sudo -n cmp -s $REMOTE/$DOMAIN.caddy /etc/caddy/sites/$DOMAIN.caddy; then
  sudo -n install -m 644 -o root -g root $REMOTE/$DOMAIN.caddy /etc/caddy/sites/$DOMAIN.caddy
  sudo -n -u caddy caddy validate --config /etc/caddy/Caddyfile >/dev/null
  sudo -n systemctl reload caddy
  echo 'caddy drop-in updated + reloaded'
fi
sleep 1
docker ps --filter name=dblab-web --format '{{.Names}} {{.Status}} {{.Ports}}'
curl -sS -o /dev/null -w 'local backend: %{http_code} %{content_type}\n' http://127.0.0.1:8787/
"

echo "== live check"
CA="${SSL_CERT_FILE:-$HOME/.config/opencode/dblab-caddy-root.crt}"
if [ -f "$CA" ]; then
  curl -sS --cacert "$CA" -o /dev/null -w "https://$DOMAIN/ -> %{http_code} %{content_type} %{size_download} bytes\n" "https://$DOMAIN/"
else
  curl -sSk -o /dev/null -w "https://$DOMAIN/ -> %{http_code} %{content_type} %{size_download} bytes\n" "https://$DOMAIN/"
fi
