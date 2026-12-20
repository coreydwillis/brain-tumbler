# PsyNet 2 Server Admin Guide

This guide covers operating a PsyNet 2 community server (`psycoop_relay` + STUN) and moderating live lobbies in-game.

---

## 1. How PsyNet 2 Servers Work

PsyNet 2 splits responsibilities between the **dedicated server** (running in Docker on your VPS) and the **in-game lobby host**:

- **Directory & Relay (`psycoop_relay`, UDP 27779):**
  - Lists public rooms in the browser (`REGISTER2` / `LIST2`) without exposing host IP addresses.
  - Forwards encrypted `PSY2` packets as a fallback when direct peer-to-peer NAT hole-punching is blocked by a strict router.
  - Enforces server-wide IP bans, room/host name filtering, room caps, and per-IP rate limits.
- **STUN Service (`stun`, UDP 3478):**
  - Helps peers discover their public UDP mapping so most players connect directly with lower latency.
- **In-Game Host Admin:**
  - Whoever creates a room is the Host of that match. The Host controls gamemodes, playlists, rules, and per-lobby moderation (`/kick`, `/ban`, `/lock`) directly from in-game chat.

---

## 2. Blocking IPs and Usernames Live (Zero Downtime)

The `directory` container mounts `./deploy/admin` read-only at `/etc/psynet` and watches:

- `deploy/admin/banned-ips.txt` (`PSYCOOP_RELAY_BANLIST`)
- `deploy/admin/blocked-names.txt` (`PSYCOOP_RELAY_BLOCKLIST`)

Both files are **hot-reloaded automatically every 5 seconds** whenever their modification time changes. Missing files are ignored on startup and picked up as soon as you create them. No container restart is required.

### Using `scripts/psynet_admin.py` (Recommended)

Run from the repository root on your server (Python 3 standard library only, no dependencies):

```bash
# Ban an IP immediately (drops all control and relay traffic silently)
python3 scripts/psynet_admin.py ban-ip 203.0.113.42 "room spam"

# Remove an IP ban
python3 scripts/psynet_admin.py unban-ip 203.0.113.42

# Block a word or phrase from room codes, host names, and lobby titles
python3 scripts/psynet_admin.py block-name badword

# View all active IP bans and blocked words
python3 scripts/psynet_admin.py list
```

### Editing Files Manually

You can also edit `deploy/admin/banned-ips.txt` and `deploy/admin/blocked-names.txt` directly with `nano` or `vim`:

- One entry per line.
- Lines starting with `#` and inline `# comments` are ignored.
- Example `deploy/admin/banned-ips.txt`:
  ```text
  # Abusive IPs
  203.0.113.42 # spammer
  198.51.100.7
  ```

---

## 3. Routine Upkeep

### Checking Live Rooms and Stats

Query the relay over UDP from the server itself (or remotely by passing your hostname):

```bash
python3 scripts/psynet_admin.py status
python3 scripts/psynet_admin.py status relay.yourdomain.com:27779
```

This queries `PSYRELAY1|STATS` and `LIST2`/`LIST` to show uptime, room counts, relayed packet volume, and every active public lobby.

### Viewing Logs

```bash
docker compose -f deploy/compose.yaml logs -f directory
docker compose -f deploy/compose.yaml logs --tail 100
```

Hot-reload events appear in the `directory` logs with the updated entry count.

### Updating the Server

Pull the latest code and rebuild the containers:

```bash
git pull && docker compose -f deploy/compose.yaml up -d --build
```

### Hetzner Firewall Rules

Keep the Hetzner Cloud Firewall minimal. Only allow:

| Direction | Protocol | Port  | Purpose |
| :--- | :--- | :--- | :--- |
| Inbound | TCP | `22` | SSH administration (restrict to your IP if possible) |
| Inbound | UDP | `27779` | PsyNet 2 Directory & Relay (`psycoop_relay`) |
| Inbound | UDP | `3478` | STUN NAT discovery (`stun`) |

All other inbound ports should remain closed.

---

## 4. In-Game Host Admin Commands

Type these in the in-game chat box (`F3` or `/`; on macOS, `⌥3` or `/`).

### Gamemodes & Playlists (Host Only)

