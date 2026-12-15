# V7 progress record

Tracks work on the PortHub Consolidated Development Handoff V7. Each phase ends with a checkpoint here: what changed,
what was tested and how, what is blocked, and which phase comes next. "Implemented" and "verified on a device" are
recorded separately.

| Phase | State |
|---|---|
| 0 Baseline and safety contract | Done 2026-12-15 |
| 1 GOG authentication | Done 2026-12-15; GOG sign-in confirmed on the Retroid |
| 2 Source and build contract | Not started |
| 3 Device compatibility | Not started |
| 4 Setup orchestration and bridge | Not started |
| 5 Pilots and Silksong | Not started. Silksong is on hold: no Steam or GOG copy |
| 6 Manual Steam Cloud | Not started |
| 7 Settings, drivers, mods and touch | Not started |
| 8 Recipe migration | Not started |
| 9 Supporter Preview | Not started |

## Phase 0: baseline (2026-12-15)

- **Base commit:** `01839b7` (`origin/main`, PortHub 0.3.13, versionCode 43). **Branch:** `claude/v7`.
- **App code changed:** none.

### Build and signing

- Android Gradle Plugin 8.13.0, Kotlin 2.2.21, Gradle 8.13, Java 17 target, minSdk 26, targetSdk and compileSdk 36.
- The `release` build type signs with the debug key of the computer that builds it. Updates install only over an app
  signed with the same key, so losing that key would strand every installed copy. Phase 9 plans a release key and its
  migration; until then, releases must come from the same computer.
- The baseline build and the 0.3.13 release build have the same signer, so it can update installed copies.
- Release builds need `-Pporthub.hadesAssets=<folder>` with the generated Hades I runner and recipe. Without it the build
  succeeds but leaves Hades I out; that was the only difference in file names between the two builds. The folder isn't in the
  repository (0.3.13 used `B:/Work/darkwood-port/hadesassets`).

### Recipe schema

- `recipes.json` has 134 recipes: 17 verified, 17 unavailable, 15 with a save location. `extra_ports.json` lists 440 more ports.
- V7's appendices cover every live ID except `darkwood-unity`, which was added in 0.3.13. Hades comes from the
  optional runner assets, and Silksong is only proposed.

### Where V7's findings stand in this code

- **Downloads** (`Actions.kt`, `doDownload`): Steam passes the system, branch, depots and file filters. GOG and Epic take only the
  game and a folder.
- **Download state** (`GameFiles` in `Store.kt`): keyed by store and game ID, with a done flag and a branch. The account, platform
  and manifest aren't recorded.
- **Matching** (`RecipeRepository.forGame`): Steam by app ID, GOG and Epic by title.
- **Automatic cloud import:** only Hades does it, on first install (`Actions.kt`). Phase 6 removes it. Every other game downloads
  saves only from the cloud menu, and nothing is uploaded.
- **GOG sign-in** (`AccountsScreen.kt`, `StoreLoginScreen`): `removeAllCookies(null)` doesn't wait for the cookies to be cleared, so
  the page can load first. Page errors, timeouts and WebView crashes aren't handled, and only Epic has a browser fallback.
  This is a likely cause of the blank page, not a confirmed one.

### Safety contract

- Saves, settings and downloads must survive every phase. Old `done_` and `branch_` records are re-checked when migrated, not trusted.
- No sync on launch, exit, resume, timer or update.
- No game files, Unity, FMOD or Wwise files, or compiled game output in the repository or releases.
- Nothing is pushed or released without the maintainer's approval and a device test.

### Added to V7 by the maintainer

- Phase 7: grid images must fit their cards. Cover view crops 2:3 box art to a square, and the wide cards crop art that
  isn't Steam-header shaped. Covers `LibraryScreen.kt` and `Explore.kt`.
- Phase 6: downloaded cloud saves must reach the folder the game reads, with no rebuild. Seen with Megabonk.
- With Phase 1, at the maintainer's request: the Android 10 startup crash (issue 5).

### Test devices

| Device | Android | WebView | PortHub | Free space |
|---|---|---|---|---|
| Retroid Pocket 5 | 13 | 109.0.5414.123 | 0.3.13 | 26 GB |
| AYN Thor | 13 | 109.0.5414.123 | 0.3.12 | 10 GB |

Both have the same old WebView, so neither covers a current one.

### Baseline checks (run 2026-12-15)

| Check | Result |
|---|---|
| `gradlew testDebugUnitTest` | 100 tests, all pass |
| `gradlew assembleRelease -Pporthub.deviceOnly=true` | Builds |
| `gradlew lintDebug` | **Fails:** 7 errors, 97 warnings in the app |
| `tools/check_recipes.py`, signed in to GitHub | 108 pass, 9 false failures; after the fix below, 108 pass and 26 are skipped |

