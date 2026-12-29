# Raft Recomp QA

Only the isolated PortHub debug build with `-Pporthub.thorQa=true` enables this recipe. The regular catalog keeps the distribution review hold. [Raft Recomp v0.1.0](https://github.com/arieco57/raft-recomp/releases/tag/v0.1.0) includes compiled game code. No APK, converted code, or Steam files are checked in. The stubs supply Java signatures at compile time only.

Use an owned copy of Raft for Windows (Steam 648800, build 22312909). PortHub checks the game assembly before fetching the pinned upstream release and checks the runtime SHA-256 before packaging. It keeps the upstream converter, engine and assembly check. PortHub adds its launcher and a manifest for a separate local app, `dev.porthub.raft`, and signs the result on device. The Android manifest grants no network or broad storage permissions.

The launcher receives a temporary read grant for the selected ZIP or a ZIP made by PortHub. Its URI must match the signed source descriptor. Keep the source available until first launch completes. The adapter stages the files in an app-specific directory on internal storage or SD, starts the upstream conversion service and opens the game automatically. The converter stores its output and log in the app's primary external files directory. Only disposable staging files are removed. A successful cold start uses the upstream installation marker.

Allow 7.3 GiB of temporary space plus 5 GiB internally, with extra space for downloads and a generated ZIP when using a folder or store. Use single player with **Nobody can join**. Multiplayer is unsupported.
