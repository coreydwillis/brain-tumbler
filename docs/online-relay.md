# PsyNet Relay Reference

**For `v1.3.0`, use the [PsyNet 2 setup guide](psynet-2.md) and [PsyNet 2 Server Admin Guide](server-admin-guide.md).** The launcher connects to the community PsyNet 2 directory by default under **Online (PsyNet)**, using automatic direct P2P via libjuice/ICE with encrypted relay fallback. This page documents `psycoop_relay` CLI flags, deployment templates, and the legacy v1.0 relay protocol.

Inspired by `sm64coopdx`'s CoopNet, `psycoopdx` includes an open-source, MIT-licensed, zero-dependency UDP matchmaking, NAT hole-punching, and relay server (`psycoop_relay`). It allows players on Linux, macOS, and Windows to play *Psychonauts* online without Tailscale, VPNs, or router port forwarding.

## Connecting to a Custom Relay in the Launcher
1. Leave **Online (PsyNet)** selected in **Host Game** or **Join Game**.
2. Expand **Advanced: Custom Server & Local Relay** and enter your server address (`hostname:27779` or `IP:27779`).
3. Share the short room code (such as `CAMP-571`) if everyone uses the same directory, or share the full invite string (`CAMP-571@play.yourserver.com:27779` or `psycoop://play.yourserver.com:27779/CAMP-571`). Friends paste it directly into **Join Game**.

## Hosting `psycoop_relay`

`psycoop_relay` uses under 5 MB RAM and has zero runtime dependencies. For full PsyNet 2 (directory + encrypted relay + STUN), use `deploy/compose.yaml` as documented in [Host PsyNet 2 on One Machine](psynet-2.md). Standalone deployment options for `psycoop_relay` are below.

### Option 1: Docker Compose (PsyNet 2 Full Stack - Recommended)
```bash
# Open UDP 27779 (PsyNet 2) and UDP 3478 (STUN) in your firewall:
docker compose -f deploy/compose.yaml up -d --build --wait
```

For relay-only Docker without STUN:
```bash
docker compose -f docker/docker-compose.relay.yml up -d --build
```

### Option 2: Fly.io Cloud Deploy
```bash
fly launch --config deploy/fly.toml --no-deploy
fly ips allocate-v4
fly deploy --config deploy/fly.toml
# Connect using: <your-app-name>.fly.dev:27779
```

### Option 3: Linux `systemd` Service
```bash
sudo install -m 755 psycoop_relay /usr/local/bin/psycoop_relay
sudo cp deploy/psycoop-relay.service /etc/systemd/system/psycoop-relay.service
sudo systemctl daemon-reload && sudo systemctl enable --now psycoop-relay
sudo ufw allow 27779/udp
```

### Option 4: Direct Prebuilt Binary (Linux, macOS, Windows)
```bash
./psycoop_relay --port 27779 --name "My Community Relay" \
                --motd "Welcome to Whispering Rock" \
                --status-json /var/run/psycoop-relay-status.json \
                --max-rooms 256 --blocklist /path/to/blocked-names.txt \
                --banlist /path/to/banned-ips.txt
# Or load settings from an INI file:
./psycoop_relay --config /etc/psycoop-relay.ini
# Query live server uptime, room counts, peers, and relayed packets:
./psycoop_relay --health-check 127.0.0.1:27779
```

## Flood Protection, Hot-Reload Moderation & Metrics
- **Per-IP Control Rate Limiting:** Caps control commands (`REGISTER`, `LIST`, `PING`, `JOIN`, `STATS`) per source IP (40/sec sliding window) and replies `PSYRELAY1|RATE_LIMIT` on flood attempts without interrupting active gameplay packets.
- **Hot-Reload IP Banlist & Username Blocklist:** `--banlist` (`PSYCOOP_RELAY_BANLIST`) and `--blocklist` (`PSYCOOP_RELAY_BLOCKLIST`) are checked every 5 seconds and reloaded automatically when modified on disk. Manage them live with `scripts/psynet_admin.py` (see [PsyNet 2 Server Admin Guide](server-admin-guide.md)).
- **Server MOTD (`--motd` / `PSYCOOP_RELAY_MOTD`):** Optional custom banner delivered in `PSYRELAY1|PONG` and `PSYRELAY1|STATS`.
- **Atomic JSON Status Snapshots (`--status-json <path>` / `PSYCOOP_RELAY_STATUS_JSON`):** Writes a JSON snapshot (`server_name`, `motd`, `port`, `uptime_sec`, `public_rooms`, `total_rooms`, `total_players`, `relayed_packets`, `rate_limited_drops`, and public `rooms[]`) on startup, room changes, and every 5 seconds for web dashboards and Discord bots.
- **Live Health & Stats (`PSYRELAY1|STATS`):** Returns `PSYRELAY1|STATS|<uptime_sec>|<public_rooms>|<total_rooms>|<connected_clients>|<relayed_packets>|<max_rooms>|<server_label>[|<motd>]`, used by `docker/Dockerfile.relay` via `HEALTHCHECK`.

## Environment / INI Configuration
You can also configure a custom directory or relay via `psycoopdx.ini` or environment variables:

```ini
[psycoopdx]
mode = host
port = 27777
relay_host = play.example.com
relay_port = 27779
room_code = CAMP-571
unlock_all_powers = false
```
Or `PSYCOOP_RELAY_HOST`, `PSYCOOP_RELAY_PORT`, `PSYCOOP_ROOM_CODE`, `PSYCOOP_UNLOCK_ALL_POWERS`.
