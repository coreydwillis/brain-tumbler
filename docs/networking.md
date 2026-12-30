# Game Networking

How the games in a room talk to each other. For the online server and how players find each other, see [Host a PsyNet 2 Server](psynet-2.md).

The code is in `src/net/`: `network_manager.cpp` (what each message does), `peer_channel.h` (delivery), `packet.h` and `serializer.h` (message formats), and `psynet.cpp` and `udp_transport.cpp` (sending the bytes).

## Protocol 13

Narrative Combat is a shared host rule. Protocol 13 keeps games that do not know this rule from joining the same session. The PsyNet 2.8 server accepts numeric game versions. Before releasing a protocol 13 build, update the Psychonauts version in the PsyNet game registry and publish the updated server metadata. The pinned server remains compatible with the wire format.

## Switching out of Co-op

When the host selects another mode, each player reloads their current map with a fresh game state. This removes story gates left by Co-op. Switching between non-story modes does not reload the map. Returning to Co-op reloads with the host's saved story values. The host sends progression, world events and collected items in order before clients reload, including players who joined during another mode or reconnected. Replay is negotiated during the handshake and requires the reliable channel. Older hosts and clients retain their existing local-snapshot behavior, so all players need an updated build for late-join restoration. Players use the map's normal spawn point on reload.

The transition is handled in network_manager.cpp with ModeLevelTransition. Check the host and a guest in a gated area in the game before signing off on the change.

## Delivery

UDP loses packets, and the PsyNet relay drops anything over 400 packets a second from one address. Each pair of games has a channel that handles both:

- **Messages that must arrive**, such as chat, world events, sync tables and level changes, are numbered and resent until the other game confirms them. They arrive once and in order.
- **Player and NPC positions** are sent once. A newer player position replaces one still waiting.
- **Everything is bundled.** Up to 1,200 bytes of messages share one packet, 30 times a second. Over the relay, the host uses a 330-packet-per-second budget and takes turns between players when there isn't room. When the budget runs low, the host queues their control messages in order and skips position updates.
- **A full queue ends the connection.** If the other game stops confirming messages, the host disconnects that player, and a guest connects again.

Joining, leaving and kicking don't use the channel, because it doesn't exist yet or is about to close.

## Encryption

Every game uses the same encrypted links (`PsyNet` in `psynet.cpp`): a Noise key exchange with the host's key, then authenticated packets with a replay window. Online they go through the PsyNet server (`start`). LAN and direct IP games send them straight to the other computer (`start_direct`):

1. The guest sends `Q` with a random link ID, padded so the answer isn't bigger.
2. The host answers `K` with its key and a cookie made from the guest's address and link ID. It keeps nothing yet.
3. The guest sends `R` with the cookie and its half of the key exchange. Now the host makes the link, up to 200 times in 10 seconds for one address.
4. Everything after that is a `D` packet. If a new one arrives from another address, the link moves there, so a player whose Wi-Fi changes stays in the game.

- The host makes a new key for each session. Its fingerprint is the host code that `/invite` shows. With one in the address (`address#CODE`), a guest refuses any other host. A guest who reconnects accepts only the host they had.
- A password is checked against the host's key too (`join_proof`), so someone in between who shows each side a key of their own can't pass on the answer.
- Without a password or a code in the address, nothing stops someone in between except comparing the codes.
- The one unencrypted answer is to a join from version 2.1.5 or older: that it needs to update (`refuse_older_version`). A newer game that joins an older host gets no answer and times out.

## When the Host Leaves

If the host leaves or its game stops responding, another player becomes the host and the others join them. The room keeps its code, name, password and rules, and players keep their wins. A round that was running starts again once everyone's back. If the host crashed, moving can take up to a minute, because the last room has to time out first.

The host can turn this off with **New Host When You Leave** in the Host page's Rules or the in-game menu, or `host_migration = false` in `brain-tumbler.ini`. Then the game ends for everyone when they leave.

How it works:

