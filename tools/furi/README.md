# Furi

PortHub supports the Windows Steam base game, build 8943087 (1.7.224s).
The target is ARM64 Android 10 or later with 4 KB pages, GLES 3 and ASTC.
Allow room for 2.5 GB of source data and about 1.5 GB of conversion output.
Onnamusha DLC is unsupported.

## Setup

Gradle builds a small Android template. The stubs module provides compile-time
declarations for [MAK340's launcher](https://github.com/MAK340/furi-port).
The template contains PortHub's activity and resources. It contains no game files or engine.

1. PortHub gets the Windows files from the player's selected source.
2. It downloads [MAK340 v0.1.2](https://github.com/MAK340/furi-port/releases/tag/v0.1.2)
   and verifies the APK digest. The SHA-256 of the sorted list of file digests
   and paths pins the supported Windows build.
3. On the device, PortHub combines the original engine and converter with the
   template's manifest, resources and second DEX, embeds the inventory, and
   signs the result. The game has its own package, dev.porthub.furi, so the
   original launcher and its saves are independent.
4. After Android confirms installation, PortHub checks the package signature
   before granting temporary read access to the selected ZIP or staged Furi
   directory. The launcher verifies each imported file before starting conversion.
   No all-files or network permission is requested by the game.

## Retesting

Use the regular PortHub build, or `./gradlew :app:assembleDebug -Pporthub.thorQa=true`
for the separate dev.porthub.thorqa app. Check a fresh local ZIP import and a
Steam download independently. Confirm first launch, rendering, controls, and
cold save reload. Preserve saves before uninstalling.

Before updating the runtime, check the launcher's API, ready screen, manifest,
Unity resource names, DEX layout and native library packaging. Check both the
APK and the inventory digests. Upstream's license is included in LICENSE-MAK340.
