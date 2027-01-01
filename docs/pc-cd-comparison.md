# Original 2005 PC CD vs. Modern GOG Comparison

Comparison of the supplied unpatched 2005 5-disc retail PC CD installation, the supplied 1.04 installation and the local GOG Windows installation of *Psychonauts*. File counts compare case-insensitive relative paths and SHA-256, excluding directories named `Profiles`. Installation differences may include local changes. Only metadata, hashes, layouts and identifier/constant differences are recorded here. No game files, scripts or copyrighted assets belong in this repository.

Related issues: [#233](https://github.com/coreydwillis/brain-tumbler/issues/233) (original 2005 PC disc support), [#231](https://github.com/coreydwillis/brain-tumbler/issues/231) (Original Meat Circus difficulty).

## Summary of Differences

| Area | 2005 PC CD (unpatched) | Modern GOG |
| :--- | :--- | :--- |
| `Psychonauts.exe` size | `13,221,888` bytes | `4,150,272` bytes |
| Build timestamp (PE COFF) | `2005-04-04 18:11:15 UTC` | `2016-01-05 23:53:22 UTC` |
| Copy protection | **SecuROM** (`.securom` section; requires Disc 1) | None |
| `Psychonautsdata2.pkg` | Magic `1196118106`, version `1`, `13,490` files | **Identical** file count and sizes (0 added, 0 removed, 0 size-changed) |
| Prerendered `.bik` videos | `BIKi 640x480`, **1 audio track** (English) | Most matching clips share dimensions, frame count and FPS; 60 of 110 have 3 audio tracks |
| Opening Majesco logo | `MajescoLogo.bik` present (`3,113,892` bytes) | Removed |
| Changed shared files (189) | 50 `.ppf`, `common.lpf`, 99 `.bik`, 28 `.lub`, 6 `.dff`, 2 DLLs, `Psychonauts.exe`, `ReadMe.txt`, 1 `.ini` | Updated equivalents |
| CD-only paths (39) | `MajescoLogo.bik`, `msvcr71.dll`, French/German `UI_Flipper*` textures and `ReadMe.txt` | Not present at the same paths |

## 1. Executables and Copy Protection

| Build | Size (bytes) | SHA-256 | Machine | Timestamp | PE Sections | Markers |
| :--- | ---: | :--- | :--- | :--- | :--- | :--- |
| CD (unpatched) | `13,221,888` | `4226fa1cb2011dcecea77cf6f37238743d64b67e47aa577fe4f1caf0833de39a` | `0x014c` (x86) | `2005-04-04 18:11:15 UTC` | `.text` (3,084,288), `.dfluatx` (12,288), `.rdata` (618,496), `.data` (61,440), `.dflua` (45,056), `.rsrc` (204,800), `.text` (6,590,464), `.init` (24,576), `.data` (2,445,312), `.securom` (131,072) | `SecuROM`, `Majesco` |
| CD (patch 1.04) | `6,864,896` | `8909288f52714bc5aac19ac5a190c64dcbd2b159cff4db8d83a5e20680cfd3a5` | `0x014c` (x86) | `2005-09-27 00:27:34 UTC` | `.text` (2,334,720), `.dfluatx` (12,288), `.rdata` (532,480), `.data` (20,480), `.dflua` (45,056), `.rsrc` (217,088), `.text` (2,367,488), `.init` (61,440), `.data` (671,744), `.securom` (598,016) | `SecuROM`, `Majesco` |
| Modern GOG | `4,150,272` | `cec69da17e9a5a385f88b8667f9370bf25198a12604a4c251459f68ca077a7e3` | `0x014c` (x86) | `2016-01-05 23:53:22 UTC` | `.text` (3,124,736), `.dfluatx` (15,872), `.rdata` (513,536), `.data` (16,384), `.dflua` (45,056), `.rsrc` (433,664) | `Majesco` |

### Disc Check Behavior
The PR author reported that launching either the unpatched or **1.04** CD executable without Disc 1 inserted displays a Windows dialog:

> `"Psychonauts" Disc 1 not inserted. Please insert "Psychonauts" Disc 1.` (Retry / Cancel)

The duplicate `.text`/`.init`/`.data` sections and `.securom` section confirm both unpatched and **1.04** executables are wrapped with SecuROM (the `.securom` section grows from `131,072` B to `598,016` B in 1.04). Brain Tumbler does not bypass copy protection or distribute modified executables.

### Official Patch 1.04 (`Psychonauts-v104-comprehensive.exe`)
| File | Size (bytes) | SHA-256 | Machine | Stub PE Timestamp | PE Sections |
| :--- | ---: | :--- | :--- | :--- | :--- |
| `Psychonauts-v104-comprehensive.exe` | `10,754,246` | `d8c19c661e44f242cace81c8790851091e4cfd0c6407b13c03499066f629ddfd` | `0x014c` (x86) | `2004-10-22 07:20:02 UTC` | `.text`, `.rdata`, `.data`, `.rsrc` |

The supplied unpatched and 1.04 installations contain **38 changed files at shared paths**. The 1.04 installation also has 57 additional paths, including 56 French/German `.lub` files and `dbghelp.dll`. No paths were removed. This comparison does not establish how each additional file arrived. The changed files include:
- **`Psychonauts.exe`** → `6,864,896` B (`8909288f52714bc5aac19ac5a190c64dcbd2b159cff4db8d83a5e20680cfd3a5`)
- **All 28 English `.lub` string tables** → now **identical to modern GOG**
- **All 6 `.dff` fonts** → now **identical to modern GOG**
- **`WorkResource/Scripts/packfile/common.lpf`** → `397,971` B (`8aa89d363563400bae3104162bd9b47d86eb04623a47c974b2d207a2029c2b5c`)
- **`WorkResource/Textures/Icons/UI_Icons/IconPrefsPC.ini`** → `9,065` B (`6596a7469a6af0671a328054b765775ba76cb07ea5820b5a0ca8fe2c33d70596`)
- **`ReadMe.txt`** → `15,742` B (`3fad74917775ddb6afd1175b8695aec0116e74574214b7333049e8870435e714`)
- **Zero `.ppf` level packs changed**: all 50 have identical hashes in the supplied unpatched and 1.04 installations.

### Audio DLLs Changed
| File | CD Size | CD SHA-256 | Modern Size | Modern SHA-256 |
| :--- | ---: | :--- | ---: | :--- |
| `AudioDrv.dll` | `114,688` | `9bf6d30377b7e3201fe42aeeca0e0a3e1d998c87f805507c4616eb6ebd8867d2` | `157,184` | `88e8ee8f56522f9e1486a55940c6b266d2a89d0f9fd5a3cb3f9d67f91060b0ba` |
| `isactwin.dll` | `270,336` | `ed2a9a81a973507e5b902bb3314e8b64aeb63c0572911d55b78acc5784d1e9b8` | `303,616` | `e8d07198cf337354eaa4d8fc3760d9d4f69bf3ab00ea9a04b335b3d46d82d17c` |

## 2. Five-Disc Retail ISO Inventory

The retail PC release uses a 5-disc **InstallShield multi-volume cabinet** (`DATA1.HDR` + `DATA1.CAB`–`DATA6.CAB`), plus a loose `SYSTEM/` folder on Disc 5 containing the executable, runtime DLLs, and `PSYCHONA.PKG`.

| Disc | Volume Label | Size (bytes) | Files | SHA-256 | Key Contents |
| :--- | :--- | ---: | ---: | :--- | :--- |
| Disc 1 | `PSYCHONAUTS` | `631,146,496` | 22 | `f1d8399d76218838a46e1e14615a8ae1c2498906d5497c8e20cca0756b18b7e6` | `DATA1.CAB` (344,805 B), `DATA1.HDR` (68,009 B), `DATA2.CAB` (590,338,048 B), `SETUP.EXE`, `PSYCHOLA.EXE`, `DIRECTX/`, `README.TXT`, `AUTORUN.INF` |
| Disc 2 | `PSYCHONAUTS2` | `677,232,640` | 4 | `43e9fece152adb8450950d3b17a30d0b0a7d675f2561d3a750c928f62f2d8def` | `DATA3.CAB` (676,775,936 B), `WILSON.EXE`, `PSYCHONA.ICO`, `AUTORUN.INF` |
| Disc 3 | `PSYCHONAUTS3` | `677,232,640` | 4 | `c9150cff893461c5f79907b17e97f2acb250a3d46c8b24a4fd22f5ea53d9c256` | `DATA4.CAB` (676,775,936 B), `WILSON.EXE`, `PSYCHONA.ICO`, `AUTORUN.INF` |
| Disc 4 | `PSYCHONAUTS4` | `677,232,640` | 4 | `c8465234aedfeb896f7066c79c4da1b9c4757557763f0eef5c160aa8785071ed` | `DATA5.CAB` (676,775,936 B), `WILSON.EXE`, `PSYCHONA.ICO`, `AUTORUN.INF` |
| Disc 5 | `PSYCHONAUTS5` | `491,487,232` | 15 | `ee1fe4a3ce24d78e67a366c94bb9f4cc9fdcb7a694436d0ec292bce119e0f0ba` | `DATA6.CAB` (323,733,590 B), loose `SYSTEM/` (`PSYCHONA.EXE` 13,221,888 B, `PSYCHONA.PKG` 151,566,336 B, `AUDIODRV.DLL`, `BINKW32.DLL`, `ISACTWIN.DLL`, `MSVCR71.DLL`, `OGG.DLL`, `OPENAL32.DLL`, `VORBIS.DLL`, `VORBISFI.DLL`, `README.TXT`), `WILSON.EXE` |

Because game assets (including `MajescoLogo.bik`) are stored inside the multi-volume InstallShield cabinet rather than as loose files on a single disc, extracting extras from ISOs requires an InstallShield cabinet reader (such as `unshield`) across `DATA1.HDR` and `DATA2.CAB`–`DATA6.CAB`, or copying directly from an installed CD folder (`WorkResource/cutscenes/prerendered/MajescoLogo.bik`).

## 3. Prerendered Videos (`.bik`)

- Every video in the CD install is **Bink 1 (`BIKi`), 640×480, 1 audio track**.
- Of 110 matching paths, 107 have matching dimensions, frame count and FPS. Header comparison does not establish equality of encoded video streams. GOG has 3 audio tracks in 60 matching files and 1 in the other 50.
- Only **4 exceptions** differed in presence, frame count, or FPS:

| Video | 2005 PC CD | Modern GOG |
| :--- | :--- | :--- |
| `MajescoLogo.bik` | `3,113,892` B, `640x480`, `29.970` fps, `290` frames, 1 audio | **Removed** |
| `INTRO.bik` | `148,249,500` B, `640x480`, `29.859` fps, `12,075` frames, 1 audio | `163,209,972` B, `640x480`, `29.839` fps, `12,066` frames, 3 audio |
| `LLBF.bik` | `12,892,528` B, `640x480`, `28.932` fps, `1,057` frames, 1 audio | `13,858,680` B, `640x480`, `30.000` fps, `1,096` frames, 3 audio |
| `lo_breakingnews.bik` | `1,108,412` B, `640x480`, `29.970` fps, `90` frames, 1 audio | `1,064,080` B, `640x480`, `30.000` fps, `90` frames, 1 audio |

### Aspect Ratio
The decompiled `GameApp::playVideoBink` in `psychonauts-decomp/src/firstpass/Video.cpp` initializes the blit position to zero and size to one before calling `BlitTexture`. This suggests a full-viewport blit. Actual aspect-ratio behavior on each renderer and resolution still needs a live check.

A possible **4:3 Video** option could center the video in a 4:3 rectangle with black bars on the sides of a widescreen viewport. Implementation and testing remain open.

## 4. `Psychonautsdata2.pkg`

- CD header: `(magic=1196118106, version=1, count=13490)`
- GOG header: `(magic=1196118106, version=1, count=13490)`
- Diff: **0 added, 0 removed, 0 size-changed.**

## 5. Meat Circus Script Diffs (#231)

Comparing compiled Lua 4.0 chunk constants in `MCTC.ppf` and `MCBB.ppf` identifies differences between the supplied CD and GOG packs. Constants alone do not establish control flow, dates or gameplay effects:

| Class | Pack(s) | 2005 PC CD Only | Modern GOG Only | Notes |
| :--- | :--- | :--- | :--- | :--- |
| `global.enemies.Knife` | `MCTC.ppf`, `MCBB.ppf` | `4000.0` | `2500.0`; `damageModifiers`, `kDART_DAMAGE_MOD_NO_KNOCK_BACK`, `kDART_DAMAGE_MOD_NO_POWER_INTERRUPT` | Matches PS2/Xbox; already handled by `Original Meat Circus` in `shared/tweaks/tweaks.lua` |
| `global.props.DamageTriggerVolume` | `MCBB.ppf` | None | `FieryEmbrace`, `Name`, `ff`, `kDART_DAMAGE_MOD_NO_KNOCK_BACK`, `kDART_DAMAGE_MOD_NO_POWER_INTERRUPT`, `sendMessageEx`, `strfind` | Matches PS2/Xbox; already handled by `Original Meat Circus` |
| `global.props.DeathPlane` | `MCTC.ppf`, `MCBB.ppf` | None | `GetCurrentLevelName`, `MCTC` | Handled by `Original Meat Circus` (`PsyLauncherDeathPlane`) in `shared/tweaks/tweaks.lua`; needs live playtest |
| `mc.MCBB` | `MCBB.ppf` | None | `ACH_COMP_MC`, `UnlockAchievement`, `TriggerSphere_New`, `rUDRLCamSphere1`, `rUDRLCamSphere2`, `setUDRLCam`, `setSecondaryTarget`, `kSECONDARYFLAG_AUTO_ROTATE`, `onExitedTriggerVolume`, `tUDRLPlatformPos`, `CA.Props.FloatingPlatform`, `Levels/MC_MeatCircus/Props/meatplatform.plb`, plus coords/constants (`91.7`, `185.1`, `325.1`, `520.2`, `603.5`, `1138.5`, `1200.0`, `1247.7`, `1557.2`, `1737.2`, `3038.3999`, `31807.5`, `32025.1992`, `32222.0`, `32225.1992`, `32771.8984`, `33225.6992`) | Burning-climb secondary camera is already suppressed by `Original Meat Circus`; `tUDRLPlatformPos` remains unused |
| `mc.props.RisingWater` | `MCBB.ppf` | None | `35048.6055`; `iGrabbedX`, `iGrabbedY`, `iGrabbedZ` | Height cap already bypassed by `Original Meat Circus` |

`mc.characters.KidCoach` and `mc.characters.EvilDad` remain verified from PS2 and the Feb 2005 Xbox build (already implemented in `shared/tweaks/tweaks.lua`).

## 6. Optional Original-vs-Modern Feature Matrix

| Difference | 2005 PC CD | Modern Steam/GOG | Status in Brain Tumbler |
| :--- | :--- | :--- | :--- |
| Little Oly starting health (`KidCoach`) | `20` | `60` | **Done** (`Original Meat Circus` in `shared/tweaks/tweaks.lua`) |
| Thrown knife speed (`global.enemies.Knife`) | `4000.0` | `2500.0` | **Done** (`Original Meat Circus`) |
| Knife knockback & power interrupt | Enabled | Disabled | **Done** (`Original Meat Circus`) |
| `FieryEmbrace` knockback & power interrupt | Enabled | Disabled | **Done** (`Original Meat Circus`) |
| Evil Dad phase-2 second attack | Present | Empty | **Done** (`Original Meat Circus`) |
| Rising water height cap (`RisingWater`) | Uncapped | Capped at `35048.6055` | **Done** (`Original Meat Circus`) |
| Burning-climb secondary camera (`mc.MCBB`) | Disabled | Enabled | **Done** (`Original Meat Circus`) |
| Falling in `MCTC` (`global.props.DeathPlane`) | Original path restored | Additional `MCTC` constants | **Done** (`Original Meat Circus` in `shared/tweaks/tweaks.lua`); needs live gameplay verification |
| CD install detection & edition label | `4226fa1c...` / `8909288f...` | `cec69da1...` | **Done** in multiplayer launchers, `problem_report.store()`, and `LauncherCore.FindGameDir()` |
| Opening Majesco logo (`MajescoLogo.bik`) | Present | Removed | **Recognized** in `video_skip_filter.h`; optional user-supplied copy CLI in `pc_cd.py` |
| Prerendered video aspect ratio | 4:3 (`640x480`) | Full-viewport blit suggested by decompilation | **Windows native candidate**: the optional 4:3 video setting redirects the Bink playback blit. Other renderers and live verification remain open. |
| Official patch 1.04 workflow | Unpatched → 1.04 | N/A | **Helpers + CLI done** (`pc_cd.py`); launcher UI flow planned |

## 7. Decompilation & Launcher Notes

- **Future CD decompilation:** The unpatched CD executable is a separate binary (2005-04-04 build, wrapped in SecuROM). It is not compatible with the exact Steam/GOG static recompilation target hash. Any future decomp/analysis work would target the unpacked/1.04 executable separately and keep CD hashes out of Steam/GOG checks.
- **Launcher CD install support (#233):**
  - Launchers and `problem_report.store()` detect CD installs by `Psychonauts.exe` SHA-256 (`4226fa1c...` unpatched and `8909288f...` for 1.04) and Windows `FindGameDir()` checks the default `Double Fine Productions\Psychonauts` folders.
  - The Windows launcher and CLI verify a user-supplied official **1.04 patch** and back up the original files before opening the patch wizard. Choose the unpatched CD folder in the wizard. The Windows launcher stores its backup in a protected `BrainTumbler-Patch-<id>` folder under the Windows system directory and displays the path after updating. Access may require administrator permission. The elevated patch action requires a local game installation whose files and parent directories cannot be modified by unprivileged users. The launcher refuses installations with writable paths. The backup uses the CLI manifest format and can be restored with `pc_cd.py restore <game_dir> <backup_dir>`. No patch files are hosted.
  - Add optional **Majesco Logo** extra sourced from the user's own CD install (`WorkResource/cutscenes/prerendered/MajescoLogo.bik`) or InstallShield cabinet extraction.
  - Verify **4:3 Videos** on native Windows with opening and story videos, then implement and verify the option for Recomp and the native Linux and macOS renderers. Track this in #630.
  - Keep **Original Meat Circus** toggles modular on modern Steam/GOG installs alongside widescreen and modern fixes.
- **Still needed:**
  1. Test Brain Tumbler single-player and multiplayer on 1.04. The author reported the Disc 1 prompt for both builds; record the test environment when reproducing it.
  2. Playtest `Original Meat Circus` in `MCTC` to verify `PsyLauncherDeathPlane` restores falling deaths properly in single-player and co-op.