- `/mode <name>`: Switch gamemode (for example: `coop`, `freeroam`, `hideseek`, `hunt`, `koth`, `race`, `infection`, `bossrush`, `crown`, `lava`, `freeze`, `potato`, `bounty`, `br`).
- `/playlist on`: Auto-rotate through party gamemodes between rounds.
- `/playlist chaos`: Auto-rotate party modes with random chaos mutators enabled.
- `/playlist off`: Stop automatic mode rotation.
- `/nextmode`: Immediately advance to the next mode in the playlist.

### Player Voting (Any Player)

Any connected player can start a 20-second majority vote:

- `/vote <mode>`: Vote to switch gamemode (e.g., `/vote lava`, `/vote potato`, `/vote freeze`).
- `/vote <world>`: Vote to warp the lobby to a world (e.g., `/vote milkman`, `/vote camp`).
- `/vote rule <rule>`: Vote to toggle a server rule:
  - `pvp`: Friendly Fire / PvP
  - `lowgrav`: Moon / Low Gravity (50%)
  - `turbo`: Turbo Player Speed (150%)
  - `onehit`: One-Hit KO mode
  - `portal`: Hub Warp Portal
  - `freeroam`: Co-op Free-Roam Override
  - `collision`: Player Collision
- `/yes` / `/no`: Cast your vote during an active poll.

### Lobby Moderation (Host Only)

- `/kick <player> [reason]`: Disconnect a player from the current lobby.
- `/ban <player> [reason]`: Disconnect a player and block them from rejoining this session.
- `/unban`: Clear the current session's lobby ban list.
- `/lock on` / `/lock off`: Prevent or allow new players from joining the lobby.

---

## 5. Always-On Dedicated Host Mode

You can run a 24/7 community lobby from a spare Windows, Linux, or macOS PC (such as a laptop or mini-PC) by enabling the **Always-On Host Mode (Dedicated Lobby)** toggle in the launcher (or setting `dedicated_host = true` in `psycoopdx.ini` / `PSYCOOP_DEDICATED_HOST=1`).

When enabled on a Host:

- **Drop-in / Drop-out Play:** Players can join and leave your room at any time without needing someone sitting at the host keyboard.
- **Automatic Mode Rotation:** For party and competitive modes, the party playlist is enabled automatically at startup so rounds rotate between gamemodes without manual host input.
- **Player Voting (`/vote`):** Connected players can change gamemodes, warp worlds, or toggle server rules on their own using `/vote` and `/yes` / `/no`.

> **Why does this still run Psychonauts?** Psychonauts (2005) is a closed-source binary, so level geometry, physics, and Lua 4.0 scripts currently require a live game instance to host a world. A true headless server with no game window will be possible once the open-source decomp adapter (Issue #6) is ready.

## Invite-only testing
Set PSYCOOP_RELAY_PRIVATE_ONLY=1 in the relay environment or pass --private-only, then restart the relay. All rooms remain unlisted. Use a lobby password for access control and send the invite privately.

A local blocklist adds to the built-in rules and reloads when its modification time changes. Keep the file below 512 KiB and replace it atomically inside its mounted directory. Failed reads preserve the active rules. Names are checked during registration and on room heartbeats.

## Public relay hardening

- Public directories accept PsyNet 2 by default. Keep older clients on a separate, private relay if you enable --allow-legacy. Legacy listings expose host addresses.
- After players update their launchers, set PSYCOOP_RELAY_REQUIRE_LIST_PROOF=1 for the directory service or use --require-list-proof. A browser must return a short-lived token from the same UDP socket before receiving the lobby list. Older browsers need an update to list rooms when this flag is set. Existing full invites still work. The relay bounds control response traffic and work per polling cycle even with the flag off.
- For operator files outside the checkout, set PSYNET_ADMIN_DIR to an absolute path in your Compose environment and shell. Use that path for the admin tool too. Grant the container read access through a dedicated group. Keep the banlist and its notes private and publish only aggregate statistics.
- The launcher enables relay-only for new profiles. This keeps the player's network addresses out of peer discovery. The relay operator still sees source addresses. Private rooms still need a password for access control.
- The relay validates UTF-8. Player names can use up to 32 bytes and lobby names up to 48. Control codes, bidi overrides, and the protocol separator | are rejected. Moderation recognizes full-width Latin substitutions in addition to the shared list.
