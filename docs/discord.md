# Discord Invites

psycoopdx shows your game in Discord and lets friends join with one click, the same way Mario 64 Co-op (sm64coopdx) does.

## For players

When you're in an online (PsyNet) room and the Discord desktop app is running:

- Your Discord status shows **Playing PsyCoopDX** with the mode, the world you're in, and how many players are in the room.
- Friends can press **Join** on your profile (public rooms only), or you can invite them from any Discord chat: press **+** next to the message box and choose **Invite to Join PsyCoopDX**.
- When a friend presses **Join**, Discord opens their PsyCoopDX, which starts the game and joins your room from its menu. If the room has a password, they type it as usual.

Discord gets your room's normal invite (`psycoop://server:port/ROOM#FINGERPRINT`, where the last part lets your friend's game check it reached you), never your password or your own IP address. LAN and Direct IP games show in your status but have no Join button, because those addresses only work on your network or would hand out your home address.

To hide your game from Discord, turn off **Settings → Activity Privacy → Share your detected activities with others** in Discord, or set `discord_presence = false` in `psycoopdx.ini`. To keep the status but drop the Join button, set `discord_invites = false`.

Discord invites need the Discord desktop app. The browser version of Discord can't see games. In Flatpak, the official Discord Flatpak and the native app both work.

## How it works

- No Discord SDK is shipped. The game talks to the Discord desktop app over its local socket (`discord-ipc-0` to `discord-ipc-9`), on a background thread so a missing or slow Discord never affects the frame rate. Code: `src/net/discord_presence.cpp`.
- The game sets a Discord activity with a party (a random id for the session, so it doesn't reveal the room code) and a join secret, which is the room's invite.
- PsyCoopDX on each system registers a `discord-<application id>` link so Discord can start it, subscribes to Discord's `ACTIVITY_JOIN` event, and passes the invite to its normal invite parser before joining. A Discord join can't do anything a pasted invite link couldn't. Code: `launcher/psycoopdx_launcher/discord_join.py`, `platforms/windows/launcher/DiscordJoin.cs`, `platforms/macos/Sources/LauncherCore/DiscordJoin.swift`.

## Setting up the Discord application (maintainers)

Discord shows the game under a Discord application that the project owns. The PsyCoopDX application is already set up (Application ID `1584431679290875946`). These steps are for a fork that needs its own.

1. Go to the [Discord Developer Portal](https://discord.com/developers/applications), choose **New Application**, and name it **PsyCoopDX** (this is the name players see after "Playing").
2. Under **Rich Presence → Art Assets**, upload the app icon (`packaging/psycoopdx-256.png` scaled to 512×512 works) with the key `logo`.
3. Copy the **Application ID** from **General Information**. It's public, not a secret.
4. Put it in all four places (a test checks they match):
   - `src/net/discord_presence.h`: `kDefaultDiscordAppId`
   - `launcher/psycoopdx_launcher/discord_join.py`: `DISCORD_APP_ID`
   - `platforms/windows/launcher/DiscordJoin.cs`: `AppId`
   - `platforms/macos/Sources/LauncherCore/DiscordJoin.swift`: `appId`
5. Add `x-scheme-handler/discord-<id>;` to the `MimeType=` line of `packaging/io.github.coreydwillis.PsyCoopDX.desktop`, so Discord can start the Flatpak.

To test before a release, set `discord_app_id = <id>` in `psycoopdx.ini` (the game side only).
