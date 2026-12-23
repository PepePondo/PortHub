# Godot runner (trial)

Runs the PC version of a Godot game on Godot's own Android player, from the player's unchanged game file. It's a test app: PortHub doesn't build or offer it yet.

- **Player:** `org.godotengine:godot` from Maven Central (MIT), the same version the game was made with. `tools/godot_check.py` reads that version.
- **Game:** the `.pck`, or the `.exe` with the pack inside, goes in `Android/data/dev.porthub.godot.test/files/game` on internal storage. Godot 4.1 couldn't open it in the
  app's folder on an SD card.
- **`override.cfg` next to it** (see `override.example.cfg`): Godot reads it over the game's own settings.
  - `_custom_features="s3tc,bptc"` makes it take the PC's textures. Godot unpacks them if the graphics chip can't use them, which costs memory.
  - `Steam` is a stand-in for GodotSteam that always answers that Steam isn't there. It has the names Buckshot Roulette uses; other games will need more.
  - `PortHubMobile` keeps shadows to the few lights nearest to the camera (`[porthub]` `shadow_lights=4`), and hides what a game hides with `transparency`, which the
    mobile renderer ignores.
- **Touch:** a finger points for 80 ms before it presses, because desktop games expect the pointer to be there already.
- **Saves** are in the app's private storage for now.

Build, from the repository: `./gradlew -p tools/godot-runner :app:assembleDebug -Pgodot=4.1.1`. It needs `sdk.dir` in `tools/godot-runner/local.properties` or `ANDROID_HOME`.
Start options for `adb shell am start`: `--ei height 720` draws at that height, `--es args "--rendering-method forward_plus"` passes on Godot's own options.
