# Dishonored

This adapter uses the [v0.1.13 lazy Android release](https://github.com/karasuchan89/dishonored-android/releases/tag/v0.1.13), which runs the player's Windows DX9 files through x86 translation on the device and DXVK. The other build of that release has the game's code already translated inside: never use it. PortHub checks the APK's digest before adding the adapter. The engine, its resources and its two DEX files come from the release at setup time. The stubs only describe its importer to the compiler. The adapter is classes3.dex.

## Setup

The build is in PortHub's `ports/OwnApp.kt`, shared with Furi. The app gets `source.txt` (where the game is, its size, the name of its folder) and `files.txt` (every file, when PortHub has the download).

1. On the first start ImportActivity copies the game. It reads PortHub's download file by file, or the player's ZIP. PortHub gives read access when it opens the app; the app asks for no file access and has no network permission.
2. Large files go to the app's folder on the volume with the most space, small ones to private storage, where the engine looks for files in one tree of links. An import that was cut off goes on where it was.
3. The folder's name comes from the file list, so setting the same game up again keeps the copy. A copy of other files is deleted before the new one is made.
4. PortHub is told when the copy is complete, and can then delete its download.

The adapter turns on the engine's single core mode: both others crashed in the rendering thread on an AYN Thor.

Android's own driver on the Adreno 740 breaks the picture. PortHub warns about it and builds in the driver the player chose for all games in Settings, if any. Nothing is downloaded for it.

Saves are in the game's app. Removing the app may remove them. There is no cloud sync.

## Retesting

Check a first start from a Steam download and from a ZIP, controls, sound, a save and a cold start, and setting up again without a second copy. Keep game files, logs and APKs out of Git.
