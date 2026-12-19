# PsyNet server reference

**For 1.1.0, use the [PsyNet 2 setup guide](psynet-2.md).** The original protocol below is for 1.0 clients. Upgrade all players and the relay together to use encrypted rooms and automatic ICE.

Inspired by **`sm64coopdx`'s CoopNet**, `psycoopdx` includes an open-source, MIT-licensed, zero-dependency dedicated UDP matchmaking, NAT hole-punching, and symmetric-NAT relay server (`psycoop_relay`).

This lets friends on **Linux, macOS, and Windows** play *Psychonauts* online together **without Tailscale, third-party VPNs, or router port forwarding**.

## How PsyNet Works
1. **Select "Online Relay" in Host Lobby:** Enter your dedicated `psycoop_relay` server address (`hostname:27779` or `IP:27779`), click **Test** to verify reachability & server name (`PSYRELAY1|PING` -> `PONG`), and use the generated **Room Code** (e.g. `CAMP-482`).
2. **1-Step Online Invites (Zero Extra Fields):** Click **Copy Invite** on the Host Share Card to copy a single string like `CAMP-482@play.yourserver.com:27779` (or `psycoop://play.yourserver.com:27779/CAMP-482`). Friends paste that one string under **Join Lobby -> Invite / Room Code** and click **Join & Launch** - both the relay server and room code are filled automatically!
3. **Public Online Server Browser:** Friends can also switch Join Lobby to **Online Browser**, enter the relay server, and click **Refresh** (`PSYRELAY1|LIST` + `LIST_END`) to see all public servers, player counts, worlds, gamemodes, and password locks.
4. **Automatic NAT Hole-Punching + Symmetric-NAT Fallback:**
   - When a Client joins a room (`PSYRELAY1|JOIN`), `psycoop_relay` sends `PEER` to the Client and `PUNCH` to the Host so both devices punch a direct low-latency UDP connection (3 punch probes for reliable router traversal).
   - If either player is behind strict/symmetric NAT (CGNAT, mobile hotspot, college Wi-Fi) and direct UDP does not connect within **1.5 seconds**, `psycoopdx` automatically switches to **`PSYR` binary packet tunneling** through `psycoop_relay` - gameplay continues seamlessly.

## Hosting Your Own Dedicated `psycoop_relay` Server
`psycoop_relay` uses under **5 MB RAM**, has zero runtime dependencies, and ships with production deployment configs so you can run a permanent community or friends-only relay server in minutes:

### Option 1: Docker Compose (Recommended for any Linux VPS / Home Server)
```bash
# Open UDP port 27779 in your server firewall, then start the dedicated container:
docker compose -f docker/docker-compose.relay.yml up -d --build
```

### Option 2: Fly.io Cloud Deploy (Global Dedicated UDP, Zero Server Maintenance)
```bash
fly launch --config deploy/fly.toml --no-deploy
fly ips allocate-v4
fly deploy --config deploy/fly.toml
# Connect from the launcher using: <your-app-name>.fly.dev:27779
```

### Option 3: Linux `systemd` Service (Hardened)
```bash
sudo install -m 755 psycoop_relay /usr/local/bin/psycoop_relay
sudo cp deploy/psycoop-relay.service /etc/systemd/system/psycoop-relay.service
sudo systemctl daemon-reload && sudo systemctl enable --now psycoop-relay
sudo ufw allow 27779/udp
```

### Option 4: Direct Prebuilt Binary (Linux, macOS, Windows Releases)
```bash
./psycoop_relay --port 27779 --name "My Community Relay" \
                --motd "Welcome to Whispering Rock!" \
                --status-json /var/run/psycoop-relay-status.json \
                --max-rooms 256 --blocklist /path/to/external_wordlist.txt
# Or load settings from an INI file:
./psycoop_relay --config /etc/psycoop-relay.ini
# Query live server uptime, room counts, peers, and relayed packets (used by Docker HEALTHCHECK):
./psycoop_relay --health-check 127.0.0.1:27779
```

## Built-In Flood Protection, MOTD & Operator Metrics
- **Per-IP Control Rate Limiting:** Automatically caps control commands (`REGISTER`, `LIST`, `PING`, `JOIN`, `STATS`) per source IP (40/sec sliding window) and replies `PSYRELAY1|RATE_LIMIT` on flood attempts while leaving active gameplay packets unaffected.
- **Server MOTD (`--motd` / `PSYCOOP_RELAY_MOTD`):** Optional custom banner delivered in `PSYRELAY1|PONG` and `PSYRELAY1|STATS` and shown directly inside the Linux, macOS, and Windows launchers' Relay Status bar.
- **Atomic JSON Status Snapshots (`--status-json <path>` / `PSYCOOP_RELAY_STATUS_JSON`):** Writes a clean JSON snapshot (`server_name`, `motd`, `port`, `uptime_sec`, `public_rooms`, `total_rooms`, `total_players`, `relayed_packets`, `rate_limited_drops`, and public `rooms[]`) on startup, room changes, and every 5 seconds for web dashboards and Discord bots.
- **Live Health & Stats (`PSYRELAY1|STATS`):** Returns `PSYRELAY1|STATS|<uptime_sec>|<public_rooms>|<total_rooms>|<connected_clients>|<relayed_packets>|<max_rooms>|<server_label>[|<motd>]`, wired directly into `docker/Dockerfile.relay` via `HEALTHCHECK`.

## Environment / INI Configuration
You can also configure PsyNet directly via `psycoopdx.ini` or environment variables:

```ini
[psycoopdx]
mode = host
port = 27777
relay_host = play.example.com
relay_port = 27779
room_code = CAMP-482
unlock_all_powers = false
```
Or `PSYCOOP_RELAY_HOST`, `PSYCOOP_RELAY_PORT`, `PSYCOOP_ROOM_CODE`, `PSYCOOP_UNLOCK_ALL_POWERS`.
