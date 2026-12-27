---
title: "Install on Linux"
description: "Install Brain Tumbler on Steam Deck, Bazzite and other Linux systems."
---

# Install on Linux

{% if site.data.flatpak.stable %}
<div class="hero-actions">
  <a class="btn btn-primary" href="{{ '/flatpak/brain-tumbler.flatpakref' | relative_url }}">Install {{ site.data.flatpak.stable }}</a>
</div>

Open the downloaded file in your app store, such as Bazaar, GNOME Software or Discover, and press **Install**. After that, your app store updates Brain Tumbler with your other apps. **Update Now** inside Brain Tumbler does the same.

Or run this:

```bash
flatpak install --user https://coreydwillis.github.io/brain-tumbler/flatpak/brain-tumbler.flatpakref
```
{% else %}
Download the `.flatpak` from the [releases page]({{ site.releases_url }}) and open it. Versions up to 2.0.3 don't update themselves.
{% endif %}

The game is 32-bit and needs two more files from Flathub. If you don't have them, Brain Tumbler shows the command that installs them, once.

On Ubuntu, Debian and Arch, you can use the `.deb` or `.pkg.tar.zst` from the [releases page]({{ site.releases_url }}) instead. Those don't update themselves.

{% if site.data.flatpak.beta %}
## Test Versions

Test versions are newer, but less tested. They're installed next to the official version and get their own updates. {% if site.data.flatpak.stable %}They use the same settings and saves.{% else %}They don't use the settings or co-op saves of 2.0.3 and older. You can [move co-op saves by hand](docs/troubleshooting.md#two-copies-of-brain-tumbler-or-settings-that-are-gone).{% endif %}

<div class="hero-actions">
  <a class="btn btn-secondary" href="{{ '/flatpak/brain-tumbler-test.flatpakref' | relative_url }}">Install Test Version {{ site.data.flatpak.beta }}</a>
</div>

The app menu opens the one you installed last. To go back, remove the test version in your app store, or run `flatpak uninstall io.github.coreydwillis.brain-tumbler//beta`.
{% endif %}
