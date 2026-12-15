# The port bridge

A port can answer a few questions from PortHub through a content provider in its own app. It's optional: PortHub treats a
port without one as "unknown" and never blocks Play because of it.

PortHub's side is `ports/PortBridge.kt`. The working example is the Unity runner's
`tools/unity-runner/template/java/dev/porthub/unityrunner/BridgeProvider.java`.

## Protocol 1

Provider authority: `<package>.porthub`, exported. Calls go through `ContentResolver.call`.

| Method | Returns |
|---|---|
| `capabilities` | `protocol` (int, 1), `methods` (string array, for example `["status", "running"]`). List `running` only if the answer comes from Android itself. |
| `status` | `running`: the game is open now. `storage`: it can read Internal storage. `ran`: it has stayed on screen for a minute at least once. |
| `configure` | Optional; list it together with `settings` (string array of names) in `capabilities`. Keeps the numbers given as extras for the game's next start, 0 for any name left out, and returns what it kept. The Unity runner has `height` and `fps`. |

Leave a key out if the port can't tell; PortHub reads that as unknown. Throw for a method you don't have. PortHub gives
the two calls 5 seconds together.

PortHub uses `running` to refuse a setup or rebuild while the game is open, and shows the others on the game page. It
never starts anything because of an answer. The saves panel stays greyed out while `running` is true. A `false` from a port that
doesn't list `running` counts as unknown, because the first version of the Unity runner's bridge always said false; PortHub then
asks the player to confirm that the game is closed.

## Who may call

- PortHub only calls an app signed with the certificate it expects, and only if that app owns the authority.
- The port checks `getCallingPackage()` and that app's certificate against `host` and `hostCert` (SHA-256, lower-case hex)
  in its `assets/porthub.properties`. PortHub writes both when it builds the app.
- Run the provider in its own process (`android:process`), so a question doesn't load the game.
- Don't offer a method that runs commands, returns file paths or hands out store sign-ins.

## Saves

Saves aren't part of protocol 1. Games built by the Unity runner keep them in Internal storage/PortHub/<game>/Saves, which
PortHub reads directly. Hades keeps them private and has its own provider, `<package>.saves`
(`tools/hades-runner/SaveProvider.java`): it accepts only `Profile1.sav` to `Profile4.sav`, gets read-only files to import and
separate write-only files to export to, and refuses while the game is open.

## Testing

adb's shell has no package name there, so it's always refused. Install the app and its test APK
(`gradlew assembleDebug assembleDebugAndroidTest`), then:

    adb shell am instrument -w -e pkg <package> dev.porthub.test/dev.porthub.BridgeCheck