- **Lint, Android 10 and older:** `isExternalStorageManager()` needs Android 11. It's called in `AccountsScreen.kt`, `Backups.kt` and
  `DataPlacer.kt`, and is the cause of issue 5. A fix exists, tested on Android 10 and 16 emulators, but isn't committed here.
- **Lint, Android 8:** four errors in `ApkInstaller.kt` line 220, where signature checks use Android 9 calls. Not fixed.
- The recipe check needs `GITHUB_TOKEN`; without it, GitHub's hourly limit fails about half the recipes.

### Changed

- `tools/check_recipes.py`: games PortHub builds on the device have no release to look up, so they're skipped instead of failing.
- `docs/v7-progress.md`: this record.

### Not tested

- The baseline APK was built but not installed or run on a device.
- No store sign-in, download or Set up was run for this phase.

### Blockers

- C: on the build computer is nearly full (254 MB free at the start, 9.5 GB after closing idle emulators and Gradle).
- Silksong needs a Steam or GOG copy.

### Rollback

Nothing to migrate. Reverting the two files above undoes this phase.

### Next

Phase 1, GOG authentication. It needs the maintainer to sign in to GOG on a device, and a device or emulator with a
current WebView to compare with version 109.

## Phase 1: GOG authentication (2026-12-15)

Branch `claude/v7`, on top of `01839b7`.

### What caused the blank page

- **Reproduced:** GOG keeps its form hidden until Cloudflare's security check (`challenges.cloudflare.com`) has loaded. With that
  server unreachable, 0.3.13 showed an empty page and nothing else. An ad-blocking DNS, VPN or filtered network can do this.
- **Reproduced:** with WebView 74 (Android 10 emulator), GOG's security check can't run, so the page can't finish signing in. Epic's page stays
  empty and was drawn over the browser steps.
- **Reproduced:** offline, 0.3.13 showed the WebView's raw error page with no way to retry.
- **Not reproduced:** the old-cookie blank page noted in the code, and a form collapsed to 0 px. The fixes for both are kept.
- It isn't known which of these any particular user ran into.

### Changed

- `ui/StoreLoginScreen.kt` (new, moved out of `AccountsScreen.kt`): progress bar, 30 s timeout, messages for network, server, certificate and
  page-process failures, Try again, Start fresh, and browser steps for GOG. It names a missing security check and doesn't try to get around it.
- Cookies are no longer cleared on every GOG sign-in. Start fresh clears them and waits for that before loading. A form that stays blank gets one
  fresh start by itself.
- `store/LoginPages.kt` (new): exact HTTPS host and path checks for GOG's final address. Logs hold page hosts only.
- `GogClient.kt`, `EpicClient.kt`: signing in no longer waits for the library. A library that can't be read shows on the Accounts screen with
  Try again, and a GOG game whose details can't be read keeps its earlier entry. GOG's raw token answer is no longer put in error messages.
- `ports/FileAccess.kt` (new) and its callers, and the manifest: the Android 10 startup crash fix.
- `MainActivity.kt`: debug builds open a sign-in page with `--es porthub_login GOG`.

### Tested

| Check | Result |
|---|---|
| Unit tests | 107 pass, 7 of them new |
| Lint | The 3 Android 10 errors are gone. 4 older Android 8 errors remain in `ApkInstaller.kt` |
| Release build with the Hades I runner | Builds; installed over 0.3.13 on the Retroid, which kept its accounts and read 108 GOG games |
| Android 16 emulator, WebView 133 | GOG and Epic pages open. Offline, blocked check (slow and refused) and a killed page process each show the right message. Try again works after offline |
| Android 16 emulator, 1280x640 | The GOG form opens |
| Android 10 emulator, WebView 74 | First launch works. GOG and Epic explain the old WebView and show the browser steps |
| Retroid, WebView 109 | The maintainer signed out of GOG and back in with the new build: works |

### Not tested

- Finishing an Epic sign-in with the new code. For GOG: each of 2FA, Google/Steam/Discord/Xbox sign-in and an expired code; the maintainer's
  test didn't say which way they signed in.
- The GOG browser steps with a real address. Whether GOG's final page leaves the address in the browser is from other tools' use of it.
- Certificate errors, HTTP 5xx answers, Steam sign-in, sign-out, and the AYN Thor.
- OAuth `state` and PKCE aren't used: whether GOG supports them for this client isn't known.

### Rollback

No stored data changed format. Going back to 0.3.13 needs no migration.

### Next

Phase 2, source and build contract.
