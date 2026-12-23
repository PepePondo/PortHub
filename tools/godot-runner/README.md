# Godot runner

Runs the PC version of a Godot game on Godot's own Android player, from the player's unchanged game file. Set up downloads the game, puts its
pack in `PortHub/<game>/Game` (on the SD card if the download was there), and builds a small app for it on the device (`GodotBuilder`).

- **`template/`** is that app without a game: Godot's Java side from Maven Central (MIT) and PortHub's helpers. The Java side and the engine have to be
  the same version, and the game has to be made with that version or another patch release of it (4.4.x), so each needs its own template. So far: 4.1.1 and 4.4.1.
- **The engine** (`libgodot_android.so`, about 20 MB) isn't in PortHub. The device downloads it from Maven Central and checks its SHA-256 (`GodotSpec.engine`).
- **`override.cfg`**, which PortHub writes next to the pack, is read by Godot over the game's own settings.
  - `_custom_features="s3tc,bptc"` makes it take the PC's textures. Godot unpacks them if the graphics chip can't use them, which costs memory.
  - `steam.gd` is a stand-in for GodotSteam that always answers that Steam isn't there. It has the names Buckshot Roulette uses; other games will need more.
  - `boot.gd` runs first and puts the stand-in ahead of the game's own autoloads, because some use Steam while they're being made.
  - `mobile.gd` keeps shadows to the few lights nearest to the camera, with fewer on slower graphics chips. It also hides what a game hides with
    `transparency`, which the mobile renderer ignores.
- **Which files Godot may open:** only those below the folders its activity names, so `GameActivity` names the game's folder and `PortHub/<game>/Saves` (`user://`).
- **Touch:** the first finger is the mouse. It points for 80 ms before it presses, because desktop games expect the pointer to be there already. Back is Escape.

## Adding a game

1. `python tools/godot_check.py <game folder>` says which Godot version it was made with, and whether it's encrypted or has native add-ons. PortHub never decrypts a pack.
   Native add-ons are Windows or Linux programs: without a stand-in the game can't use them.
2. A new Godot version needs a template: add it to the lists in `template/build.gradle.kts` and `app/build.gradle.kts`, and put the SHA-256 of both files in `jni/arm64-v8a` in the recipe.
3. Add a recipe with a `godot` section. `GodotPackTest` checks that its template is there.
