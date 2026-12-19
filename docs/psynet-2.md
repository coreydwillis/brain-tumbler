# Host PsyNet 2 on one machine

Use the same 1.1 build for the game host, friends and relay. One public Linux machine can serve many rooms. The host runs the game and controls the world. The server runs a directory, encrypted packet forwarding and STUN discovery. It needs no game files, Steam account, VPN or proprietary SDK.

## Pick a machine

- An existing Linux VM with public IPv4 is the simplest test. A small VM with 1-2 GB RAM is a reasonable starting point for a few friends. Monitor outbound bandwidth, CPU and memory before expanding.
- [Oracle Cloud Always Free](https://docs.oracle.com/en-us/iaas/Content/FreeTier/freetier_topic-Always_Free_Resources.htm) is an option if capacity is available. Check eligibility and bandwidth allowances. Idle instances can be reclaimed. The Compose build compiles for the VM's native architecture.
- A spare Linux computer works if its router can forward two UDP ports to it. Carrier-grade NAT may prevent this. Players need no inbound port forwarding.

## Start a private test

1. Install Git, Python 3 and [Docker Engine with Compose v2](https://docs.docker.com/engine/install/ubuntu/). Use an account authorized to run Docker. Restrict SSH to your administration address.
2. Allow inbound UDP 27779 for PsyNet and UDP 3478 for STUN in the provider firewall and on the machine. During the pilot restrict both to the testers' public IPs. Docker publishes these ports on all interfaces, so use a provider firewall even if you use UFW. No TCP web ports or TURN allocation range are needed.
3. On the VM, use the same checkout as your test installers. For PR 92 use the following commands. After release use the v1.1.0 tag instead.

```sh
git clone https://github.com/coreydwillis/psycoopdx.git
cd psycoopdx
git fetch origin pull/92/head
git checkout --detach FETCH_HEAD
docker compose -f deploy/compose.yaml up -d --build --wait
docker compose -f deploy/compose.yaml ps
python3 scripts/check_psynet.py 127.0.0.1
```

The supplied deployment limits the directory to 16 rooms. The STUN container runs coturn in binding-only mode. It cannot allocate TURN relays. The PsyNet process handles fallback traffic itself.

4. On a different network, run `python3 scripts/check_psynet.py YOUR_PUBLIC_IPV4` from a copy of the checkout. Expect both directory and STUN success. The launcher's Test button checks directory reachability only.
5. In Host, choose online play and enter `YOUR_PUBLIC_IPV4:27779`. Turn public listing off, set a unique lobby password, launch the game and wait for the room-ready message. Send the full invite and password separately. A friend pastes the invite under Join Game. No server configuration is needed on their end.
6. Try moving, changing levels, disconnecting and rejoining. Check the HUD for ICE or encrypted relay. Enable **PsyNet 2 relay only** in Profile before launching to exercise fallback or avoid sharing addresses with peers. Test public listing separately after the private test.

## Give everyone the same default

An IP works without a domain. For a stable name create an A record such as `play.example.org` pointing to the server IPv4 address. In Cloudflare choose [DNS only](https://developers.cloudflare.com/dns/proxy-status/). The free HTTP proxy cannot forward arbitrary [game UDP](https://developers.cloudflare.com/spectrum/protocols-per-plan/). DNS only exposes the VM address. Do not publish an IPv6-only record for this build.

For a limited test set `PSYCOOP_DIRECTORY=play.example.org:27779` when starting a launcher with an empty server field. Alternatively, enter the address in the UI. Use the same directory on both sides for short room codes.

After testing, replace the comment in [deploy/psynet.txt](../deploy/psynet.txt) on **main** with a single line containing the actual hostname and port. Launchers with an empty server field fetch this file in the background. Saved custom addresses take precedence. Restart with an empty address to pick up a change. Only publish after allowing public traffic, setting usage alerts and reviewing the limits below. To withdraw the default, restore the comment. Saved addresses and old invites will still work while the server runs.

## Operation and limits

```sh
docker compose -f deploy/compose.yaml logs --tail=100
docker compose -f deploy/compose.yaml down
```

Stopping the server interrupts discovery and fallback. Rebuild with the startup command after updating the checkout. Set a provider spending limit where available. The software is free. Public IPs, VM time and outgoing traffic may be billed.

- Gameplay starts on a per-player encrypted relay route. After game admission libjuice exchanges ICE descriptions and probes paths. Direct traffic uses the same authenticated packet format. Relay keepalives preserve the return path. If direct probes stop arriving, traffic returns to the relay. Networks blocking all UDP are unsupported.
- Online gameplay uses libhydrogen Noise N and secretbox with per-direction keys and a replay window. The directory supplies the host key without independent identity verification. Trust the operator and network during initial key exchange. This does not protect against active key substitution. Registration, room codes, lobby metadata and endpoint addresses are visible to the operator. A hidden room is unlisted, not access controlled. Use a unique game password.
- The relay-only setting suppresses local ICE candidate sharing. Ordinary ICE may expose network addresses to accepted peers. LAN and direct IP use the existing separate transport. The server supports legacy rooms separately. Version 1.0 clients cannot join 1.1 online rooms.
- Optional standard TURN credentials can be passed to the game via `PSYCOOP_TURN_HOST`, `PSYCOOP_TURN_USER` and `PSYCOOP_TURN_PASSWORD` (UDP 3478). They are unnecessary for this setup. Never commit secrets. Managed Cloudflare TURN would need a separate [short-lived credential service](https://developers.cloudflare.com/realtime/turn/generate-credentials/). No managed service is enabled.
- This is a community pilot. There is no account verification, global ban service, dedicated world simulation or automatic regional failover. Public directories need active administration and bandwidth monitoring.
