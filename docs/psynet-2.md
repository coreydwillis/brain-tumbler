# Host PsyNet 2 on One Machine

Use the current `v1.3.0` build for the game host, friends, and directory server. One public Linux machine can serve many rooms. The host runs the game and controls the world. The server runs a directory, encrypted fallback relay, and STUN discovery. It needs no game files, Steam account, VPN, or proprietary SDK.

`psycoopdx` ships with a default community PsyNet 2 directory configured in [deploy/psynet.txt](../deploy/psynet.txt), so most players do not need to host a server. Follow this guide if you want to run your own private or community directory server. For day-to-day moderation, live IP bans, and Always-On Host Mode, see the [PsyNet 2 Server Admin Guide](server-admin-guide.md).

## Pick a Machine

- An existing Linux VM with public IPv4 is the simplest setup. A small VM with 1-2 GB RAM is a reasonable starting point for a group of friends or a small community. Monitor outbound bandwidth, CPU, and memory before expanding.
- [Oracle Cloud Always Free](https://docs.oracle.com/en-us/iaas/Content/FreeTier/freetier_topic-Always_Free_Resources.htm) is an option if capacity is available. Check eligibility and bandwidth allowances. Idle instances can be reclaimed. The Compose build compiles for the VM's native architecture.
- A spare Linux computer works if its router can forward two UDP ports to it. Carrier-grade NAT may prevent this. Players need no inbound port forwarding.

## Deploy with Docker Compose

1. Install Git, Python 3, and [Docker Engine with Compose v2](https://docs.docker.com/engine/install/ubuntu/). Use an account authorized to run Docker and restrict SSH to your administration address.
2. Allow inbound **UDP 27779** for PsyNet 2 and **UDP 3478** for STUN in your provider firewall and on the machine. Docker publishes these ports on all interfaces, so configure your provider firewall even if you use UFW. No TCP web ports or TURN allocation range are needed.
3. Clone the repository at the release tag and start the containers:

```sh
git clone https://github.com/coreydwillis/psycoopdx.git
cd psycoopdx
git checkout v1.3.0
docker compose -f deploy/compose.yaml up -d --build --wait
docker compose -f deploy/compose.yaml ps
python3 scripts/check_psynet.py 127.0.0.1
```

The supplied deployment limits the directory to 16 rooms by default. The STUN container runs coturn in binding-only mode and cannot allocate TURN relays; the PsyNet 2 process handles encrypted fallback traffic itself.

4. From a different network, run `python3 scripts/check_psynet.py YOUR_PUBLIC_IPV4`. Both directory and STUN checks should pass.
5. In the launcher under **Host Game**, leave **Online (PsyNet)** selected, expand **Advanced: Custom Server & Local Relay**, and enter `YOUR_PUBLIC_IPV4:27779`. Turn public listing off if testing privately, optionally set a lobby password, and click **Host & Launch**.
6. Share the invite string (for example `CAMP-571@YOUR_PUBLIC_IPV4:27779`) with a friend. They paste it on **Join Game** without needing to configure the server manually.
7. Try moving, changing levels, disconnecting, and rejoining. Check the HUD for ICE or encrypted relay status. Enable **PsyNet 2 relay only** in **Your Profile** before launching if you want to test fallback or avoid sharing local ICE candidates with peers.

## Using a Domain Name or Custom Default

An IPv4 address works without a domain. For a stable hostname, create an A record such as `play.example.org` pointing to the server IPv4 address. In Cloudflare, choose [DNS only](https://developers.cloudflare.com/dns/proxy-status/). The free HTTP proxy cannot forward arbitrary [game UDP](https://developers.cloudflare.com/spectrum/protocols-per-plan/). DNS only exposes the VM address. Do not publish an IPv6-only record.

To override the default directory for a launcher session without editing files, set `PSYCOOP_DIRECTORY=play.example.org:27779` before starting the launcher. Saved custom addresses in **Advanced: Custom Server & Local Relay** take precedence over [deploy/psynet.txt](../deploy/psynet.txt).

## Operation and Limits

```sh
docker compose -f deploy/compose.yaml logs --tail=100
docker compose -f deploy/compose.yaml down
```

Use `scripts/psynet_admin.py` to check live status, ban abusive IPs, or block names without restarting containers (see [PsyNet 2 Server Admin Guide](server-admin-guide.md)).

Stopping the server interrupts discovery and relay fallback. Rebuild with `docker compose -f deploy/compose.yaml up -d --build` after pulling updates. Set a provider spending limit where available; the software is free, but public IPs, VM time, and outgoing traffic may be billed.

- Gameplay starts on a per-player encrypted relay route. After game admission, libjuice exchanges ICE descriptions and probes paths. Direct traffic uses the same authenticated packet format. Relay keepalives preserve the return path, and if direct probes stop arriving, traffic returns to the relay. Networks blocking all UDP are unsupported.
- Online gameplay uses libhydrogen Noise N and secretbox with per-direction keys and a replay window. The directory supplies the host key without independent identity verification, so trust the operator and network during initial key exchange. Registration, room codes, lobby metadata, and endpoint addresses are visible to the operator. An unlisted room is hidden from the public browser, not access controlled; use a unique lobby password for private sessions.
- The relay-only setting suppresses local ICE candidate sharing. Ordinary ICE may expose network addresses to accepted peers. **LAN / Direct IP** uses a separate transport. Version 1.0 clients cannot join PsyNet 2 rooms.
- Optional standard TURN credentials can be passed to the game via `PSYCOOP_TURN_HOST`, `PSYCOOP_TURN_USER`, and `PSYCOOP_TURN_PASSWORD` (UDP 3478). They are unnecessary for this setup. Never commit secrets.
- There is no account verification, global ban service, dedicated headless world simulation, or automatic regional failover. Public directories require active administration and bandwidth monitoring.
