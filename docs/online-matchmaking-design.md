# Open-Source Online Matchmaking & Nebula Friend-Invite Design

> **This is the original plan, kept for its reasoning.** Online play was built as PsyNet 2, which works differently: see [Host a PsyNet 2 Server](psynet-2.md) and the [PsyNet protocol](https://github.com/coreydwillis/psynet-server/blob/main/docs/protocol.md). The Nebula friend invites weren't built.

Brain Tumbler uses a permissive **MIT-licensed** networking stack so every platform (Windows, macOS, Linux, GOG, and Steam) can play together without proprietary SDKs or developer-portal keys.

## Why Not GOG Galaxy `IMatchmaking` Inside *Psychonauts*?
- `galaxy::api::Init(InitOptions(clientID, clientSecret))` requires a GOG-issued product `clientID` and `clientSecret`. *Psychonauts* (2005) does not have GOG Galaxy multiplayer credentials.
- The GOG Galaxy SDK (`GalaxyApi.h`, `Galaxy*.dll`, `libGalaxy*.dylib`) is proprietary and incompatible with MIT distribution.
- `nebula-gog` already handles **Comet** (`imLinguin/comet`) for games that ship native GOG Galaxy support, while Brain Tumbler provides its own open-source crossplay transport.

---

## Architecture: Two Complementary Layers

### 1. Open-Source UDP Rendezvous & Lobby Service (`psycoop-relay`, MIT)
A tiny, stateless/in-memory UDP + HTTP(S) rendezvous server (self-hostable or community-hosted, ~300 lines of Python/Go/Rust) that reuses Brain Tumbler's existing UDP socket (`27777`) for **NAT hole-punching** and **public/friends-only lobby browsing**:

1. **Lobby Registration (`POST /lobbies` or UDP `RendezvousRegister`)**:
   - Host sends `{ room_code, host_name, gamemode, start_level, player_count, max_players, visibility: "public"|"friends"|"private" }` from its bound UDP game socket (`27777`) so the rendezvous server observes the host's **public NAT-mapped `ip:port`**.
   - Host refreshes registration every 15s (auto-expires after 45s).
2. **Lobby Discovery (`GET /lobbies`)**:
   - Launchers (GTK4 Flatpak, macOS SwiftUI, and `nebula-gog`) query `/lobbies` alongside LAN `27778` broadcasts to show both LAN and online lobbies in the **Join Game** tab.
3. **UDP NAT Hole-Punching (`RendezvousPunch`)**:
   - Client sends a punch request for `room_code` from its bound UDP socket.
   - Rendezvous server sends `PeerPunchInfo(client_public_ip:port)` to Host and `PeerPunchInfo(host_public_ip:port)` to Client.
   - Both sides send 3-5 empty/keepalive UDP packets to each other's public `ip:port` to open the NAT mapping, then normal `HandshakeHello` / `HandshakeWelcome` proceeds directly P2P without manual router port-forwarding.
   - Optional fallback: symmetric-NAT relay forwarding over the same UDP port if direct hole-punch times out after 3 seconds.

### 2. `nebula-gog` Friend-Invite & Presence Bridge
Because `nebula-gog` already manages the user's GOG Galaxy authentication and friends list (`galaxy_social.py`):

1. **Rich Presence / Joinable Status**:
   - When hosting via `nebula-gog` + Brain Tumbler, `nebula-gog` can advertise the active Brain Tumbler session (`room_code`, `gamemode`, `level`) in the friend's Nebula/Galaxy status.
2. **One-Click Friend Invites (`braintumbler://join/<room_code>`)**:
   - Register a `braintumbler://` URI scheme in both the Flatpak `.desktop` and macOS `Info.plist`.
   - In `nebula-gog`, clicking **Invite Friend** sends the `braintumbler://join/PSY-...` invite link (or room code) via GOG chat/social.
   - Clicking an invite launches Brain Tumbler directly into **Join Game** pre-filled with that room code / punched endpoint.
