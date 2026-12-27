# The Release Key

Official releases of Brain Tumbler can prove to a PsyNet server that they're official. The server can then leave rooms from other builds out of the public list, so a copy that changes the game doesn't fill it with rooms nobody can join. Those rooms still open and work by code.

The key only stops accidents. It's inside every release, and someone who wants it can dig it out. So it's used for nothing else, and it's easy to replace.

| Part | Where it is |
| :--- | :--- |
| Private key | The GitHub Actions secret `PSYNET_RELEASE_KEY` of this repository, and inside each release. Nowhere else |
| Public key | [`games.json`](https://github.com/coreydwillis/psynet-server/blob/main/games.json) and `game_registry.h` in psynet-server |

A release doesn't build if the secret is missing or doesn't belong to the public key, so one that can't be listed is never published. Other builds don't have the key and don't need it.

## Make the Key

Do this once, on your own computer. You need Git and Python. With [GitHub's `gh`](https://cli.github.com) installed and signed in, the script saves the secret by itself.

1. In **PowerShell** on Windows, or a terminal on Mac or Linux:

   ```powershell
   cd $HOME
   git clone https://github.com/coreydwillis/psynet-server.git psynet-key
   cd psynet-key
   python scripts/make_game_key.py psychonauts --repo coreydwillis/brain-tumbler
   ```

   If Windows doesn't know `python`, use `py`.
2. Without `gh`, the script puts the private key on your clipboard and says where to paste it:
   1. Open [New repository secret](https://github.com/coreydwillis/brain-tumbler/settings/secrets/actions/new).
   2. Set **Name** to `PSYNET_RELEASE_KEY`.
   3. Paste into **Secret** and choose **Add secret**.
   4. Press Enter in the script, which clears the clipboard. If Windows keeps a clipboard history, press **Win+V** and remove it there too.
3. The script prints the public key as two lines, one for `games.json` and one for `include/psynet/game_registry.h`. They aren't secret. Put them in a pull request for psynet-server.
4. Delete the `psynet-key` folder.

If anything goes wrong, run the script again. The new secret replaces the old one, and only the last public key counts.

## Turn the Check On

In this order, or players disappear from the list:

1. **psynet-server:** merge the public key, and publish a new version of the server.
2. **Brain Tumbler:** set the server's new commit in `CMakeLists.txt`, and publish a release. In its Release run, **Mark this build as an official release** says "with a release key".
3. **The server:** run `psynet update`. Nothing changes for players yet.
4. **Try it:** open a public room with the new release. `docker compose logs directory` on the server says `A psychonauts room is from an official release (key 1)`.
5. **Wait** until most players have that release. Older ones stay playable by code, but aren't in the list after the next step.
6. **Switch it on:** set `PSYNET_OFFICIAL_ONLY=psychonauts` in the server's `.env`, and run `docker compose up -d --wait`. To go back, empty it and run that again.

## Replace the Key

Run the script with `--number 2`, and add the new public key beside the first one. Then follow the same order. The old key stays in psynet-server for as long as releases that have it can still play, and goes when `min_protocol_version` leaves them out. If someone misuses it, take it out sooner. Releases with the old key then say that they're too old for the public list.

## How It's Kept

- Only `release.yml` reads the secret, in one step on each system, and only for a release tag. Pull requests from copies never get secrets.
- That step runs `scripts/mark_official.py`, which writes `src/official_build.h`. Git ignores that file, and releases don't use a build cache.
- Before anything is uploaded, the script checks that the key is in the multiplayer library and not in the Windows symbols file or the relay program, and removes the file.