- The host picks the player who's next and tells everyone in advance (`nextHost`). It's the lowest player number that others can reach.
- Each guest makes a key for hosting and shares its fingerprint (`hostKey`). The others accept only that key, so nobody else can take the room code or address and pose as the next host. Invites from the last host stop working if they have a `#` part, so send a new one.
- On a LAN, the host shares the next host's address. It only does this for home network and VPN addresses.
- On a LAN, the next host can be the one who lost their connection, while the others play on. So after taking over, they ask the last host every 2 seconds to prove that it's still there, for 5 minutes or until someone joins them. If it answers, they go back to it (`look_for_lost_host`). What they did alone doesn't reach the group's story. A computer with no network at all waits for one instead of taking over.
- The new host moves to slot 0 and keeps what every guest already has: synced values, world events and collected items. `hostRules` holds the mode settings that only the host knows.
- The next host gets the bans in advance, and nobody else does (`send_bans_to_next_host`): the newest 200, with IDs and names but no addresses.

What doesn't carry over: the lobby lock, the playlist and chaos mutators. A mod's game mode needs its mod on the new host. Without it, the game changes to Free-Roam Hangout and says so in the chat. In Co-op, the story goes on saving on the new host's computer (`keep_story_after_takeover`), in the slot that has the same story or in a free one, never over another story. See [Saving a Co-op Story](multiplayer-modes.md#saving-a-co-op-story). When the last host may still be there, that starts after a minute, so a short dropout doesn't use up a slot. A dedicated server, or a game joined over the internet by IP address, still ends when its host does.

## Which Story It Is

Each co-op story has a random ID, which is in its save file as `story`. The host shares it as `story` in the global table, with a second random ID for this room and the time the story was last saved before it. A new host goes on with the same three.

- A save with the same ID is the same story. It's newer when it's from another room and was saved more than 2 minutes after the host's (`copy_is_newer`). A guest with a newer one tells the host its area, rank and age as `storyCopy`.
- A guest keeps a copy from what the host has shared (`write_kept_story`): the whole story when they join, with what was collected in every level (`CollectedList`), and each change after that. It stops when a party mode starts, before its unlocks arrive.
- The IDs say nothing about a player or a computer. The name in **With Raz** is only in the save file.

## Recognizing a Banned Player

A ban keeps someone out by an ID, so a new name doesn't get them back in (`player_id.cpp`). It also goes by name online, and by address on a LAN.

- Each installation makes a random secret the first time it joins a game, and keeps it in `player.key` next to the co-op saves. It never leaves the computer.
- Each room has a key. The host sends it with the join challenge (`HandshakeChallenge`), signed together with the fingerprint of the host's own key, so a host can't show another room's key.
- The guest makes a signing key from its secret and the room's key, and signs the challenge with it. The ID is the first 32 characters of the public half. It's different in every room, so two hosts can't tell that they met the same player.
- The host checks the signature, up to 10 times at once and then twice a second for each link. A wrong one is refused. A game that sends none can still join, and can be banned only by name or address.
- A room's key lasts as long as the room, and the next host gets it with the bans. A dedicated server keeps it with its bans in `server-bans.txt`.

Deleting `player.key` makes someone a new player, so this stops the usual case, not every case.

## Loading the Next Level Together

In a co-op story the host leads. In its last frame before a load, it shares the next level as `nextLevel`, after everything else from that frame. Messages arrive in order, so a guest who reads it has the whole story, and starts the same load.

- A guest waits for the end of their own scene, and until the host's positions stop. If they go on, the game ignored the load, and everyone stays.
- A guest who gets there first keeps their own story changes until the host is there. Otherwise the host's game could learn that a level's first scene has played before it plays it.
- Without `nextLevel`, or when the load failed, a guest follows a second after the host arrives, as before.

## Coming Back After Dropping Out

The host and each player agree on a random token as the player joins (`PsyNet::make_token`). The token itself is never sent, so nobody on the same network can read it. The game keeps it until it's closed, and proves it has it the next time it joins. For 5 minutes after someone drops out, their token gets them back in when the room is locked, or when a full room still holds their old place. They keep their place, wins and score, even under a new name. A kick or ban ends the token. After a restart, or with a new host, wins go by name.

