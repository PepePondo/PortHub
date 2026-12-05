# Unity runner prototype

This prototype runs a **Linux build of a Unity 2017.4 Mono game** on Unity's own Android player. It has been tested with Enter the Gungeon (Steam, Unity 2017.4.27f1) on a Retroid Pocket 5.

**Status (2026-12-06):** the game plays: hub, levels, enemies, controller, pause menu and fog-of-war all work.
- **Sound:** none. Wwise is stubbed out, and an Android Wwise build would come from Audiokinetic's SDK, which PortHub can't redistribute.
- **Bullets:** clustered red bullets are sometimes invisible. Turning off dynamic batching made it rarer but didn't fix it.

Nothing here contains game files or Unity files. Both are supplied at build time, and `.gitignore` keeps them out.

## What you need

- **The game's Linux build**, from your own Steam library. Use the Steam console: `download_depot 311690 <linux depot>`, or switch the platform in Steam.
- **Unity 2017.4.27f1 Android Support**, the editor add-on from Unity's download archive. Extract it with 7-Zip; the folder this README calls `UNITY` is the one holding `Variations/`, `Apk/` and `Source/`.
- **Tools on the PC:** .NET 9 SDK, Python 3 with `UnityPy`, the Android SDK with Android Studio's JDK, and adb.

## Build steps

The examples use the Enter the Gungeon names.

1. **Lay out the game data** as the Android player expects it:
   ```
   python scripts/prepare.py <game>/EtG_Data UNITY apk-template/app/src/main/assets
   ```
   This copies the data and swaps in the Android builds of Unity's engine assemblies. It also adds Mono's `machine.config` and the player's built-in resources, and retargets the serialized files to Android.
   Then remove `assets/bin/Data/StreamingAssets` from the APK: bundles are read from storage instead (step 5).

2. **Patch the game's assemblies**:
   ```
   cd patcher && dotnet build -o out
   PATCH_STREAMING=/sdcard/Android/data/dev.porthub.unitytest/files/StreamingAssets \
     dotnet out/patcher.dll patch <game>/EtG_Data/Managed ../apk-template/app/src/main/assets/bin/Data/Managed \
     AkSoundEngine,CSteamworks,sdkencryptedappticket
   ```
   The patcher makes these changes:
   - **Native calls:** P/Invokes into the listed desktop-only libraries become managed stubs. Methods returning a Wwise `AKRESULT` return success.
   - **Command line:** `Environment.GetCommandLineArgs` and `CommandLine` return just the executable name.
   - **Bundles:** `Application.streamingAssetsPath` is pointed at storage. Async texture uploads can't read bundles from inside the APK.
   - **Gungeon audio wait:** the foyer loader waits for a Wwise callback that never comes, so audio setup now reports that it finished.
   - **Gungeon fog-of-war:** the fog texture is created as RGBA32 instead of ARGB32. This player's Vulkan path uploads ARGB32 with its channels shuffled, which made every level black.
   - **Type scanning:** `Assembly.GetTypes()` goes through a helper that skips types which can't load on Android, such as `IntroMovieClipPlayer`, which uses a desktop movie API. Without it, FullInspector fails and enemies have no AI.
   - **Resolutions:** `Screen.resolutions` falls back to the current resolution. It is empty on Android, which crashed the options and pause menu.
   - **Controller layouts:** InControl's Android layouts name the Xbox buttons "Menu" and "View". The patcher relabels them Start and Back, the names games bind.
   - **Diagnostics:** environment variables turn on extra changes for debugging: `PATCH_NO_OCCLUSION`, `PATCH_NO_STENCIL`, `PATCH_KEYLOG` (logs every key) and `PATCH_TRACE`.

3. **Edit the settings file** (`assets/bin/Data/globalgamemanagers`). These edits are made in place, because a full UnityPy re-save corrupts the file:
   ```
   python scripts/patch_playersettings.py ggm ggm defaultScreenOrientation=4 allowedAutorotateToPortrait=false allowedAutorotateToPortraitUpsideDown=false mobileMTRenderingBaked=true
   python scripts/patch_buildsettings.py ggm enableDynamicBatching=false
   ```

4. **Copy in the engine and patch it.** From `UNITY`, take the files below:

   | From `UNITY` | To `apk-template/app/` |
   |---|---|
   | `Variations/mono/Release/Libs/armeabi-v7a/{libmain,libmono}.so` | `src/main/jniLibs/armeabi-v7a/` |
   | `Variations/mono/Release/Classes/classes.jar` | `libs/unity-classes.jar` |
   | `Source/com/unity3d/player/UnityPlayerActivity.java` | `src/main/java/com/unity3d/player/` |
   | `Apk/res` | `src/main/res` |

   Then patch the engine itself straight into the APK project:
   ```
   python scripts/patch_libunity.py UNITY/Variations/mono/Release/Libs/armeabi-v7a/libunity.so apk-template/app/src/main/jniLibs/armeabi-v7a/libunity.so
   ```
   The script makes 13 one-instruction changes, each one explained in the script:
   - forces the Vulkan renderer;
   - forces threaded rendering;
   - accepts Linux build targets;
   - skips a texture-upload wait that never ends;
   - stops gamepad buttons from also arriving as keyboard keys.

   It refuses any other libunity build.

5. **Build, install and push the bundles:**
   ```
   cd apk-template && ./gradlew assembleDebug
   adb install -r app/build/outputs/apk/debug/app-debug.apk
   adb push <game>/EtG_Data/StreamingAssets/. /sdcard/Android/data/dev.porthub.unitytest/files/StreamingAssets/
   ```
   The APK contains your game files: never share or commit it.

## Analysis tools

- `inspect/`: a Mono.Cecil inspector. It can list a type's members, dump a method's IL, find names, references and string literals, list assembly references, and print enum values.
- `scripts/survey.py`: summarises a game's serialized files, including object types, shader platforms and texture formats.
- `scripts/elfsym.py`, `unitydis.py`, `blxref.py`, `xref.py`, `vtcall.py`, `find_global.py`: symbol lookup, disassembly (Capstone) and cross-references for `libunity.so`, using the matching `libunity.sym.so` from `Variations/mono/Release/Symbols`.
