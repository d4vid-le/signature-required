# Signature Required — Oracle BNA web deployment

Public, no-login hosting for the Unreal Engine 5.9 Wasm build at
**<https://play.db-ui.com/>**, running on the existing **`bna-prod`** Oracle VM
(the same host as Build & Assets).

## Why this shape

- The game is a static Wasm site, so it needs HTTP/HTTPS only — no game server,
  no UDP, no login, no Access policy.
- `bna-prod` is already an Always Free Ampere A1 instance. The deployment adds
  **no Oracle compute, block volume, load balancer or reserved IP**; it uses
  about 600 MB of existing disk (two releases), <256 MB RAM in capped
  containers, and shares the account's existing 10 TB/month outbound allowance.
- Build & Assets is untouched: separate Compose project, separate containers,
  no published host ports, no Caddyfile/Caddy container/compose/app/database
  edits. `cloudflared` makes outbound connections only, so the tunnel's public
  hostname is routed to `web:8080` on a private Docker network.
- The web container sits on an `internal: true` Docker network: it can be
  reached by the tunnel container and has no route to the internet.

```text
https://play.db-ui.com
  → Cloudflare edge (TLS, proxy, no Access)
  → tunnel dbui-signature-web (outbound-only cloudflared container)
  → http://web:8080 (only reachable on the internal Compose network)
  → /srv read-only static stage (python serve_stage.py, non-root)
```

## Oracle server layout

`/opt/games/signature-required/` on `bna-prod`, root-owned:

```text
docker-compose.yml          Compose project "signature-required"
.env                        TUNNEL_TOKEN, root:root 0600 (never committed)
serve_stage.py              UE Wasm static server (COOP/COEP/CORP, raw 206 ranges, .br)
bin/activate-release.sh     atomic symlink switch + health check + rollback + prune
current -> releases/<id>    active, read-only stage mount
releases/<id>/              immutable staged builds (active + previous kept, default 2)
```

Containers: `signature-required-web` and `signature-required-tunnel`, both
read-only, all capabilities dropped, `no-new-privileges`, with CPU, memory,
PID and log-size limits. Images are pinned by digest in `docker-compose.yml`.

## One-time Cloudflare setup (already done)

All resources are in Cloudflare account `91cd78a7943c44e8d43bc948a32e11d0`,
zone `db-ui.com` (`24ba164216367ad40aa82404763c3955`), Free plan.

| Item | Value |
|---|---|
| Tunnel | `dbui-signature-web` — `9498f172-b805-4185-832c-bf8ac808d371` |
| Tunnel config | `play.db-ui.com → http://web:8080`; catch-all `http_status:404` |
| DNS | proxied CNAME `play.db-ui.com → 9498f172-b805-4185-832c-bf8ac808d371.cfargotunnel.com` |
| Access | none (public by design) |
| Connector token | `/opt/games/signature-required/.env` on `bna-prod` only |

The explicit `play` CNAME overrides the older `*.db-ui.com` wildcard record.
To rotate the connector token, update `.env` on `bna-prod` and run
`sudo docker compose -p signature-required up -d --force-recreate tunnel`.
Never put the token in this repository or the README.

### Installing this folder on a fresh host

