# Local import and file verification (V7 addendum)

The plan is `PortHub_V7_Addendum_Local_Import_and_Game_File_Verification.md` (milestones LF0 to LF6). Since 2026-12-22 it's part of V8.1, as Forge Vault: see `v8-progress.md` for the order and for the rules that changed.

## LF0: audit (started 2026-12-18, not finished)

A first pass over what already exists and where it lives. The remaining LF0 work is to read each part closely and to record its tests.

| Addendum part | What exists now | Where |
|---|---|---|
| Local import (`LocalImportAdapter`) | Backup folders the player picks with Android's folder picker. It finds console ROMs and PC game folders by kind. There is no ZIP import of PC games yet. | `backup/Backups.kt`, `MainActivity.kt` (picker), `store/Store.kt` (`Store.BACKUP`) |
| Build identity (`BuildRequest`, `AcquiredBuild`) | `BuildRequest` is the build a recipe needs. `StoreBuild` and `BuildRecord` describe what a store served and for whom, written only when every file is there. | `builds/BuildModels.kt` |
| Shared verifier (`GameFileVerifier`) | `BuildCheck` covers build mismatch, damaged files (store hashes), stale and left-over files, platform and Unity version, and variant matching. It's used for store downloads only, not for backups. | `builds/BuildCheck.kt` |
| Store file lists | Steam: the depot manifest's SHA-1 for each file (`SteamBuilds`, `intactSteamDownload`). GOG and Epic: their own manifests, and an Epic list that fails its checksum is refused. | `steam/SteamBuilds.kt`, `gog/GogClient.kt`, `epic/EpicManifest.kt` |
| Required files | Each recipe's `data.requiredFiles` and include patterns, checked before placing files. | `ports/DataPlacer.kt`, `ports/Recipe.kt` |
| Trusted hashes for a runner | Hades only: PortHub signs a SHA-256 list into the runner, which checks every file on import. | `ports/HadesSetup.kt`, `tools/hades-runner/installer/GameFiles.java` |
| Archive safety | Path checks exist in several places that unpack archives (GOG installers, cabinets, drivers, APKs). There is no single shared extractor with the addendum's limits. | `gog/GogInstaller.kt`, `ports/Cabinet.kt`, `device/DriverPackage.kt` |
| Tests | `BuildTest`, `DataPlacerTest`, `GogInstallerTest`, `SteamDownloadsTest`, `HadesPlanTest`. No tests for backups. | `app/src/test` |

### Gaps seen so far
- No registry of trusted builds. Hashes come only from the store that served the files, so a local copy can't be checked against anything yet.
- `BuildCheck` isn't run on backups, and a backup has no `BuildRecord`.
- No ZIP import or shared safe extractor for PC game files.
- No result screen with the addendum's states (verified, limited, incomplete, unsupported, unknown, unsafe).

## Next
Finish LF0: read `Backups.kt` and the picker flow in full, list what each store adapter records, and note which recipes could take a local folder. This is part of V8.1's Gate 0. LF1 (one inventory and verifier result for store and local files) belongs to Gate 1.
