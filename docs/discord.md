# Discord Invites

Brain Tumbler shows your game in Discord and lets friends join with one click, the same way Mario 64 Co-op (sm64coopdx) does.

## For players

When you're in an online (PsyNet) room and the Discord desktop app is running:

- Your Discord status shows **Playing Brain Tumbler** with the mode, the world you're in, and how many players are in the room.
- To invite friends, press `F2` (`⌥2` on macOS), pick **Invite Friends**, then **Invite on Discord**. Discord opens a window where you pick friends and channels. If the game is full screen, switch to Discord to see it.
- You can also invite from any Discord chat: press **+** next to the message box and choose **Invite to Join Brain Tumbler**.
- Friends can press **Join** on your profile (public rooms only).
- When a friend presses **Join**, Discord opens their Brain Tumbler, which starts the game and joins your room from its menu. If the room has a password, they type it, unless you include it in the invite (see below).

### Rooms With a Password

When your room has a password, you choose whether invites carry it. **Invites Include Password** is in the Host panel under the password, and on the `F2` menu's Invite tab.

- **OFF** (normal): friends type the password, even with an invite.
- **ON**: friends you invite join without typing it. **Join** disappears from your Discord profile, even for a public room, so only people you invite can use it. **Copy Invite** includes the password too. Anyone who gets the invite can join, so don't post it in public.

The password is encoded in the invite, not encrypted. `/invite` in chat never includes it. If the password is too long for Discord's 128-byte limit, Discord invites leave it out and friends type it. Friends need Brain Tumbler, or BrainTumblerMultiplayer 1.9.6, to use an invite with a password in it.

### Connection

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

A `braintumbler://` link or invite opened while the game runs does the same, instead of starting a second copy. If the game was started without multiplayer, close it first.

Discord gets your room's normal invite (`braintumbler://server:port/ROOM#FINGERPRINT`, where the last part lets your friend's game check it reached you), never your own IP address. Your password is only in it if you turn on **Invites Include Password**. LAN and Direct IP games show in your status but have no Join button, because those addresses only work on your network or would hand out your home address.

To hide your game from Discord, turn off **Settings → Activity Privacy → Share your detected activities with others** in Discord, or set `discord_presence = false` in `brain-tumbler.ini`. To keep the status but drop the Join button, set `discord_invites = false`.

Discord invites need the Discord desktop app. The browser version of Discord can't see games. In Flatpak, the official Discord Flatpak and the native app both work.

## How it works

- No Discord SDK is shipped, because the game only needs status, invites and Join, which Discord's local connection covers. The game talks to the Discord desktop app over its local socket (`discord-ipc-0` to `discord-ipc-9`), on a background thread so a missing or slow Discord never affects the frame rate. Code: `src/net/discord_presence.cpp`.
- The game sets a Discord activity with a party (the same id for everyone in an online room, made from the host's key fingerprint so it doesn't reveal the room code) and a join secret, which is the room's invite.
- With the password included, the invite ends in `#FINGERPRINT.PASSWORD`, the password in URL-safe base64 (`src/net/invite_password.h`), and the party is private. The starters pass it to the game in the environment and leave it out of `brain-tumbler.ini`.
- The game's log says when Discord connects or is lost.
- **Invite on Discord** sends Discord `OPEN_OVERLAY_ACTIVITY_INVITE` once Discord has the room's activity. Error 5006 in its answer means Discord is hiding the activity.
- While the game runs, it asks Discord for `ACTIVITY_JOIN` events itself and hands the invite to the menu (`BrainMenu::request_join` in `src/ui/brain_menu.h`). If Discord was started after the game, this can take up to 35 seconds to connect.
- When the game isn't running, Brain Tumbler on each system registers a `discord-<application id>` link so Discord can start it, subscribes to Discord's `ACTIVITY_JOIN` event, and passes the invite to its normal invite parser before joining. If the game turns out to be running, it leaves the invite in `join-request.txt` in the settings folder. The game takes and deletes that file within about a second. A Discord join can't do anything a pasted invite link couldn't. Code: `launcher/brain_tumbler_multiplayer/discord_join.py`, `platforms/windows/launcher/DiscordJoin.cs`, `platforms/macos/Sources/LauncherCore/DiscordJoin.swift`.

## Setting up the Discord application (maintainers)

Discord shows the game under a Discord application that the project owns. The Brain Tumbler application is already set up (Application ID `1584431679290875946`). These steps are for a fork that needs its own.

1. Go to the [Discord Developer Portal](https://discord.com/developers/applications), choose **New Application**, and name it **Brain Tumbler** (this is the name players see after "Playing").
2. Under **Rich Presence → Art Assets**, upload the app icon (`packaging/brain-tumbler-multiplayer-256.png` scaled to 512×512 works) with the key `logo`.
   On the same page, upload `assets/discord/invite-cover.png` as the invite image, the wide picture on game invites.
3. Copy the **Application ID** from **General Information**. It's public, not a secret.
4. Put it in all four places (a test checks they match):
   - `src/net/discord_presence.h`: `kDefaultDiscordAppId`
   - `launcher/brain_tumbler_multiplayer/discord_join.py`: `DISCORD_APP_ID`
   - `platforms/windows/launcher/DiscordJoin.cs`: `AppId`
   - `platforms/macos/Sources/LauncherCore/DiscordJoin.swift`: `appId`
5. Add `x-scheme-handler/discord-<id>;` to the `MimeType=` line of `brain-tumbler/packaging/io.github.coreydwillis.brain-tumbler.Multiplayer.desktop`, so Discord can start the Flatpak.

To test before a release, set `discord_app_id = <id>` in `brain-tumbler.ini` (the game side only).
