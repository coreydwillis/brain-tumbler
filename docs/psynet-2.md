# Host a PsyNet 2 Server

PsyNet 2 gives players room codes, a public lobby list and an encrypted fallback relay, with no port forwarding. Brain Tumbler uses a community server by default, set in [deploy/psynet.txt](../deploy/psynet.txt), so most players don't need their own.

The server has its own repository, **[psynet-server](https://github.com/coreydwillis/psynet-server)**, because one server can list rooms for several games. Follow its [README](https://github.com/coreydwillis/psynet-server#set-up-a-server) to set one up. If yours runs from this repository's old `deploy/compose.yaml`, see [Move From psycoopdx's `deploy` Folder](https://github.com/coreydwillis/psynet-server/blob/main/docs/admin-guide.md#move-from-psycoopdxs-deploy-folder).

The server keeps each game's rooms apart, so Brain Tumbler lists only Psychonauts lobbies. Your server must run psynet-server 2.0 or later, with `psychonauts` in `PSYNET_GAMES`. Pings in the online list and [other players in the menu](in-game-menu.md#other-players-in-the-menu) need 2.3 or later.

## Official Releases and Other Builds

Our server's public list is for official releases. A build that isn't one still opens rooms there and joins others, but its own rooms aren't listed, so the game says "This version isn't an official release, so only people with the code can join." On any other server its rooms are listed as usual. See [Making Your Own Version](../CONTRIBUTING.md#making-your-own-version).

Releases can also sign their rooms with a [key](release-key.md) when a server asks for it, and a server can list only signed rooms. The online list leaves out rooms with a level that can't be one of Psychonauts'.

## Use a Different Server

You can point Brain Tumbler at any PsyNet server, such as your own or a friend's if the default one is down.

1. In the game, at the middle door, open **Options** and set **PsyNet Server** to the server's address, such as `YOUR_PUBLIC_IPV4:27779` or a hostname. The game remembers it. The online list, hosting and room codes all use that server. Clear it to go back to the usual one.
2. Share the invite string (for example `CAMP-571@YOUR_PUBLIC_IPV4:27779`) with a friend. They enter it in **Join by Code** without changing their own server setting.
3. Try moving, changing levels, disconnecting, and rejoining. The HUD shows whether you're on ICE or the encrypted relay. To test a direct connection, turn off **Keep My IP Private** in Options before joining.

For a hostname, create an A record for the server's IPv4 address. In Cloudflare, choose [DNS only](https://developers.cloudflare.com/dns/proxy-status/), because the free proxy can't forward game UDP.

To change the default server without editing files, set `BRAIN_TUMBLER_DIRECTORY=play.example.org:27779` before starting Brain Tumbler. A server set in the game's Options takes precedence over both this and [deploy/psynet.txt](../deploy/psynet.txt).

You can also set the server in `brain-tumbler.ini` with `relay_host`, `relay_port` and `room_code`, or with `BRAIN_TUMBLER_RELAY_HOST`, `BRAIN_TUMBLER_RELAY_PORT` and `BRAIN_TUMBLER_ROOM_CODE`.

## How the Connection Works

- Gameplay starts on a per-player encrypted relay route. It stays there while **Keep My IP Private** is on, which is the default. With it off, libjuice exchanges ICE descriptions after game admission and probes paths. Direct traffic uses the same authenticated packet format. If direct probes stop arriving, traffic returns to the relay. Networks blocking all UDP are unsupported.
- Online gameplay uses libhydrogen Noise N and secretbox with per-direction keys and a replay window. The host uses one key for the whole session, and `/invite` in game shows an invite with that key's fingerprint after `#` (for example `CAMP-482@relay.example.com:27779#ABCD-EFGH-JKMN-PQRS`). A player who joins with that full invite only connects to the host whose key matches, so the relay or a changed server address can't stand in for the host, and the HUD says "host verified". Joining by room code alone, or from the public list, still trusts the relay to pass on the right key. Registration, room codes, lobby metadata, and endpoint addresses are visible to the operator. An unlisted room is hidden from the public browser, not access controlled; use a unique lobby password for private sessions.
- With **Keep My IP Private** off, ICE may expose network addresses to accepted peers. **LAN / Direct IP** uses the same encryption without a server. Version 1.0 clients cannot join PsyNet 2 rooms.
- Optional standard TURN credentials can be passed to the game via `BRAIN_TUMBLER_TURN_HOST`, `BRAIN_TUMBLER_TURN_USER`, and `BRAIN_TUMBLER_TURN_PASSWORD` (UDP 3478). Never commit secrets.

`brain_tumbler_relay`, included with each release, is the same server without STUN, for running a local relay by hand. Run it with `--help` for its options.