Copy `docker-compose.yml`, `serve_stage.py`, `bin/activate-release.sh` (this
file's `activate-release.sh`), and `.env.example` to
`/opt/games/signature-required/`, then:

```bash
install -d -o root -g root -m 0755 /opt/games/signature-required/{bin,releases}
install -o root -g root -m 0644 docker-compose.yml serve_stage.py /opt/games/signature-required/
install -o root -g root -m 0755 activate-release.sh /opt/games/signature-required/bin/
install -o root -g root -m 0600 .env /opt/games/signature-required/.env
```

The images must exist locally or be pullable (both pinned images support
linux/arm64). No host firewall or Oracle ingress rule is needed. The first
`deploy.sh` activation starts the tunnel service too; on later deploys Compose
leaves the unchanged tunnel container running and only replaces `web`.

## Release pipeline (repeatable)

Run these from the Mac workspace. SSH aliases used: `bna-agent` (target) and
`bna-prod`; deployment uses `sudo -n` on the target.

### 1. Build a Shipping stage

Development builds leak source paths and must not be published. From the
workspace root:

```bash
export WASM_EMSDK_ROOT="$PWD/wasm-sdk/emsdk"
E="$PWD/UE_5.9"
P="$PWD/Unreal Project/signature-required/signature-required_ue/SignatureRequired/SignatureRequired.uproject"
ARCH="/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/sigreq-shipping"
rm -rf "$ARCH" && mkdir -p "$ARCH"
"$E/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$P" -noP4 \
  -platform=Wasm -clientconfig=Shipping -build -cook -stage -pak -iostore -package -archive \
  -archivedirectory="$ARCH" -nocompileeditor -skipbuildeditor -utf8output -unattended \
  -AdditionalCookerOptions="-unattended -nopause -nosplash -nullrhi"
```

The stage is `$ARCH/Wasm` (UAT also writes debug symbols to `$ARCH/Wasm-Debug`,
which are never uploaded).

If the cook fails immediately with `UBT AutoSDK ReturnCode: 10` and
`AutoSDKInfo.txt` says `ConflictingInstance`, another UnrealBuildTool run
(usually the editor's Live Coding or a concurrent build) held the UBT mutex.
Wait for that compile to finish and rerun BuildCookRun; no clean is needed.

### 2. Validate

```bash
D="Unreal Project/signature-required/signature-required-blend/tools/ue/deploy/oracle-bna"
python3 "$D/verify_stage.py" "$ARCH/Wasm"       # manifest/cache hashes, sizes, .br siblings
"$E/Engine/Binaries/ThirdParty/Python3/3.13/Mac/bin/python3" \
  "$E/Engine/Platforms/Wasm/Build/Tools/deploy/check_stage.py" "$ARCH/Wasm"
```

`verify_stage.py` is the hard deploy gate. `check_stage.py` must pass every
structural check. Its release scan currently reports `dblab` in the game's own
branding (`shell/intro.js`) and asset path (`dblab_fixie` in the cooked pak),
plus one stock engine font-path warning; those are known, non-credential
findings. Investigate any *new* finding before publishing.

### 3. Deploy

```bash
"$D/deploy.sh" "$ARCH/Wasm" 2
```

The script:

1. verifies the stage locally (SHA-1 and size for every manifest/cache entry);
2. uploads to a temporary directory on `bna-prod`;
3. installs it under `/opt/games/signature-required/releases/<UTC timestamp>`
   as root with read-only permissions;
4. atomically switches `current`, recreates **only** the `web` container, waits
   for its health check, and automatically restores the previous release if it
   fails;
5. prunes old releases (default: keep the active one plus one previous);
6. checks `https://play.db-ui.com/` and runs `smoke.sh` (public 200, no
   redirect/login, COOP/COEP/CORP, strict 404s, raw `206` range read).

No other container or production config is restarted.

### 4. Verify the live build

The deploy script already runs `smoke.sh`; it can also be run on demand:

```bash
"$D/smoke.sh" https://play.db-ui.com

# real browser boot to READY through the public URL
/Users/dblab/ue-web-venv/bin/python \
  "$E/Engine/Platforms/Wasm/Build/Tools/web/webrun.py" run \
  --url https://play.db-ui.com/ --fixture boot \
  --out /private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/webrun_play_dbui
```

Expected: HTTP 200 without any Cloudflare Access redirect; COOP `same-origin`,
COEP `require-corp`, CORP `cross-origin`; ranged asset response is `206` with
`Content-Range` and **no** `Content-Encoding`; browser run reports READY/PASS.

Also confirm Build & Assets was not disturbed:

```bash
curl -fsS -o /dev/null -w '%{http_code}\n' https://buildnassets.com/
curl -fsS https://buildnassets.com/api/health
```

### Rollback

List and activate any kept release, without uploading anything:

```bash
ssh bna-agent 'ls -1 /opt/games/signature-required/releases'
ssh bna-agent 'sudo -n /opt/games/signature-required/bin/activate-release.sh 20261226-120000 2'
```

Activation still verifies health and rolls back to the prior target on failure.

### Operations

```bash
ssh bna-agent 'sudo -n docker compose -p signature-required ps'
ssh bna-agent 'sudo -n docker compose -p signature-required logs --tail 80 web tunnel'
ssh bna-agent 'df -h /; free -h'
# stop the public game stack without touching Build & Assets:
ssh bna-agent 'cd /opt/games/signature-required && sudo -n docker compose -p signature-required down'
# start it again:
ssh bna-agent 'cd /opt/games/signature-required && sudo -n docker compose -p signature-required up -d'
```

`stop`/`down` makes the public hostname return a Cloudflare tunnel error (no
stale content); TLS, DNS and tunnel definitions remain, so starting the stack
again restores the URL.

## Free-tier guardrails

- The tenancy's two Ampere A1 VMs already use the current Always Free Arm
  allowance (2 OCPUs / 12 GB total). This deployment adds no compute instance
  and does not resize `bna-prod`.
- Boot volumes were at 141 GB of 200 GB before deployment; two game releases add
  roughly 0.6 GB. Old releases are pruned automatically.
- Outbound traffic counts against the account-wide 10 TB/month Always Free
  allowance (Cloudflare's proxy does not remove origin egress). A fresh player
  downloads about 100 MB to reach READY and at most about 300 MB for a complete
  load; sharing with friends is far below the allowance.
- The existing root budget `dblab-zero-spend-guard` ($1/month, alerts at 1% of
  actual and forecast spend) remains in place. If the game is ever promoted to
  a large public audience, add traffic/usage monitoring before sharing widely.
- Container logs are rotated (10 MB × 3 per container); resource limits keep
  the static server and tunnel from starving Build & Assets.
