# PortHub

An Android app that signs in to Steam, GOG and/or Epic Games, lists the games you own, matches them against the
[OpenPortsGames](https://openportsgames.com) catalog of native Android ports, and sets a port up for you:

1. **Download game files** (Windows builds): Steam via JavaSteam's DepotDownloader, GOG via the Galaxy
   content-system v2 (modelled on Heroic's gogdl), Epic via its chunked manifests (modelled on Legendary).
   Every file is checksum-verified, and files that already verify are skipped.
2. **Install the port APK** from its GitHub release (or the catalog's download link).
3. **Put the files where the port expects them** (a fixed shared-storage folder, a staging folder for the
   port's own importer, or a folder you pick through the system file picker).
4. **Launch** the port.

The **Set up** button runs all four steps in a row. It asks for any missing permission first and continues
after you grant it. It only stops for Android's install confirmation and, for ports with their own storage,
a folder picker that opens directly on the port's folder. Each step can also be run on its own.

Every installer, and each game card (its best installer), carries a setup label (`ports/SetupLevel.kt`):

- **1-Click Setup**: PortHub does it all and the port finds the game by itself (`data.mode: "shared"`, a
  console port whose disc PortHub extracts into the folder it reads (`extractTo`), or a port that needs no files).
- **Semi-auto**: PortHub copies and installs; a basic step is left inside the port (pick the folder, sign in).
- **Manual Install**: the files go in place by hand, or are prepared on a computer (console `pick: "manual"` / `"pc"`).

The label is worked out from the recipe and `console_inputs.json`, never written down, so streamlining a port
(a PortHub fork, an `extractTo`, a new recipe) updates it. `SetupLevelTest` pins the rules.

## Console ports from your own backups

PortHub also sets up ports of console games (N64, Switch and others) from **dumps you made of games you own**.
The library's **Consoles** tab lists every console game with an Android port: the hand-written recipes below plus
every console port in the OpenPortsGames catalog (GameCube, Wii, Wii U, Xbox, Xbox 360, PlayStation 1/2/4, PSP, SNES,
NES, Game Boy/Color/Advance, DS, 3DS, Mega Drive, 32X, Sega CD, Saturn, Dreamcast, arcade). A filter next to the tab
narrows it to one console. `assets/extra_ports.json` adds about 130 Android ports found on GitHub that the catalog
doesn't list yet (about 100 console recompilations plus PC ports such as Oblivion, BioShock and Frostpunk, which
match Steam/GOG games by title); once the catalog lists a repo, its entry replaces ours. Catalog ports use the generic setup (install the APK, place your dump); the file you pick on a
game's page is taken to be that game, since the catalog has no checksums. Disc images and folders stay where they are.

What each port wants as game files was read from its README and is in `assets/console_inputs.json` (by GitHub repo):
`file` (a ROM, disc image, or .nsp/.xci plus keys), `folder` (for example extracted Switch exefs/romfs, or a disc's
folder with default.xex), `either`, `manual` (the port reads a fixed folder of its own; the step says which), `pc`
(prepared on a computer first; the step links the guide), `none` (needs no game files) or `gone` (the repo was
deleted, so install is disabled). Step 1 on a game's page follows it: **Pick file**, **Pick folder**, or **Open
guide**, with the README's requirements (version, region, keys) as its text. Many Switch recompilations only take
extracted exefs/romfs folders and never open .nsp/.xci files. Ports not in the file get both pickers on Switch and
a "check the README" note. Ports marked `iso` (Xbox 360 ports that want the disc as a folder with default.xex)
also get **Extract from ISO**: `backup/Xiso.kt` reads the disc's XDVDFS file system (trimmed XISO, XGD1/2/3 offsets,
as extract-xiso does; no keys or decryption) and copies the files next to the ISO, or into the folder the port
reads (`extractTo`). It checks free space first and skips files already extracted, so it can resume.
Ports with `extractTo` (Xbox and Xbox 360 recompilations such as Most Wanted, Carbon, Underground 2, Black, Def Jam
and DW5, which look for the game in a fixed folder like `Internal storage/MostWanted` and start as soon as it's
there) are set up in one go: **Set up** asks for the ISO, extracts it into that folder, installs the port and opens
it. Nothing is picked inside the port; the ISO is left as it is. [docs/console-ports.md](docs/console-ports.md)
lists every console port by system and input (regenerate it with `tools/console_list.py`). Tests:
`./gradlew testDebugUnitTest`.

**Switch .nsp/.xci conversion (optional, needs your own keys).** In Accounts > Switch keys you can import the
prod.keys dumped from your own Switch (kept in PortHub's private storage, deletable; PortHub ships and downloads no
keys). Switch ports that only take extracted folders then offer **Convert .nsp/.xci** in step 1: pick the game,
optionally its title update, and PortHub runs the bundled hactool (`backup/SwitchConvert.kt`) to write exefs/ and
romfs/ next to the dump (the update applied over the base), then hands that folder to the port. Title keys come from
the dump's own ticket. Not supported: compressed NCAs (some newer games) and .nsz/.xcz (decompress first).
hactool (github.com/SciresM/hactool, ISC) is built for arm64-v8a and x86_64 by `tools/build-hactool.sh <hactool
checkout>` with the Android NDK, as `app/src/main/jniLibs/<abi>/libhactool.so` (extracted on install so it can run).
Set up asks for the file or folder first, or for ports that read files themselves just
installs the port. You can also add whole folders of backups in Accounts, which are rescanned on refresh; games
found there appear in your library like store games. Each backup is identified like this:

- **N64 ROMs** (`.z64`, `.v64`, `.n64`): by the header's game id, then the SHA-1 is checked against the dumps the
  port lists as supported. Importing converts any byte order to big-endian `.z64`, which these ports require.
- **Switch dumps**: extracted `exefs`/`romfs` folders (title id read from `exefs/main.npdm`) or `.nsp`/`.xci`
  files (title id from the file name). These are used where they are, never copied, since they're often many GB.
- **Other ROMs** (`.sfc`, `.gba`, `.nes`, …): matched to catalog ports by their cleaned-up file name.

Backups appear in the library with a "Backup" badge, and **Set up** works as for store games: import, install the
port, copy the ROM to `Internal storage/PortHub/<game>`, launch. Catalog ports without a recipe install from the
catalog's APK link or the port's GitHub releases.

PortHub downloads only games you own, from your own Steam, GOG or Epic account. It never downloads console games,
ROMs or keys: console games come only from dumps you made yourself. The only console keys it uses are the Switch
`prod.keys` you import from your own console, and only for the optional .nsp/.xci conversion above. Ports that read
.nsp/.xci files themselves ask for your keys on their own.

## Build

Requires the Android SDK (platform 36) and JDK 17+ (Android Studio's bundled JBR works).

```
./gradlew assembleDebug        # -> app/build/outputs/apk/debug/app-debug.apk
```

## Layout

| Path | What it does |
| --- | --- |
| `store/Store.kt` | Store-neutral `LibraryGame`, per-game download folders, progress meter |
| `gog/GogClient.kt` | GOG OAuth (store's own page in a WebView), owned games, content-system v2 downloader |
| `epic/EpicClient.kt`, `epic/EpicManifest.kt` | Epic OAuth (+ paste-code fallback), library, binary/JSON manifest parser, chunk downloader |
| `backup/Backups.kt` | Backup folders, ROM/Switch dump identification, N64 byte-order conversion and import |
| `ui/AccountsScreen.kt` | Sign in/out per store; GOG/Epic login screens |
| `steam/SteamManager.kt` | Connection, QR / password + Steam Guard sign-in, refresh-token resume, owned-games list via PICS |
| `steam/SteamDownloads.kt` | Depot downloads into `Android/data/dev.porthub/files/steam/<appid>` |
| `ports/Catalog.kt` | Fetches and caches `https://openportsgames.com/api/ports.json`, matches by game title |
| `ports/Recipe.kt` + `assets/recipes.json` | Hand-written setup recipes, keyed by Steam app id |
| `ports/ApkInstaller.kt` | GitHub release lookup, APK download, `PackageInstaller` session |
| `ports/DataPlacer.kt` | Glob-filtered copy to shared storage or a SAF tree |
| `ui/` | Compose screens: login, library, game detail |

## Recipes

### Goals for every port

- **Launch straight into the game.** After setup, opening the port should start the game: no folder to pick,
  no import screen, no extra launcher steps, wherever the port allows it.
- **Install and prepare on the device.** PortHub downloads the game and the port's released APK and does any
  preparation on the phone itself (copy to the folder the port searches, `rootMarker`, `zipAs`, conversions).
- **Nothing to build or compute at install time.** Setting a game up on the device must never depend on building
  anything, on GitHub Actions or on other remote compute. A build that runs once, or by hand, ahead of time (a
  PortHub fork's release, see [PortHub forks](#porthub-forks)) is fine, as long as the device then only downloads
  the result and the build stays within GitHub's free allowance. In order of preference: use the upstream release
  as it is, with PortHub doing the prep; ask the port's developer for a small hook; do it on the device; build a
  fork's release by hand.
- **GitHub's limits** ([Actions billing](https://docs.github.com/en/billing/concepts/product-billing/github-actions)):
  standard GitHub-hosted runners are free in public repositories, which all PortHub forks are. In private
  repositories a Free account includes $12 of compute a month (about 2,000 Linux or 1,200 Windows minutes at the
  listed rates) and 500 MB of artifact storage; without a payment method on file, Actions stops once that is used
  up. Git LFS downloads during a build (Rotating Art Launcher's fork pulls about 137 MB, cached afterwards) count
  separately under GitHub's LFS allowance.

`app/src/main/assets/recipes.json` ships 111 recipes: 93 for store games (below) and 18 console ports that run from
your own backup: Super Mario 64 (Ghostship), Ocarina of Time (Ship of Harkinian), Majora's Mask (2 Ship 2
Harkinian, Zelda64 Recompiled), Mario Kart 64 (SpaghettiKart), Star Fox 64 (Starship), Paper Mario (Paperboat),
Banjo-Kazooie, Banjo-Tooie (Tooie Recompiled), GoldenEye 007 (Project Midas), Perfect Dark, Conker's Bad Fur Day,
Donkey Kong 64, Mystical Ninja Goemon, and on Switch Link's Awakening (LASRecomp), Monster Hunter Generations
Ultimate, Metroid Prime Remastered and Animal Crossing: New Horizons. All console recipes are marked experimental
until tested with real dumps.

The second batch of store recipes covers ports that the OpenPortsGames catalog doesn't list for Android. They come
from the FanGamesDB and DroidPorts lists, and each one was checked to have an Android APK on GitHub. Their data
layouts come from each port's README. None of them has been tested on a device yet.

Store-game recipes:

| Game (Steam app) | Port | Data handling |
| --- | --- | --- |
| Half-Life (70) | Xash3D FWGS | `xash/valve` |
| Celeste (504230) | CelesteAndroid | staged, FNA beta branch |
| Stardew Valley (413150) | Cinderbox | `StardewValley/desktop/GameFiles` |
| Cave Story+ (200900) | doukutsu-rs | picker into the port's documents provider |
| Caesar III (517790) | Julius | staged |
| Morrowind GOTY (22320) | OpenMW Android | staged `Data Files` |
| Serious Sam TFE / TSE (41050 / 41060) | Serious-Sam-Android | `SeriousSamTFE` / `SeriousSamTSE` |
| GTA III (12100) | RE3 Android Evolved | `re3GTA` (experimental) |
| Unreal Gold (13250) | Unreal-Android | `Unreal` (experimental: v226 vs v200) |
| Unreal Tournament GOTY (13240) | UT99-Android | staged (experimental: v436 vs v400) |
| FTL (212680) | Pocket Wormhole, PortHub build ([PepePondo/pocket-wormhole](https://github.com/PepePondo/pocket-wormhole)) | `PortHub/FTL/ftl.dat`, read in place; no picker |
| Starbound (211820) | OpenStarbound Mobile | staged `packed.pak` |
| Hollow Knight (367520) | HK: DualSouls | staged folder + release `.xdelta` patch (experimental) |
| System Shock EE (410710) | System Shock Android, PortHub build ([PepePondo/system-shock-android](https://github.com/PepePondo/system-shock-android)) | `PortHub/SystemShock/res`, imported by itself; no picker (experimental) |
| RimWorld, Valheim, Project Zomboid, Slay the Spire 2 | RimDroid, ValDroid, Zomdroid, StS2 Launcher | `none`: the launcher downloads from Steam itself |
| Slay the Spire 2 (2868840) | StS2 Mobile, PortHub build ([PepePondo/Sts2MobileLauncher](https://github.com/PepePondo/Sts2MobileLauncher)), leads | `PortHub/Slay the Spire 2` (pck, release_info, data folder), imported by itself; welcome setup skipped, game launches directly, Disclaimer Fit mod included; no second Steam sign-in |
| Songs of Syx (1162750), Final Fantasy VII (39140), Skyrim (72850) | SyxDroid, FF7Recomp, Androidborn | `none`: the launcher downloads from Steam itself |
| Fallout (38400) | Fallout CE, PortHub build ([PepePondo/fallout1-ce](https://github.com/PepePondo/fallout1-ce)) | `PortHub/Fallout`, run in place; no picker |
| Fallout 2 (38410) | Fallout 2 CE, PortHub build ([PepePondo/fallout2-ce](https://github.com/PepePondo/fallout2-ce)) | `PortHub/Fallout 2`, run in place; no picker |
| Deus Ex GOTY (6910) | OpenDE | `Deus Ex`, found by the port (experimental) |
| Devil May Cry 3 SE (6550) | DMC3 Recomp | staged, needs the supported `dmc3se.exe` (experimental) |
| RollerCoaster Tycoon 2 (285330) | OpenRCT2 | `rct2`, found by the port (experimental) |
| Heroes of Might and Magic III (GOG) | VCMI | staged (experimental) |
| Kingdoms of Amalur: Re-Reckoning (1041720) | Open Amalur | staged (experimental) |
| OMSI 2 (252530) | openOMSI | `openOMSI/OMSI 2` (experimental) |
| S.T.A.L.K.E.R. trilogy (4500 / 20510 / 41700) | OpenXRay Android | staged (development preview) |
| Spore (17390) | spore-re | `Spore` (experimental, needs Galactic Adventures) |
| Prototype (10150) | proto-re | `Prototype` (experimental) |
| Red Alert 2 (2229850) | RA2 Engine, PortHub build ([PepePondo/ra2-engine](https://github.com/PepePondo/ra2-engine)) | `PortHub/Red Alert 2`, imported by itself; no picker (experimental) |
| Blood II (299050) | OpenBlood2 | `openblood2/Blood II`, found by the port (experimental) |
| Torchlight (41500) | Torchlight Rekindled, PortHub build ([PepePondo/torchlight-rekindled](https://github.com/PepePondo/torchlight-rekindled)) | `PortHub/Torchlight` (`Pak.zip` + `music`), found by itself; no picker (experimental) |
| DOOM 3 / Quake 4 (9050 / 2210) | idTech4A++ | `base` / `q4base` in `diii4a`, its default folder (experimental) |
| Resident Evil (GOG) | Resident Evil 1996 Android | staged (experimental) |
| Sid Meier's SimGolf (GOG) | OpenSGolf, PortHub build ([PepePondo/opensgolf](https://github.com/PepePondo/opensgolf)) | `PortHub/SimGolf`, imported by itself; no picker (experimental) |

The third batch (November 2026) covers every port that matched a game in the developer's Steam library without a
recipe, from each port's README and its latest release:

| Game (Steam app) | Port | Data handling |
| --- | --- | --- |
| Counter-Strike / Team Fortress Classic (10 / 20) | CS16Client / TF15-Client | `xash` (`valve` + `cstrike` / `tfc`), needs Xash3D FWGS |
| Garry's Mod (4000) | GDroid | `srceng` (`garrysmod`, `sourceengine`, `platform`) |
| GTA: Vice City (12110) | reVC Android Evolved | `reVC` |
| Selaco (1592280) | GZSelaco | `Selaco/Selaco.ipk3` |
| Plants vs. Zombies GOTY (3590) | PvZ Portable, PortHub build ([PepePondo/PvZ-Portable](https://github.com/PepePondo/PvZ-Portable)) | `PortHub/Plants vs Zombies` (`main.pak` + `properties`), imported by itself; no picker |
| Prince of Persia SoT / WW / T2T (13600 / 13500 / 13530) | Cleverdee's recomps | staged (experimental) |
| Oblivion (22330), Skyrim (72850) | Oblivion_Android, Skyrim_Android | staged (experimental, need DirectX DLLs) |
| DOOM + DOOM II (2280), DOOM 3 BFG (208200) | Classic Core | staged WADs / `base` (experimental) |
| Alabaster Dawn | RadicalFish Ports, PortHub build ([PepePondo/alabaster-android](https://github.com/PepePondo/alabaster-android)) | `PortHub/Alabaster Dawn`, read by path; no picker (experimental) |
| Jedi Knight: Dark Forces II | OpenJKDF2, PortHub build ([PepePondo/OpenJKDF2](https://github.com/PepePondo/OpenJKDF2)) | `PortHub/Jedi Knight`, run in place; no picker (experimental) |
| Mount & Blade: Warband, Oxygen Not Included, Slay the Spire, Fallout: New Vegas (OpenNevada) | various | staged (experimental) |
| R.E.P.O. | R.E.P.O.E.V.R | staged as `REPO_Data.zip`, made by PortHub (experimental) |
| X-COM: UFO Defense (7760) | OpenXcom | `openxcom/UFO`, its default data folder (experimental) |
| Morrowind (22320), Serious Sam TSE (41060) | OpenMW Android (Sisah2), aarcangeli's port | second ports for these games |
| Celeste (504230, Linux depots) | Rotating Art Launcher, PortHub build ([PepePondo/RotatingartLauncher](https://github.com/PepePondo/RotatingartLauncher)) | `Celeste.zip` (`data.zipAs`), added by itself; no picker (experimental) |
| Barony, Call of Duty, Endless Sky, Spelunky, Buckshot Roulette, Project Zomboid (2 forks), Slay the Spire 2 | various | `none`: the data is prepared elsewhere, or the APK is the game |
| BioShock Classic, Noita, Prison Architect, NFS Most Wanted 2005 | GOG-only (or non-Steam) builds | the Steam copy gets an "unavailable" entry explaining why |

Ports with no installable APK (Broforce, POSTAL 2, tboi-recomp, GZDoom, OpenLara, RSDKv5, PvZ Fusion, Dark Forces VR,
OpenMW desktop), or ones built on a PC (Impulse-FONV, RunnerRecompiled, PvZ DLC Edition) or needing another release
(Glassline, Vulkan-GTA-V) get an `unavailable` recipe: the game page explains why and links the port instead of
offering a setup that can't work.

Store games never get the generic fallback for a catalog port made from a console release only (Switch, Xbox 360,
GameCube…): those need the user's console copy, so the game page lists them with a pointer to the Consoles tab.
A port that has any hand-written recipe is never offered generically either, so a recipe's `steamAppIds` also
stops wrong title matches (Steam's "DOOM" is the 2016 game, "Tomb Raider" the 2013 one).

"Staged" means the files are copied to `Internal storage/PortHub/<game>` and you pick that folder in the
port's own importer.
Games with a catalog match but no recipe get a generic fallback: install the listed APK and copy the whole
game folder to `Internal storage/PortHub/<game>`.

Recipe fields:

- `steam.os` / `steam.branches`: which depots to fetch. The first branch that exists on the app wins.
- `apk.repo` + `apk.tag` + `apk.assetPattern`: the GitHub release asset to install. `tag` can be `latest` (GitHub's
  latest full release), `newest` (the newest release with a matching asset, pre-releases included) or a fixed tag.
- `aliases`: other store titles for the game, for GOG/Epic names that add a subtitle.
- `steam.os` / `steam.osArch` pick the depots to download; `steam.depots` names exact depot ids instead (e.g. a
  game's Linux depot), skipping that filter.
- `data.mode`:
  - `shared`: copy to `Internal storage/<target>`.
  - `stage`: copy there, then pick the folder in the port's importer.
  - `saf`: the user picks the destination folder.
- `data.include`: globs (`**`, `*`) relative to the depot root.
- `data.requiredFiles`: files whose absence produces a warning, for example the wrong Steam branch.
- `data.rootMarker`: a file or folder name (e.g. `GEODATA`); the shallowest folder holding it becomes the root that
  `include` and `target` are relative to, for store builds that wrap the game in an extra folder.
- `data.zipAs`: pack the matched files into one ZIP of that name in `target`, for ports that import a ZIP.
- Prefer `shared` with the folder the port searches by itself (read from its source) over `stage`: then the port
  finds the game without a picker.
  Recipes in `shared` mode count as automatic: a game page lists them first and folds its other installers under
  "Alternative installers". A recipe's `primary` overrides that: `true` keeps a semi-automatic installer on top
  (a better port overall, like CelesteAndroid), `false` folds an automatic one away.
- `data.mode: "none"`: no Steam download or copy, for launchers that fetch the game themselves.
- `portSteps`: for a semi-automatic recipe (`stage`, `saf`), the short steps left to do inside the port, with the
  port's own button names and the exact folder ("Tap 'Select game files'.", "Pick Internal storage/PortHub/Celeste.").
  The game page shows them under "Finish in the port"; recipes without them get generic steps.
  With Android's "Display over other apps" allowed (a button on the game page), launching a semi-automatic port
  also floats these steps over it as a small card (StepOverlay) with Back, Next/Done and ×.
- `apk.extraAssets`: regexes for other release files to download next to the game data (e.g. a patch).
- `experimental`: shows a warning that the recipe isn't confirmed with the Steam release.
- `unavailable`: why PortHub can't set the port up. The game page shows it with a link to the port; no setup steps.
- `backup`: for console ports. `system`, `n64Ids` (header game ids), `sha1` (supported dumps), `titleIds`
  (Switch), `fileName` (name the port expects). Use `data.mode: "source"` for dumps the port reads in place.

Steam games match recipes by app id. GOG and Epic games match by title against the recipe's `game`
field (edition suffixes like "GOTY" are ignored). Launcher-only recipes (`data.mode: "none"`) with Steam app ids only
match Steam copies, because those launchers download from Steam themselves.

### Credits and donation links

Each port page ends with who made the port, a link to its source and, when the developer publishes them, their
donation links. These come from `app/src/main/assets/credits.json`, keyed by lower-case GitHub `owner/repo`: the
links in each repo's `FUNDING.yml` (or its owner's `.github` repo) and in its README. Only https links are kept, at
most four per port. Refresh it with `python3 tools/update_credits.py` (needs the GitHub CLI) and review the diff;
the app only shows what is in the bundled file.

### PortHub forks

A few ports only offer their own folder picker. For those, PortHub installs its own build from a fork under
[PepePondo](https://github.com/PepePondo) whose only change is to use the folder PortHub copies the game to
([Fallout CE](https://github.com/PepePondo/fallout1-ce), [Fallout 2 CE](https://github.com/PepePondo/fallout2-ce),
[Torchlight Rekindled](https://github.com/PepePondo/torchlight-rekindled), [System Shock](https://github.com/PepePondo/system-shock-android),
[Pocket Wormhole](https://github.com/PepePondo/pocket-wormhole), [RA2 Engine](https://github.com/PepePondo/ra2-engine),
[RadicalFish Ports](https://github.com/PepePondo/alabaster-android), [Rotating Art Launcher](https://github.com/PepePondo/RotatingartLauncher),
[OpenJKDF2](https://github.com/PepePondo/OpenJKDF2), [OpenSGolf](https://github.com/PepePondo/opensgolf),
[PvZ Portable](https://github.com/PepePondo/PvZ-Portable), [StS2 Mobile](https://github.com/PepePondo/Sts2MobileLauncher)).
StS2 Mobile's build can't be made from source without the game, so its fork repackages the upstream release APK
instead (`porthub/build.sh`: adds PortHub's entry activity and mod, renames and re-signs it); it's rebuilt by hand
after each upstream release.
Each fork:

- keeps its changes on a `porthub` branch (the default branch), and installs under its own package name, next to the original app;
- merges the original project's changes when its `PortHub` workflow is run by hand (Actions > PortHub > Run workflow;
  `.github/workflows/porthub.yml`), and opens an issue if they no longer merge. There is no schedule for now, so
  Actions usage stays visible; a manual run always builds a new release, even when nothing upstream changed;
- publishes a signed release, which the recipe installs. All forks share one signing key, kept as the
  `PORTHUB_KEYSTORE_BASE64` and `PORTHUB_KEYSTORE_PASSWORD` secrets; keep its backup safe, since builds signed with
  another key can't update existing installs.

Some ports can't be forked this way: their build compiles the game's own executable (Celeste, the Prince of Persia
trilogy, Kingdoms of Amalur), or they only read the game through a folder-picker permission and have no file-path
mode (Julius, Resident Evil 1996). Celeste goes through the Rotating Art Launcher fork instead, and Alabaster Dawn's fork adds a
file-path mode next to its folder picker.

`credits.json` marks each fork with `forkOf`, so its page credits the original developer and shows their links.

### Recipe check

`tools/check_recipes.py` resolves every recipe's release the way the app does (`latest`, `newest`, or a
named tag) and checks that `assetPattern` and each `extraAssets` pattern still match a file. Recipes marked
`unavailable` or using a `directUrl` are skipped. Run it locally with
`GITHUB_TOKEN=$(gh auth token) python3 tools/check_recipes.py`.

The `Recipe check` workflow is **paused**: it's disabled on GitHub and has no schedule, so it only runs when
started by hand (after `gh workflow enable recipe-check.yml`). If a recipe fails, it opens an issue labelled `recipe-check` (or comments on the open one)
with a table of what broke, and closes the issue once everything passes again.

## Notes

- Steam often answers repeat app-info requests with only a sha and no data, so the library keeps a
  per-app index (`steam_app_index.json`) and only replaces entries when Steam sends real data.
- Tested on a Retroid Pocket 5: Steam (Half-Life, Celeste, Fallout) and GOG (Serious Sam TFE). Epic is untested.
- Android won't install apps with less than about 1 GB free, and may clear app caches mid-install when space is low.
  PortHub now says so instead of showing a stack trace, and checks free space before copying game files.
- GOG/Epic: encrypted Epic chunks and GOG generation-1 (pre-Galaxy) builds aren't supported yet.
- Only refresh tokens are stored. GOG and Epic passwords are typed into the stores' own pages, never into
  PortHub.

- Sign-ins: only the stores' tokens are kept (no passwords), in app-private storage, encrypted with a key held in
  the Android Keystore (`security/Secrets.kt`); tokens saved by older builds are encrypted on first start. GOG and
  Epic are signed in on the store's own page; Steam's QR sign-in never handles your password. Signing out deletes
  the tokens and the sign-in page's cookies, and asks Epic to end the session. Steam and GOG tokens can't be
  revoked from the app: remove PortHub from your account's devices on the store's site if a copy may have leaked.
- Port APKs are only downloaded over HTTPS (also after redirects), and sign-in pages never load plain-HTTP pages.
  Cleartext is otherwise allowed only because Steam's CDN serves depot chunks over HTTP (each is encrypted and
  checksum-verified).
- JavaSteam's detailed log goes to logcat only in debug builds.
- Needs "Install unknown apps" and "All files access" permissions. The app links to both settings.
- Catalog data © OpenPortsGames contributors, CC BY 4.0.
- Console cover art: N64 box art from libretro-thumbnails, Switch banners from the Nintendo eShop CDN (URLs
  found via titledb). Set per recipe in the `cover` field.
  Catalog console games use `assets/console_covers.json` (same sources, matched by title); games without a
  match show their name on the console's colour.
- Images are fetched with a PortHub user agent, because Wikimedia (most catalog covers) rejects OkHttp's default.
