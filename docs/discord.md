# Discord Invites

psycoopdx shows your game in Discord and lets friends join with one click, the same way Mario 64 Co-op (sm64coopdx) does.

## For players

When you're in an online (PsyNet) room and the Discord desktop app is running:

- Your Discord status shows **Playing PsyCoopDX** with the mode, the world you're in, and how many players are in the room.
- To invite friends, press `F2` (`⌥2` on macOS), pick **Invite Friends**, then **Invite on Discord**. Discord opens a window where you pick friends and channels. If the game is full screen, switch to Discord to see it.
- You can also invite from any Discord chat: press **+** next to the message box and choose **Invite to Join PsyCoopDX**.
- Friends can press **Join** on your profile (public rooms only).
- When a friend presses **Join**, Discord opens their PsyCoopDX, which starts the game and joins your room from its menu. If the room has a password, they type it as usual.

**Invite on Discord** shows how the connection stands:

| It says | What to do |
| :--- | :--- |
| CONNECTED | Pick it to invite |
| NOT RUNNING | Open the Discord desktop app. The game notices within 35 seconds |
| OFF | Turn on **Show My Game in Discord** and **Discord Invites** in Profile & Options, then Options, on the main menu |

If you're set to **Invisible** in Discord, or it doesn't share your activity, Discord won't let you invite anyone, and the game says so. Set your status to Online, and turn on **Settings → Activity Privacy → Share your detected activities with others**.

Join also works while the game is already running:

- **On the brain menu:** it joins straight away.
- **In a level or another room:** the game leaves it, loads the main menu and joins your friend's room from there.
- **Hosting a game with other players in it:** the first Join only warns you, because joining closes your game for everyone. Press **Join** again within 30 seconds to do it.

A `psycoop://` link or invite opened while the game runs does the same, instead of starting a second copy. If the game was started without PsyCoopDX, close it first.

Discord gets your room's normal invite (`psycoop://server:port/ROOM#FINGERPRINT`, where the last part lets your friend's game check it reached you), never your password or your own IP address. LAN and Direct IP games show in your status but have no Join button, because those addresses only work on your network or would hand out your home address.

To hide your game from Discord, turn off **Settings → Activity Privacy → Share your detected activities with others** in Discord, or set `discord_presence = false` in `psycoopdx.ini`. To keep the status but drop the Join button, set `discord_invites = false`.

Discord invites need the Discord desktop app. The browser version of Discord can't see games. In Flatpak, the official Discord Flatpak and the native app both work.

## How it works

- No Discord SDK is shipped. The game talks to the Discord desktop app over its local socket (`discord-ipc-0` to `discord-ipc-9`), on a background thread so a missing or slow Discord never affects the frame rate. Code: `src/net/discord_presence.cpp`.
- The game sets a Discord activity with a party (the same id for everyone in an online room, made from the host's key fingerprint so it doesn't reveal the room code) and a join secret, which is the room's invite.
- **Invite on Discord** sends Discord `OPEN_OVERLAY_ACTIVITY_INVITE` once Discord has the room's activity. Error 5006 in its answer means Discord is hiding the activity.
- While the game runs, it asks Discord for `ACTIVITY_JOIN` events itself and hands the invite to the menu (`BrainMenu::request_join` in `src/ui/brain_menu.h`). If Discord was started after the game, this can take up to 35 seconds to connect.
- When the game isn't running, PsyCoopDX on each system registers a `discord-<application id>` link so Discord can start it, subscribes to Discord's `ACTIVITY_JOIN` event, and passes the invite to its normal invite parser before joining. If the game turns out to be running, it leaves the invite in `join-request.txt` in the settings folder. The game takes and deletes that file within about a second. A Discord join can't do anything a pasted invite link couldn't. Code: `launcher/psycoopdx_launcher/discord_join.py`, `platforms/windows/launcher/DiscordJoin.cs`, `platforms/macos/Sources/LauncherCore/DiscordJoin.swift`.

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
