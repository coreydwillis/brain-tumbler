# Multiplayer Architecture & Mechanics

Brain Tumbler adapts the core multiplayer model of `sm64coopdx` to *Psychonauts* (2005).

## Independent Levels
Players are **not** tethered to the same map:
- Each player's active level code (e.g., `CAMA` for the Whispering Rock campgrounds, `MMI1` for Milkman Conspiracy, `BVES` for Black Velvetopia) is tracked in `gNetworkPlayers[]`.
- Remote player puppets are spawned and updated at 30 Hz (smoothly interpolated on the client) **only** for peers currently in the same level as you.
- When a peer leaves your level, their puppet is removed.

## Area-Host Authority
For every occupied level, the lowest-indexed connected player currently in that level is automatically elected **Area Host** (`is_area_host = true`):
- The Area Host authoritatively publishes `EntitySnapshot` updates for collectibles, doors, switches, and enemies in that level.
- Entity snapshots are routed **only** to peers in the same level to minimize bandwidth.
- If the Area Host leaves the level or disconnects, authority migrates automatically to the next player in that level.
- If the room's host leaves, another player becomes the host. See [When the Host Leaves](networking.md#when-the-host-leaves).

## Shared Campaign Progression (`SavedProgression`)
Even when players split up across different Mental Worlds, `SavedProgression` deltas merge across the lobby:
- Unlocked PSI powers (Marksmanship, Pyrokinesis, Telekinesis, Invisibility, Clairvoyance, Levitation, Shield, Confusion)
- PSI Rank & Arrowheads
- Unlocked Minds bitmask
- Collected Camper Brains (19) & Scavenger Hunt Items (16)

## Sync Tables & Late Joiners
Brain Tumbler provides `gGlobalSyncTable` (lobby-wide key-value state) and `gPlayerSyncTable[i]` (per-player key-value state), modeled directly on `sm64coopdx`:
- Changes replicate automatically with revision-based conflict resolution.
- Late-joining clients automatically receive a full snapshot of both tables upon handshake.
- Dropped peers are detected via 1 Hz `KeepAlive` messages and removed after 5 seconds.
