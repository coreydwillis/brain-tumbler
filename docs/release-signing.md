# Release signing

Every launcher can update itself from GitHub Releases. To make sure an update really comes
from this project, each release can carry two extra files:

- `SHA256SUMS`: one line per release file, `<sha256>  <file name>`.
- `SHA256SUMS.sig`: the base64 Ed25519 signature of the line `PsyCoopDX release <tag>`
  followed by `SHA256SUMS`. Signing the tag ties the list to its release, so an older
  release's files can't be passed off as a newer release.

The release workflow writes both, signing with the repository secret `PSYCOOP_SIGNING_KEY`.
Each launcher carries the matching public key. Once a launcher has a key, it installs an update
only if the download's hash is in a `SHA256SUMS` that the key signed. A release without the
signed list, or with a list signed by another key, is refused.

While the launchers' key is empty, updates are checked against the hash GitHub reports, as
before. That keeps old and new releases working until the key is set up.

## Setting up the key (once)

1. On your own computer, with Python and `pip install cryptography`:

   ```sh
   python3 scripts/make_signing_key.py
   ```

   It prints a private key and a public key.
2. Save the private key as the repository secret `PSYCOOP_SIGNING_KEY`
   (Settings > Secrets and variables > Actions > New repository secret). Keep a copy somewhere
   safe and private. Anyone with it can sign updates that every launcher will install.
3. Publish one release with the secret set, and check that it has `SHA256SUMS` and
   `SHA256SUMS.sig`.
4. Put the public key into the three launchers, in one change:
   - `launcher/psycoopdx_launcher/release_signature.py`: `RELEASE_SIGNING_PUBLIC_KEY`
   - `platforms/macos/Sources/LauncherCore/Updates.swift`: `Updates.signingPublicKey`
   - `platforms/windows/launcher/PsyCoopCore.cs`: `PsyCoopCore.ReleaseSigningPublicKey`

   From then on, `scripts/sign_release.py` refuses to sign if the three launchers carry
   different keys, or if the secret doesn't match them.

Step 3 comes before step 4 so that launchers with the key always find a signed release to
update to.

## Checking a release by hand

```sh
sha256sum -c SHA256SUMS --ignore-missing
```

checks the files you downloaded against the list. To check the signature itself, from the
`launcher` folder of a checkout:

```sh
python3 -m psycoopdx_launcher.release_signature SHA256SUMS SHA256SUMS.sig v1.5.1 <public key>
```

It prints whether the list is signed for that tag. Without the public key it uses the one the
launcher carries.

## If the private key leaks

Make a new key, replace the secret, put the new public key in the launchers and release. Older
launchers keep trusting the old key, so tell players to update from the releases page by hand.
