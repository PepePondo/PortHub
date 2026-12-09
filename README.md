# PortHub

An Android app that signs in to Steam, GOG and Epic, lists the games you own (plus console games you've dumped
yourself), matches them against the [OpenPortsGames](https://openportsgames.com) catalog of native Android ports,
and sets a port up for you. Get it from [Releases](https://github.com/PepePondo/PortHub/releases) (arm64).

**Set up** does it all in one go, asking for any missing permission first:

1. **Download the game**: Steam (JavaSteam DepotDownloader), GOG (Galaxy content-system v2) or Epic (chunked
   manifests). Every file is checksum-verified; files that already verify are skipped.
2. **Install the port** from its GitHub release (or the catalog's download link).
3. **Put the files where the port looks**: a fixed folder, a ZIP the port imports, a staging folder for its own
   importer, or a folder you pick.
4. **Launch** the port.

Each step can also be run on its own, and **Free up space** can delete PortHub's download once a game is set up.

## Setup labels

Every installer, and each game card (its best installer), shows how much PortHub does (`ports/SetupLevel.kt`):

| Label | Meaning |
| --- | --- |
| **1-Click Setup** | Everything happens in PortHub; the port finds the game by itself. At most an in-app pop-up (a permission, a notice). |
| **Semi-auto** | PortHub downloads, copies and installs; a basic step is left in the port (pick a folder, tap the game, sign in). The steps float over the port on a small card (needs "Display over other apps"). |
| **Manual Install** | The files go in place by hand, or are prepared on a computer first. |

Labels are worked out from each recipe and `console_inputs.json`, never written down, so streamlining a port moves
its label by itself; `SetupLevelTest` pins the rules. 1-Click installers lead a game's page; the others fold under
"Alternative installers" (a recipe's `primary` overrides that).

## Goals for every port

- **Launch straight into the game**: no folder to pick, no import screen, no extra launcher steps, wherever the port
  allows it.
- **Prepare on the device**: PortHub does the copying, zipping, ISO extraction or conversion on the phone.
- **Nothing to build at install time.** A build that runs once or by hand ahead of time (a fork's release) is fine,
  as long as the device only downloads the result and it stays within GitHub's free allowance (standard runners are
  free in public repos; private repos get $12 of compute a month and stop without a payment method;
  [details](https://docs.github.com/en/billing/concepts/product-billing/github-actions)). Preference: the upstream
  release as it is, then a small hook from the developer, then on-device prep, then a PortHub fork.

## Making your port work with PortHub

If you make an Android port and want it to be **1-Click** in PortHub (no fork needed), these are what matter most:

1. **Publish an APK on GitHub Releases** with a stable asset name (e.g. `myport-arm64-v8a.apk`), a fixed package
   name, and a rising `versionCode`, so updates install over the last one. arm64 is enough.
2. **Find the game in a fixed folder by yourself.** On start, look in
   `Internal storage/PortHub/<Game>` (or a documented folder of your own), ask once for All files access
   (`MANAGE_EXTERNAL_STORAGE`) if you can't read it, and use the files from there. Keep your picker as a fallback.
   This is the single change that makes a port 1-Click.
3. **Take the store files as they are.** The Steam/GOG/Epic install layout is what PortHub has (Windows by default;
   Linux depots also work). If you need only some files, say which (exact names, version, branch) in your README.
   If you need a ZIP or a conversion, document it: PortHub can zip and extract on the device, but can't run a build.
4. **Start the game straight away** once the files are found: no import screen, wizard or extra tap on later
   launches. Pop-ups such as a permission or a one-time notice are fine.
5. **Never require building with the game.** A port whose APK must be compiled from the player's game files can't
   be set up from a phone.
6. **Say what you need in your README** (files, version, region, folder) and add a `LICENSE` and a `FUNDING.yml`:
   PortHub shows your credit and donation links on the port's page.

Then open an issue or pull request here with a `recipes.json` entry (see [Recipes](#recipes)): `apk.repo` and
`assetPattern`, `data.mode: "shared"`, the `target` folder you read and the `include`/`requiredFiles` globs. PortHub
never hosts or shares game files; players always download their own copies.

## PortHub forks

When a port only offers its own folder picker, PortHub installs its own build from a fork under
[PepePondo](https://github.com/PepePondo) that reads the folder PortHub copies the game to (asking once for All files
access), so the game is 1-Click:

| Game | Fork |
| --- | --- |
| Fallout, Fallout 2 | [fallout1-ce](https://github.com/PepePondo/fallout1-ce), [fallout2-ce](https://github.com/PepePondo/fallout2-ce) |
| Torchlight | [torchlight-rekindled](https://github.com/PepePondo/torchlight-rekindled) |
| System Shock EE | [system-shock-android](https://github.com/PepePondo/system-shock-android) |
| FTL | [pocket-wormhole](https://github.com/PepePondo/pocket-wormhole) |
| Red Alert 2 | [ra2-engine](https://github.com/PepePondo/ra2-engine) |
| Alabaster Dawn | [alabaster-android](https://github.com/PepePondo/alabaster-android) |
| Jedi Knight: Dark Forces II | [OpenJKDF2](https://github.com/PepePondo/OpenJKDF2) |
| SimGolf (GOG) | [opensgolf](https://github.com/PepePondo/opensgolf) |
| Plants vs. Zombies | [PvZ-Portable](https://github.com/PepePondo/PvZ-Portable) |
| Slay the Spire 2 | [Sts2MobileLauncher](https://github.com/PepePondo/Sts2MobileLauncher) (also skips the welcome setup, launches directly, and adds a mod that keeps the Early Access notice inside its panel; source in `tools/sts2-disclaimer-fit`) |
| Celeste (alternative), Axiom Verge | [RotatingartLauncher](https://github.com/PepePondo/RotatingartLauncher) (adds the game from PortHub's ZIP and starts it, skipping its own pop-ups; runs other FNA games on Mono with a stand-in Steam API and a controller touch layout; Semi-auto, since the launcher opens first) |
| Gravity Circuit | [love-android](https://github.com/PepePondo/love-android) (LÖVE runner that opens the `.love` PortHub extracts, with touch controls that hide when a controller is used) |

Each fork keeps its changes on a `porthub` branch (the default), installs next to the original app under its own
package name, and publishes a signed release that the recipe installs. Its `PortHub` workflow is **manual only**
(Actions > Run workflow): it merges upstream changes (opening an issue if they conflict) and builds a release. All
forks share one signing key (`PORTHUB_KEYSTORE_BASE64` / `PORTHUB_KEYSTORE_PASSWORD` secrets); keep its backup safe,
since builds signed with another key can't update existing installs. StS2 Mobile can't be built from source without
the game, so its fork repackages the upstream release APK instead (`porthub/build.sh`); re-run it after each upstream
release. `credits.json` marks forks with `forkOf`, so their pages credit the original developer.

Not forkable this way: ports whose build compiles the game's own executable (CelesteAndroid, the Prince of Persia
trilogy, Kingdoms of Amalur) and ports that only read through a folder-picker permission (Julius, Resident Evil 1996).

## Console ports from your own backups

The **Consoles** tab lists every console game with an Android port: 20 hand-written recipes (N64 decomps and
recompilations, four Switch recompilations), every console port in the catalog, and about 440 more from
`assets/extra_ports.json` that the catalog doesn't list yet. [docs/console-ports.md](docs/console-ports.md) lists
the 340 whose README needs are recorded, by system and by what they want (regenerate with `tools/console_list.py`).

- **What each port wants** (from its README) is in `assets/console_inputs.json`: `file`, `folder`, `either`,
  `manual` (a fixed folder of its own), `pc` (prepared on a computer), `none` or `gone`. Step 1 on the game's page
  follows it, with the README's version, region and key requirements.
- **Xbox / Xbox 360 discs**: ports marked `iso` get **Extract from ISO** (`backup/Xiso.kt`, plain XDVDFS, no
  decryption). Ports with `extractTo` read a fixed folder (Most Wanted, Carbon, Underground 2, Black, Def Jam, DW5,
  …), so **Set up** asks for your ISO, extracts it there, installs the port and opens it: 1-Click.
- **Switch .nsp/.xci → exefs/romfs** (optional): import the `prod.keys` from your own Switch in Accounts, and ports
  that only take extracted folders offer **Convert .nsp/.xci** (bundled hactool, `backup/SwitchConvert.kt`; built by
  `tools/build-hactool.sh`). Not supported: compressed NCAs, .nsz/.xcz.
- **Identifying backups**: N64 ROMs by header id and SHA-1 (imported as big-endian `.z64`); Switch dumps by title id
  (used in place, never copied); other ROMs by file name. Add whole backup folders in Accounts.

PortHub never downloads console games, ROMs or keys: you supply dumps of games you own. The only keys it uses are the
Switch `prod.keys` you import, and only for the optional conversion.

## Recipes

`app/src/main/assets/recipes.json` has 125 hand-written recipes (105 store games, 20 console). Games with a catalog
match but no recipe get a generic one: install the listed APK and copy the game to `Internal storage/PortHub/<game>`.
Steam games match recipes by app id, GOG and Epic by title (`game`, `aliases`). Store games never get a port made
from a console release only; their page points to the Consoles tab.

| Field | Use |
| --- | --- |
| `apk.repo`, `apk.tag`, `apk.assetPattern`, `apk.packageName` | The release asset to install. `tag`: `latest`, `newest` (pre-releases too) or a fixed tag. `apk.directUrl` for non-GitHub APKs, `apk.extraAssets` for files needed next to the game (e.g. a patch). |
| `steam.os`, `steam.osArch`, `steam.branches`, `steam.depots` | Which depots to download (first existing branch wins); `depots` names exact depot ids. |
| `data.mode` | `shared` (copy to `Internal storage/<target>`, which the port searches), `stage` (copy there, pick it in the port), `saf` (you pick the port's folder), `source` (console dump used in place), `none` (the launcher downloads the game itself). |
| `data.include`, `data.requiredFiles` | Globs to copy; files whose absence warns (e.g. the wrong branch). |
| `data.rootMarker`, `data.zipAs` | Re-root at the folder holding a marker file; pack the files into one ZIP the port imports. |
| `portSteps` | Steps left inside the port, with its own button names. Any steps make the recipe Semi-auto. |
| `primary` | `true` leads the game page even if Semi-auto, `false` folds a 1-Click installer away. |
| `experimental`, `unavailable` | A warning badge; or why it can't be set up (shown instead of the steps, with a link). |
| `backup` | Console ports: `system`, `n64Ids`, `sha1`, `titleIds`, `fileName`. |
| `saves.cloud`, `saves.target` | Steam Cloud files under `cloud` (with its root token, e.g. `%GameInstall%Save/`) go to `Internal storage/<target>`, the port's save folder. Without it, cloud saves are mirrored to `Internal storage/PortHub/<game>/Steam Cloud/<token>/...`. |

**Steam Cloud saves** (download only, `SteamCloudSaves.kt`). A mapping is only possible when the port keeps saves
in shared storage in the PC layout; ports that save in their own app folder can't be reached. Debug builds log a
game's real cloud paths: `adb shell am start -n dev.porthub/.MainActivity --es porthub_cloud_list "<app ids>"`.
Checked 2026-12-06 against every Steam recipe:

| Game | Cloud files | Port's saves | Status |
| --- | --- | --- | --- |
| Selaco (GZSelaco) | `%GameInstall%Save/` | `Selaco/savegames` | Mapped |
| Enter the Gungeon (Unity runner) | `%WinAppDataLocalLow%Dodge Roll/Enter the Gungeon/` | `PortHub/Enter the Gungeon/Saves` | Mapped |
| Stacklands (Unity runner, APK built on a PC) | `%WinAppDataLocalLow%sokpop/Stacklands/` | `PortHub/Stacklands/Saves` | Mapped (tested) |
| Skyrim (Skyrim_Android) | `%WinMyDocuments%My Games/Skyrim/Saves/` | `<game>/port/save/Documents/My Games/Skyrim/Saves` | Mapped |
| RimWorld, Valheim (RimDroid, ValDroid) | | | The launchers sync Steam Cloud themselves |
| Slay the Spire (SlayTheAmethyst) | `%WinAppDataRoaming%SlayTheSpire/preferences` | the launcher's own | The launcher has its own Steam Cloud support |
| Hollow Knight (dualsouls) | `%WinAppDataLocalLow%Team Cherry/Hollow Knight/` | app folder | Mirror; import with the port's Save Files screen |
| Alabaster Dawn | `%WinAppDataLocal%Default/`, `Backups/` | a folder you pick | Mirror; pick `Steam Cloud/WinAppDataLocal` as the saves folder |
| Slay the Spire 2, Axiom Verge, Plants vs. Zombies, FTL | no root token, or a format the port doesn't read | app folder | Mirror only; their PortHub forks would need a save folder in shared storage |
| Fallout: New Vegas, Oxygen Not Included, R.E.P.O., Skyrim (androidborn) | PC layout | app folder | Mirror only |
| The other Steam recipes | none (no Steam Cloud, or only settings) | | Nothing to map |

**Credits**: each port page shows its developer, source and donation links from `assets/credits.json` (from
`FUNDING.yml` and READMEs; refresh with `python3 tools/update_credits.py` and review the diff).

**Recipe check**: `GITHUB_TOKEN=$(gh auth token) python3 tools/check_recipes.py` checks that every recipe's release
asset still exists. The `Recipe check` workflow is disabled and has no schedule.

## Build and release

Needs the Android SDK (platform 36) and JDK 17+ (Android Studio's JBR works). Tests: `./gradlew testDebugUnitTest`.

```
./gradlew assembleDebug                                  # debug build, arm64 + x86_64 (emulator)
./gradlew assembleRelease -Pporthub.deviceOnly=true      # arm64 release APK
```

Releases are signed with the same key as earlier builds so they install over them; keep using that key.

PortHub updates itself (`AppUpdater.kt`): on start it checks this repo's latest full release (at most every 6 hours,
switchable in Accounts) and offers to install it. For each release, raise `versionCode` and `versionName` in
`app/build.gradle.kts`, tag it `v<versionName>` and attach the APK with `arm64` in its name
(`PortHub-<version>-arm64.apk`). Drafts and pre-releases aren't offered.

| Path | What it does |
| --- | --- |
| `steam/`, `gog/`, `epic/` | Store sign-in, owned games, downloads |
| `ports/` | Catalog, recipes, offers, setup labels, credits, APK installer, file placement |
| `backup/` | Console backups: identification, ISO extraction, Switch conversion |
| `ui/` | Compose screens (library, game page, accounts) |
| `Actions.kt`, `StepOverlay.kt`, `CrashReports.kt`, `AppUpdater.kt` | Setup flow, floating step card, crash reports, PortHub updates |

## Notes

- Tested on a Retroid Pocket 5 (Steam, GOG). Epic is untested; many recipes are marked experimental.
- Sign-ins keep only the stores' tokens, encrypted with an Android Keystore key; passwords go to the stores' own
  pages (Steam's QR sign-in never sees yours). Signing out deletes the tokens and cookies.
- APKs download over HTTPS only; plain HTTP is allowed only for Steam's encrypted, checksummed depot chunks.
- Downloads run in a foreground service and stop cleanly at Android 15's daily limit; crash reports stay until you
  dismiss them.
- Android needs about 1 GB free to install apps; PortHub checks free space before copying.
- Not supported yet: encrypted Epic chunks, GOG pre-Galaxy builds.
- Needs "Install unknown apps" and "All files access"; the app links to both.
- Catalog data © OpenPortsGames contributors, CC BY 4.0. Console covers from libretro-thumbnails and the Nintendo
  eShop CDN (`cover`, `assets/console_covers.json`).
