# Skyrim Special Edition (SE64): progress

Upstream: [zwaetschge/skyrim-se64-android](https://github.com/zwaetschge/skyrim-se64-android). Started 2026-12-17.

**On hold since 2026-12-17:** SE64 only accepts the GOG copy of the game, and the maintainer doesn't have one to test with.

PortHub doesn't list SE64 yet. The source and APK audit is done; nothing has been installed, built or played.

| Milestone | State |
|---|---|
| SE0 Source, APK and licence audit | Done 2026-12-17, with open points below |
| SE1 Build the runtime without game files | Not started |
| SE2 Exact GOG build | Identified from GOG's public file lists; not downloaded |
| SE3 Play it on a device by hand | On hold: no GOG copy to test with |
| SE4 to SE14 | Not started |

## What was checked

- Source commit `27098360c14fd6b5047c12e0994192c3c957ad63` (2026-12-12). PortHub at the time: `claude/v7` after pull request 14.
- Release `v0.2.7-lazy`, `skyrim-se64-android-lazy.apk`, 72,669,385 bytes, SHA-256
  `905cc680147a7d91f9cd499bc84803cd9dae6472290bf90a019a867a7684b015`, the same as GitHub's published digest.
- Project: created 2026-11-24, 31 stars, 14 forks, MIT, 70 commits.

## APK findings

- No Windows executables, x86-64 code, Bethesda archives or plugins were found in any file of the APK. The one plugin,
  `SE64Coop.esp`, is written by the project's own script.
- No function symbols with Skyrim addresses, so no ahead-of-time translation of the game was found. The two largest libraries are
  DXVK with its debug information. This was a scan, not a comparison against `SkyrimSE.exe`: we have no copy to compare with.
- Signed with a certificate named "Android Debug", SHA-256 `65a05d989cb07769f0c202f6629ec3bb1fdff9311eb507917531417e8fd19a70`. The
  project's release check pins the same certificate. An early v0.2.1 upload used another key (upstream issue 27).
- The app is debuggable, so anyone with adb access can read its private files, saves included.
- Permissions: internet and network state (co-op), microphone (co-op voice; the manifest says it's only asked for when enabled),
  vibration, foreground service. No shared-storage permission in the manifest, although the README mentions "All files access".

## Source findings

- The x86-64 code is translated on the device with Cranelift 0.138 and kept in the app's `files/jit-cache`.
- 41 "hot kernels" (the project's count) are hand-written C versions of functions, some from `SkyrimSE.exe` and some from
  `d3dx9_42.dll`. The comments describe the original functions down to their addresses and registers, so they were written from
  disassembly. They contain no copied bytes, and each only switches on if the user's file matches its hash. "Clean room" is the
  project's wording; this isn't a clean room in the usual sense. **Open: whether PortHub is comfortable pointing to it.**
- `scripts/audit-clean-tree.py` only checks file extensions and private paths. It wouldn't notice game code pasted into a source file.
- The app icon is a redraw of Skyrim's dragon emblem (upstream issue 42).

## Licences

| Part | Licence | Note |
|---|---|---|
| SE64 | MIT | Covers the project's own work only |
| Cranelift | Apache-2.0 with LLVM exception | Not named in upstream's notices |
| libadrenotools | BSD-2-Clause | Not named in upstream's notices |
| DXVK, SDL2 | zlib | DXVK is taken from ttom795/Skyrim_Android's source, not its APKs |
| FFmpeg subset | LGPL-2.1-or-later | Linked statically, so its relinking terms matter to anyone who redistributes the APK |
| Key table in `engine/input` | Unclear | Copied from ttom795/Skyrim_Android, whose licence only opens files marked as open source |

PortHub would link to upstream's own release and not host it.

## Supported game

GOG product 1711230643. GOG's current public build (57252778576965358, 2024-01-26) has the file SE64 asks for:

- `SkyrimSE.exe`, 36,958,208 bytes, SHA-256 `9b0fc7880c4b12d436bfb59bcae64868f176dbc04010adbd9bc2ecb64bc8ed3f`.
- The build before it (57223024453057859) has a different `SkyrimSE.exe` and won't work.
- Steam's 1.6.1170 is refused by the app. Steam's older 1.5.97 is an open upstream request (issue 43).
- Checked 2026-12-17, from the source: a Steam copy can't stand in. The app compares the program's SHA-256 before doing anything and again after
  unpacking it. Behind that check, the engine code refers to over 1,000 fixed addresses in the GOG program, so removing the check wouldn't be
  enough. Upstream says the same about 1.5.97. Steam's data files can only be used for the Anniversary add-ons.
- The app also reads `Skyrim.ccc`, `Skyrim_Default.ini`, and the 64-bit `d3dx9_42.dll` and `X3DAudio1_7.dll` from DirectX. GOG lists DirectX
  as a separate dependency, so PortHub has to fetch it.

## Storage

- All nine voice languages: 29.8 GB. English only: about 16 GB. The Anniversary upgrade adds 4.7 GB.
- The app copies the game into its own folder, `Android/obb/com.plum.se64/run`, on internal storage. It has no SD card option. Files
  downloaded to the card first still need the internal space.
- Saves are in the app's private folder, `files/profiles/<profile>/Documents/My Games/Skyrim Special Edition GOG/Saves`. Uninstalling the app can
  remove them.

## Reported by others, not checked by us

- Retroid Pocket Nova (Snapdragon 8 Gen 2, 8 GB): plays at 22 to 36 fps with 44 mods, with 1 to 2 second freezes (upstream issues 29, 31).
- Crash after leaving Helgen (40), AddItemMenu crash on Android 13 (37), doesn't run on MediaTek phones (39).

## Next

1. Get a GOG copy to test with, or wait for upstream to support a Steam version (issue 43 asks for 1.5.97).
2. Make room on the device's internal storage.
3. Build the runtime without game files and compare it with the release (needs Docker, or one manual GitHub Actions run).
4. Play it by hand: menu, Helgen, Riverwood, save, restart. Only then write a recipe.
