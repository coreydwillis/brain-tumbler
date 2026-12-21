# Release signing

Every launcher can update itself from GitHub Releases. To make sure an update really comes
from this project, each release can carry two extra files:

- `SHA256SUMS`: one line per release file, `<sha256>  <file name>`.
- `SHA256SUMS.sig`: the base64 Ed25519 signature of the line `PsyCoopDX release <tag>`
  followed by `SHA256SUMS`. Signing the tag ties the list to its release, so an older
  release's files can't be passed off as a newer release.

The release workflow writes both, signing with `PSYCOOP_SIGNING_KEY`, a secret of the protected
`release` environment (not a repository secret; see the setup below). It signs only when the
run was built from the commit the tag points to, and fails if the launchers carry a key but the
secret is missing.
Each launcher carries the matching public key. Once a launcher has a key, it installs an update
only if the download's hash is in a `SHA256SUMS` that the key signed. A release without the
signed list, or with a list signed by another key, is refused.

While the launchers' key is empty, updates are checked against the hash GitHub reports, as
before. That keeps old and new releases working until the key is set up.

## Setting up the key (once)

1. On your own computer, with Python 3 (no extra packages):

   ```sh
   python3 scripts/make_signing_key.py
   ```

   It prints a private key and a public key.
2. In Settings > Environments, open (or create) the `release` environment that the release
   workflow's publish job uses. Under deployment protection, add yourself as a required reviewer
   and limit deployment branches and tags to `v*` tags. Then add the private key there as the
   environment secret `PSYCOOP_SIGNING_KEY`, not as a repository secret. Each signing run then
   waits for your approval, and no other workflow or branch can read the key. Keep a copy of the
   key somewhere safe and private. Anyone with it can sign updates that every launcher will
   install.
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

## What signing does and doesn't cover

A signed list protects players from release files that are changed after the signing run: a
swapped asset, a changed download on the way, or an older release's files passed off as a newer
release. It can't vouch for the build itself. If the release workflow, the signing script or a
build job on a release tag were changed to produce a bad file, that file would be signed too.
The `release` environment's required approval is the check on that: look at what the tag
contains before approving a signing run. Signing on your own computer instead of in CI would
move that trust to your machine.
