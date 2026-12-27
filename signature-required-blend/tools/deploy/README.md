# Deploy — Signature Required on dbserver-agent

Tailnet-only URL: **https://signature-required.100.86.50.107.nip.io/** (host Caddy, `tls internal`).

## Layout

| Where | What |
|---|---|
| Mac `WebBuildTest/Wasm/` | packaged Wasm stage (`BuildCookRun -platform=Wasm … -package -archive`) |
| Mac `tools/deploy/` | source of truth for everything below |
| server `/opt/dblab/releases/<stamp>/` | stage snapshot per deploy |
| server `/opt/dblab/current` | symlink → live release |
| server `/opt/dblab/serve_stage.py` | static server inside the container (UE hosting contract) |
| server `/opt/dblab/docker-compose.yml` | `dblab-web` on `127.0.0.1:8787` → container `:8080` |
| server `/etc/caddy/sites/signature-required.100.86.50.107.nip.io.caddy` | Caddy drop-in: `tls internal` + `reverse_proxy 127.0.0.1:8787` |
| server `/opt/games/README.md` | port registry (`dblab` → `127.0.0.1:8787` → `/opt/dblab`) |

## Deploy

```bash
# 1. (re)build the stage (see tools/ue/WEB_BUILD.md), then:
cd signature-required-blend/tools/deploy
./deploy.sh
```

`deploy.sh` rsyncs `WebBuildTest/Wasm` into a new release dir, flips the `current` symlink,
recreates the `dblab-web` container, installs the Caddy drop-in only if changed
(`caddy validate` + `systemctl reload`, never restart), and pings the live URL.

## Rollback

```bash
ssh dbserver-agent 'ls /opt/dblab/releases'
ssh dbserver-agent 'cd /opt/dblab && ln -sfn releases/<old> current && docker compose up -d --force-recreate'
```

## Why a small Python server in the container

Host rules (UE `Engine/Platforms/Wasm/Docs/Deploy.md`):

- COOP `same-origin`, COEP `require-corp`, CORP `cross-origin`, `Cache-Control: no-cache`,
  `X-Content-Type-Options: nosniff` on every response; no `Server` banner.
- MIME: `.wasm` → `application/wasm`, `.js` → `text/javascript`, `.json` → `application/json`,
  `.ucas`/`.utoc`/`.pak` (and unknown) → `application/octet-stream`.
- Range requests → **206 raw** bytes with `Content-Range`, never `Content-Encoding`.
- `.br` siblings → only for whole-file GET/HEAD without `Range` that accepts `br`
  (`Content-Encoding: br`, `Vary: Accept-Encoding`); direct `*.br` → 404.
- No on-the-fly compression anywhere: neither in the container nor in the host Caddy site
  (the `/opt/games/templates/ue-web.caddy.tpl` `encode zstd gzip` + `immutable` rules are
  intentionally **not** used).

Caddy's `file_server { precompressed br }` serves `.br` even for Range requests (breaks raw-206
container reads), so the container uses `python:3.12-alpine` + `serve_stage.py` (stdlib only,
read-only rootfs, `cap_drop: ALL`, `no-new-privileges`, port bound to `127.0.0.1` only).

## Verify

```bash
# CA cert for Caddy's internal root (once, from the server)
ssh dbserver-agent 'sudo -n cat /var/lib/caddy/.local/share/caddy/pki/authorities/local/root.crt' \
  > ~/.config/opencode/dblab-caddy-root.crt && chmod 600 ~/.config/opencode/dblab-caddy-root.crt

E="/Users/dblab/Development/Operations/unreal-engine/UE_5.9"
PYW="$E/Engine/Binaries/ThirdParty/Python3/3.13/Mac/bin/python3"
U=https://signature-required.100.86.50.107.nip.io/

SSL_CERT_FILE=~/.config/opencode/dblab-caddy-root.crt \
  "$PYW" "$E/Engine/Platforms/Wasm/Build/Tools/deploy/webdoctor.py" "$U"

# browser boot (self-signed internal CA → ignore cert errors for the test only)
/Users/dblab/ue-web-venv/bin/python "$E/Engine/Platforms/Wasm/Build/Tools/web/webrun.py" run \
  --url "$U" --fixture boot --chrome-arg=--ignore-certificate-errors --out /tmp/webrun_live_boot
```

Quick curl matrix:

```bash
CA=~/.config/opencode/dblab-caddy-root.crt; U=https://signature-required.100.86.50.107.nip.io
curl -sS --cacert $CA -D - -o /dev/null $U/ | grep -iE 'HTTP/|cross-origin|cache-control|content-type'
curl -sS --cacert $CA -H 'Accept-Encoding: br' -D - -o /dev/null \
  $U/SignatureRequired/Binaries/Wasm/SignatureRequired.wasm | grep -iE 'HTTP/|content-(type|length|encoding)|vary'
curl -sS --cacert $CA -H 'Accept-Encoding: br' -r 0-99 -D - -o /dev/null \
  $U/SignatureRequired/Content/Paks/SignatureRequired-Wasm.ucas | grep -iE 'HTTP/|content-(range|type|encoding)'
curl -sS --cacert $CA -o /dev/null -w '%{http_code}\n' $U/_headers   # 404
```

## Sharing with a friend (tailnet vs public)

The deploy URL above is **tailnet-only** (`100.86.50.107` is a Tailscale IP). For a real Let's Encrypt
cert and easy sharing, the server also has:

- **Tailnet-only**: `https://dbserver.tail7ef542.ts.net:8443/` — `sudo tailscale serve --https=8443 --bg 8787`
  on `dbserver-agent`. Verified: webdoctor all passed, webrun boot PASS. Only your own tailnet devices
  (or a friend you share the `dbserver` node with) can open it.
  **Do not use `--https=443`**: it hijacks the tailnet IP's port 443 and breaks the host Caddy sites
  (`*.100.86.50.107.nip.io`). Port 8443 avoids the clash.
- **Public link (Funnel)**: one-time admin enable at
  `https://login.tailscale.com/f/funnel?node=nz8gdeYnb111CNTRL`, then
  `sudo tailscale funnel --https=8443 --bg 8787` → `https://dbserver.tail7ef542.ts.net:8443/`
  becomes reachable from the internet (anyone with the link; no Tailscale needed by the friend).
  Turn off with `sudo tailscale funnel --https=8443 off` / `sudo tailscale serve --https=8443 off`.
- Cloudflare quick tunnel was tried and rejected: it decodes the `.br` wasm, re-compresses on the fly
  with gzip, and the 202 MB download stalled in the browser test.

## Notes

- `check_stage.py` passes all structural checks but its release scan reports 6 findings for
  `dblab` in `shell/intro.js` and the paks — that is the intentional dblab branding
  (`DBLAB | Dblab`, `dblab_fixie`), not a leaked hostname. Tailnet-only deploy, accepted.
- Current stage is a **Development** build; Stage 6 swaps in the Shipping package.
- To change the container/Caddy config: edit `serve_stage.py`, `docker-compose.yml` or the
  `*.caddy` drop-in here, then rerun `./deploy.sh` (it syncs the files and reloads Caddy only
  when the drop-in differs).
