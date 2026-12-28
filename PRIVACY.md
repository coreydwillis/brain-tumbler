# Privacy Policy

Last updated: December 28, 2026

This covers Brain Tumbler (the launcher and its multiplayer mod), its Discord integration, and the default PsyNet server run by this project's maintainer.

**In short:** there are no accounts, no ads, no analytics and no tracking. Brain Tumbler goes online only for multiplayer, its count of online players, updates and downloads.

## What Stays on Your Computer

Your player name, settings, co-op saves, character pictures and log files are stored on your computer. They aren't uploaded. The multiplayer log leaves out players' names and chat.

**Make a Problem Report** saves a text file with your version, system, changed settings and the end of the logs. It takes out names, chat, addresses, room codes, invites and passwords. Brain Tumbler doesn't send it. If you attach it to a public issue, everyone can read it, so look through it first.

## Online Play

- **The PsyNet server** handles your IP address and the room details you share while you play online: room code, room name, host name, mode, level, player count, and whether there's a password. It keeps them in memory and removes a room about 30 seconds after its host stops. Its log records how many rooms are open, not names or IP addresses.
- **The front page** asks the PsyNet server for the list of public rooms, to show how many people are playing. The server sees your IP address when it does. Nothing about you or your game is sent.
- **In the multiplayer menu,** your game sends the PsyNet server your player name, character and where you stand on the brain. The server shows them to up to 8 others who are in the menu, and theirs to you. It never shows IP addresses, and forgets you a few seconds after you leave. To see others without being shown, set **Other Players in This Menu** to **HIDE ME** in the game's **Options**: only your name is sent then, and nobody sees it. **OFF** sends nothing.
- **Public rooms** and their details can be seen by anyone who opens the online list. Host IP addresses aren't in the list. Turn off public listing to keep a room out of it.
- **Other players** in your game can see your player name, character, position, progress and chat.
- **The host of a game you join** gets an ID that your game makes for that room, so a ban still works if you change your name. It's different in every room, so hosts can't use it to follow you from one to another. A dedicated server keeps its room's key, so its host can tell that you came back. Servers that run under one account share the key, so whoever runs them can tell that you played on more than one. If another player takes over as the host, they get the list of banned players. The ID comes from a random key on your computer, `player.key` next to your co-op saves. The key is never sent, and you can delete it.
- **Your IP address is kept from other players by default** in online rooms: your game goes through the PsyNet server. If you turn off **Keep My IP Private** in the game's **Options**, games connect directly when they can, and the players you're connected to can see your IP address. LAN and Direct IP games always connect directly.
- **A separate address finder** on the same server helps players who turned off that setting connect directly. Its log can include IP addresses. That log is limited in size, and new entries replace old ones.
- Game traffic is encrypted between players, in online, LAN and Direct IP games. The PsyNet server can't read it. The list of games on your network isn't encrypted: it shows the room's name, the host's name, the mode, the level and the number of players.
- To stop abuse, the server limits how often an address can send messages, and its operator can block an address.

You can choose a different PsyNet server. This policy doesn't cover servers that other people run.

## Discord

If the Discord desktop app is running while you play, Brain Tumbler gives it your game status: the mode, the world, how long you've been playing and, in an online room, the player count and the room's invite. The invite lets friends join. It never includes your IP address. It includes the room's password only if you turn on **Invites Include Password**, which is off unless you change it.

This goes to the Discord app on your computer, and Discord shows it under its own [Privacy Policy](https://discord.com/privacy). Brain Tumbler doesn't read your messages, friends or servers. It doesn't receive or store your Discord account details, and there's no Brain Tumbler bot.

To turn it off, turn off **Show My Game in Discord** in the game's **Options**, or turn off activity sharing in Discord's **Activity Privacy** settings.

## GitHub

Brain Tumbler contacts GitHub to look for updates and download them, find the default PsyNet server, get the blocked-name list and, if you build Recomp, download its source and build tools. GitHub sees your IP address when they do, under its own [Privacy Statement](https://docs.github.com/site-policy/privacy-policies/github-general-privacy-statement).

## Children

Brain Tumbler has no accounts and doesn't ask for anyone's age or real name. Online rooms include chat with other people. Please don't use your real name as a player name.

## Your Choices

Uninstall Brain Tumbler and delete its files to remove everything it stored. The PsyNet server has no accounts or player profiles, so there's no record of you there to look up.

## Changes and Questions

Changes appear on this page with a new date, and its [history](https://github.com/coreydwillis/brain-tumbler/commits/main/PRIVACY.md) is public. For questions, [open an issue](https://github.com/coreydwillis/brain-tumbler/issues). Don't include private details. To report a security problem, follow the [security policy](SECURITY.md).
