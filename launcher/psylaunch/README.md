# Psylaunch Preview Add-on (Windows First)

This directory is an isolated, side-by-side **Windows preview add-on** for testing
[Psylaunch](https://github.com/coreydwillis/Psylaunch) against Brain Tumbler v2.1.11
without changing existing releases, installers, saves, or user settings.

## Safety guarantees

- Uses a separate app ID (`io.github.coreydwillis.BrainTumbler.Preview`) and product ID
  (`brain-tumbler-preview`).
- Disables the auto-updater (`capabilities.updater.enabled: false`) so preview builds never
  overwrite a regular release install.
- Omits `product.uriScheme` and `product.discordAppId`, and strips URI scheme helper scripts,
  so it does not hijack existing `braintumbler://` or Discord registrations.
- Binds all settings to preview-only `launcher_json` (never `ini`), so testing against your real
  Psychonauts install will not alter `DisplaySettings.ini`, save profiles, mods, or
  `AppData\Roaming\BrainTumbler\config.json`.
- Ships as a portable `.zip` via a Windows-only workflow:
  `.github/workflows/psylaunch-windows-preview.yml`.
- Leaves `brain-tumbler/`, `launcher/brain_tumbler_multiplayer/`, `platforms/`, `src/`,
  `shared/`, and all existing workflows untouched.

## Rollout plan

1. Validate this Windows-only portable preview build end-to-end (UI layout, dark/light theme,
   scrollbars, sliders, controller diagram, `Psychonauts.exe` detection, Hosting tab with all
   15 modes / 48 worlds / 75 rules, Cut Content tab, and problem reporting).
2. Expand the adapter for real `DisplaySettings.ini`, profile INI sync, graphics/input proxies,
   mod IPC (`join-request.txt`, `in-game-menu.ini`, `BRAIN_TUMBLER_*`), and Cut Content tools.
3. Add macOS and Linux preview builds and enable the Gate 5 consumer canary in Psylaunch.
4. Plan final cutover with exact existing release asset names (`Brain_Tumbler_<ver>_*`) and
   config migration.

Tracking issue: https://github.com/coreydwillis/Psylaunch/issues/15
