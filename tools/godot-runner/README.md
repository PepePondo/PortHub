# Godot runner

Runs the PC version of a Godot game on Godot's own Android player, from the player's unchanged game file. Set up downloads the game, puts its
pack in `PortHub/<game>/Game` (on the SD card if the download was there), and builds a small app for it on the device (`GodotBuilder`).

- **`template/`** is that app without a game: Godot's Java side from Maven Central (MIT) and PortHub's helpers. The Java side and the engine have to be
  the same version, and the game has to be made with that version or another patch release of it (4.4.x), so each needs its own template. So far: 4.1.1, 4.4.1 and 4.6.3.
- **The engine** (`libgodot_android.so`, about 20 MB) isn't in PortHub. The device downloads it from Maven Central and checks its SHA-256 (`GodotSpec.engine`).
- **`override.cfg`**, which PortHub writes next to the pack, is read by Godot over the game's own settings.
  - `_custom_features="s3tc,bptc"` makes it take the PC's textures. Godot unpacks them if the graphics chip can't use them, which costs memory.
  - `steam.gd` is a stand-in for GodotSteam that answers that Steam isn't there, except for games that need it (below). It has the names the games so far use; others will need more.
  - `boot.gd` runs first and puts the stand-in ahead of the game's own autoloads, because some use Steam while they're being made.
  - `mobile.gd` keeps shadows to the few lights nearest to the camera, with fewer on slower graphics chips. It also hides what a game hides with
    `transparency`, which the mobile renderer ignores. And it corrects Godot's entries for Xbox controllers, whose released triggers otherwise read -1, which
    many games take for held down. The Retroid's own controller is one of those. (Found by [monomoon-android-unofficial](https://github.com/clankerlicious/monomoon-android-unofficial); checked in Godot's source for 4.1 and 4.6.)
- **From 4.6 on** Godot takes no pack from outside the app, and no script to run first. There the app holds the few small files Godot starts with (the game's settings, class list and
  uid list, copied on the device), and `mount.gd` opens the pack before the game's own autoloads. The errors about translations and the cursor in the log come before that; `mount.gd` loads them afterwards.
- **Which files Godot may open:** only those below the folders its activity names, so `GameActivity` names the game's folder and `PortHub/<game>/Saves` (`user://`).
- **Touch:** the first finger is the mouse. It points for 80 ms before it presses, because desktop games expect the pointer to be there already. Back is Escape.

## Games that need Steam

Some games close when Steam isn't running. PortHub doesn't change or skip that check. With `"needsSteam": true` in the recipe it answers it with the truth:

1. When the player presses Play, PortHub, which is signed in to the player's own Steam account, asks Steam whether the account may use this game (`SteamManager.confirmedOwned`).
2. It passes the yes or no to the game's app over the bridge (`PortBridge.steam`, `SteamAnswer`). The app takes it only from the PortHub that built it, and only for its own game.
3. With a yes, `steam.gd` says Steam is there, for that game only. With a no, or signed out, the app doesn't start the game and says why.

A yes holds for 30 days without asking again, so the game also starts offline and from the home screen. There's no name, achievement or anything online, and `steam.gd` never makes those up.
Never set this for a game with real copy protection, and never answer yes without having asked Steam.

## Adding a game

1. `python tools/godot_check.py <game folder>` says which Godot version it was made with, and whether it's encrypted or has native add-ons. PortHub never decrypts a pack.
   Native add-ons are Windows or Linux programs: without a stand-in the game can't use them.
2. A new Godot version needs a template: add it to the lists in `template/build.gradle.kts` and `app/build.gradle.kts`, and put the SHA-256 of both files in `jni/arm64-v8a` in the recipe.
3. Look for `restartAppIfNecessary`, or a game that closes itself right after starting: it needs Steam (above).
4. Add a recipe with a `godot` section. `GodotPackTest` checks that its template is there.
