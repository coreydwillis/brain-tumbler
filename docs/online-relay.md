# PsyNet - Open-Source Online Matchmaking & Relay Guide

Inspired by **`sm64coopdx`'s CoopNet**, `psycoopdx` includes an open-source, MIT-licensed, zero-dependency UDP matchmaking, NAT hole-punching, and symmetric-NAT relay server (`psycoop_relay`).

This lets friends on **Linux, macOS, and Windows** play *Psychonauts* online together **without router port forwarding or third-party VPNs**.

## How PsyNet Works
1. **Select "Online (PsyNet Relay)" in Host Lobby:** Enter your `psycoop_relay` server address (`hostname:27779` or `IP:27779`), click **Test** to confirm reachability (`PSYRELAY1|PING` -> `PONG`), and use the generated **Room Code** (e.g. `CAMP-482`). When launched, `psycoopdx` sends periodic `PSYRELAY1|REGISTER` heartbeats to `psycoop_relay`.
2. **Online Server Browser or Room Code Join:** Friends switch Join Lobby to **Online Server Browser**, enter the same relay server, and click **Refresh** (`PSYRELAY1|LIST` + `LIST_END`) to see public rooms immediately, or switch to **Invite / Room Code** to join an unlisted private room directly.
3. **Automatic NAT Hole-Punching + Symmetric-NAT Fallback:**
   - When a Client joins a room (`PSYRELAY1|JOIN`), `psycoop_relay` sends `PEER` to the Client and `PUNCH` to the Host so both devices punch a direct low-latency UDP connection.
   - If either player is behind strict/symmetric NAT (CGNAT, mobile hotspot, college Wi-Fi) and direct UDP does not connect within **1.5 seconds**, `psycoopdx` automatically switches to **`PSYR` binary packet tunneling** through `psycoop_relay` - gameplay continues seamlessly.

## Running Your Own Open-Source `psycoop_relay` Server
Every Linux, macOS, and Windows release archive includes the prebuilt `psycoop_relay` binary (zero runtime dependencies, <100 KB, <5 MB RAM):

```bash
# Run on default UDP port 27779 (open UDP 27779 in your VPS/server firewall)
./psycoop_relay 27779
# Or with explicit flags:
./psycoop_relay --port 27779 --blocklist /path/to/external_wordlist.txt
```

### Quick Test on Localhost or LAN
```bash
# Terminal 1: Start relay
./psycoop_relay 27779

# Host Launcher: Set "PsyNet Relay Server" = <server-ip>:27779, "Room Code" = CAMP-101 -> Host & Launch
# Client Launcher: Set "PsyNet Relay Server" = <server-ip>:27779 -> Click Refresh -> Click Join!
```

## Environment / INI Configuration
You can also configure PsyNet directly via `psycoopdx.ini` or environment variables:

```ini
[psycoopdx]
mode = host
port = 27777
relay_host = relay.example.com
relay_port = 27779
room_code = CAMP-101
```
Or `PSYCOOP_RELAY_HOST`, `PSYCOOP_RELAY_PORT`, `PSYCOOP_ROOM_CODE`.