When nothing came from a player for a while, for example because their computer was busy loading a level, the host gives up their place. If they send again within 3 minutes, the host answers with `Dropped` and the number from their `Hello`, at most once a second. Their game then asks for its place back at once instead of waiting until it notices by itself. An address that had no place gets no answer.

What a player changes in a co-op story while their connection is gone is sent once they're back.

## Asking the PsyNet Server About a Room

`query_online_room` in `src/net/online_lobbies.cpp` asks for one room by its code (`LOOKUP3`), listed or not, and the menu shows the answer before it joins. The server never gives the host's address. It answers 20 different codes a minute for each internet connection, so the menu asks once, when the code is entered, and not again while the room is shown. Without an answer in a second, the game joins as it would without asking.

A host registers its room at once, and also asks for a proof of its address (`PROVE`). It registers again with that proof, which gives it a place when the server is full. The [protocol](https://github.com/coreydwillis/psynet-server/blob/main/docs/protocol.md) has both messages.

## The Shared Purse

Arrowheads, PSI cards, PSI cores and cobwebs are one purse for the whole room, in every mode. The host keeps the count, in `tick_purse` in `src/net/network_manager.cpp`.

- Each game looks at its own numbers every frame. A change is something its player found or spent, and goes into a running sum for that player.
- A player sends the whole sum in a `Purse` packet, at most four times a second. The host adds what's new since the last one, so a packet that's lost or arrives twice changes nothing.
- The host answers everyone with what's left, and with how much of each player's sum it has counted. A player's game shows that, plus their own changes that aren't counted yet. A new host goes on from the same list, so nothing counts twice after a change of host.
- The purse stops at 0. If two players spend the last arrowheads at the same moment, both keep what they bought.
- As a level starts, the game gets the shared numbers after a second, and changes count from then on. A pickup that another player found never counts here.

## Working with Other Versions

Players can only play together when their games have the same `kProtocolVersion`, in `src/net/packet.h`. The host checks it when someone joins. A game with another version is refused and told who has to update.

| Version | `kProtocolVersion` |
| :--- | :--- |
| 2.0.0 to 2.0.2 | 2 |
| 2.0.3 | 3 |
| 2.1.0 to 2.1.3 | 4 |
| 2.1.4 and 2.1.5 | 5 |
| 2.1.6 | 6 |
| 2.1.7 | 7 |
| 2.1.8 | 10 |
| 2.1.9 | 11 |
| 2.1.10 | 12 |
| Current development | 13 |

[Packets](developer-guide.md#packets) says when to raise it. Between versions that share a number:

- A game says what it supports in one extra byte at the end of `Hello` and `Welcome`. Add a feature bit in `peer_channel.h` for anything the last release couldn't read.
- Add new fields at the end of a message, and read them only if they are there.
- Never change what an existing field means.

A new message type is delivered reliably unless you add it to `PeerChannel::is_reliable`.

## What the Host Checks

A guest's game can be modified, so the host treats everything it sends as untrusted:

- A message must come through the encrypted link that joined as that player.
- A joiner gets a place, and any of the game's state, only after sending back the random value in the host's `HandshakeChallenge` (`join_challenge`). Their password goes into the answer, so what is sent differs each time.
- Guests can't set scores, roles or who is out. In their own table they can change only the values in `src/sync/guest_values.h`, plus those a mod allows. Add a new one there.
- Each kind of message has its own rate limit (`within_flood_limit`).
- Names, levels, positions and text are checked before they are used or passed on.
- Two players can't have the same name. The second becomes `Raz (2)`.
- Each player has 5 tries at the password in 30 seconds. When many people get it wrong, the room checks fewer a second, but it doesn't stop, so friends can still join.

The host still trusts each guest's own position, level and health, because each game runs its own player.

## Tests

`test_peer_channel` runs a real session through a proxy that drops packets, and one with a game that has no channel. `test_net_protocol` and `test_security` cover damaged and hostile messages. See [Working on Brain Tumbler Without the Game](developer-guide.md) to run them.
