# Recipe migration (V7 phase 8)

One row per recipe. **Plan** is the class in V7's appendix C: RETAIN keeps the route and checks it, ADAPTER adds a way to choose or
import the game, IMPORT automates the port's own importer, UPSTREAM waits on the port, MANUAL and BLOCKED stay as they are.
**Set up** is the label the app gives today. "Verified" means the app's Verified badge, so played from a real Set up.
A change here counts as done only after its device test.

## Changed so far

| Recipe | Change | Evidence | Still to test or do |
|---|---|---|---|
| `rakuen-mkxp` | New: Rakuen on our build of mkxp-z, the first RPG Maker XP game. 1-Click | Retroid 2026-12-25 with player `porthub-2`: Set up from Steam (Steam sent the file list on the 8th try), starts from Play, first room, a save that loads after a restart, 40 fps | Sound by ear, anything past the first room, downloading saves from Steam, other devices. `porthub-3` (2026-12-25) asks for file access when a device hides the files; updated over `porthub-2`, the save still loads |
| `batman-arkham-city` | New: Plastiquewind's port, linked and installed unchanged. Semi-auto, because the port only takes its folder from its own picker. Only `BmGame` and `Engine` are downloaded. A warning on devices without an Adreno chip | Retroid 2026-12-25: Set up from Steam (17 GB to the SD card), file access, folder chosen, first fight won by controller at 54 to 60 fps with sound going out, story up to the first autosave, which loads after a restart | Play further into the open city; the Thor; GOG and Epic copies aren't offered. Saves stay in the port's app folder, out of PortHub's reach. For the legal review: its APK holds code and pictures made from the game, and it tells the game that Steam says yes |
| `mewgenics-mewdroid-duo` | New: MewDroid Duo, linked and installed unchanged. 1-Click: the port reads the game from its own folder | Retroid 2026-12-25: Set up from Steam (5 GB, internal storage), starts from Play, 30 fps | A whole fight, the second screen on the Thor. The port has 8 stars; added at the maintainer's request |
| `daggerfall-unity-android` | New: Daggerfall Unity's Android build. Semi-auto, because the port imports a ZIP through its own picker. Only `ARENA2` is downloaded | Retroid 2026-12-25: Set up from Steam (176 MB), import, character, first dungeon at 30 fps, touch controls, a save that loads after a restart. By default a controller only walks and moves the menu pointer: the port expects Windows' numbering for the right stick. With the buttons assigned, camera, attack and menu work | Long sessions; the 32-bit build with mods |
| `batman-arkham-asylum` | New: Plastiquewind's port, the same route as Arkham City | Retroid 2026-12-25: Set up from Steam (8 GB to the SD card), file access, folder chosen, the whole walk to the first fight, and the fight, by controller at 50 to 60 fps, scenes at 30, autosaves, and one that loads after a restart. It froze once (all threads waiting) while another game was downloading; 18 minutes on a quiet device had no freeze | Beyond the first fights; the Thor. For the legal review: as Arkham City |
| `batman-arkham-origins` | New: Plastiquewind's port, the same route as Arkham City. Only the single-player `BmGame` and `Engine` folders are downloaded | Retroid 2026-12-25: Set up from Steam (19.6 GB to the SD card), file access, folder chosen, the walk through Blackgate to the first fight, and the fight, by controller at mostly 53 to 60 fps (41 to 50 in thick smoke), and the autosave, which loads after a restart. No crash or audio error in the port's log | Beyond the first fight; the Thor. For the legal review: as Arkham City |
| `solar-2-ral` | **Not in the game list yet: left out of 0.5.2 until launcher build 21 is published.** New: Solar 2's Windows version on our launcher. PortHub passes on what Steam says about the player's own account. Needs launcher build 21; with an older one it's a demo | Retroid 2026-12-25, with that launcher code as a separate test app: Set up from Steam, full game at 60 fps full screen, controller, save, quit, restart, Steam Cloud download with the PC save's star system in the game. Steam's no and a yes from another app: demo | The published build 21, touch in play, sound, missions, the 30 days without internet. Upload stays off |
| `terraria-tmodloader` | New: Terraria's Linux version with tModLoader's newest stable release, on our launcher (`porthub-19`). PortHub asks Steam before each start. Its download goes to internal storage: 16,000 small files | Retroid 2026-12-25: Set up from Steam (10 minutes), starts at 60 fps, world, save and restart (with the same launcher code before its release), menus by controller and by touch. Mods page: a ZIP with four versions (newest taken), a `.tmod`, single switch, all off, back on; the mod that was on loaded, the other didn't | The on-screen buttons in play; bigger mods; a GOG copy. Hosting multiplayer: the launcher's part for it doesn't know this tModLoader yet |
| `crosscode` | New: CrossCode on our build of RadicalFishPorts. The download goes to internal storage: 5,000 small files | Retroid 2026-12-25: Set up from Steam, the whole prologue and the first training by controller (fights, aiming, a charged throw off two walls) at 58 to 60 fps, saved in a slot, and the save loads after a restart | Past the first save; the on-screen buttons in play. Small texts come out one letter late ("Dbshp" for "Cargo"): the Adreno 650 reads an empty pixel back as almost empty, so the game measures two letters as one. Fixed in our fork and seen working on the device; the next build of the fork brings it |
| `xash3d-half-life` | File check; opens Half-Life directly once Xash3D has file access | Check matches the maintainer's Steam copy; start read in Xash3D's source | Set up and play; expansions |
| `unreal-gold` | File check | Same files the port looks for | Switched off 2026-12-16, see below |
| `ut99-goty` | File check | Same files the port looks for | Switched off 2026-12-16, see below |
| `system-shock-ee` | File check. From GOG, version 1.1.8, whose `cdrom` and `hd` folders are put together as `res/data` and `res/sound`: 1.2 packs everything into `sshock.kpf` | Same folders the port imports. GOG's file lists, 2026-12-26: put together, 1.1.8 has all 81 files of GOG's first Enhanced Edition, 76 of them identical | Set up and play. Which layout Steam's copy has isn't known |
| `opende-deus-ex` | File check; package name, so PortHub sees it installed. Now Semi-auto: OpenDE always opens its own menu first | Retroid 2026-12-16: clean Set up from Steam, file access, Play, main menu. With the same files: training map walked with touch, 60 fps. Saves: a quick save loads after a restart. They are in the app's own folder and go when it is uninstalled | Sound, a longer session, an update |
| `openrct2` | File check | Same file the port looks for | Set up and play |
| `proto-re` | File check covers everything the port needs at start | Same list as in the port | Set up and play |
| `openblood2` | File check | Same file the port looks for | Set up and play |
| `torchlight-rekindled` | File check | Same file the port looks for | Passed 2026-12-16 |
| `idtech4a-doom3` | Folder corrected to `diii4a/doom3`; file check; opens with DOOM 3 chosen; copies only `base/*.pk4`; Set up adds `base/DoomConfig.cfg` with controller buttons when there is none (the port binds none). Now Semi-auto: the player starts it from the launcher | Retroid 2026-12-16: Set up from Steam (download on the SD card), launcher opens with DOOM 3 chosen, file access, new game up to the first walk in Mars City; 60 fps. Set up again wrote the button file and kept the saves; the game read it. With simulated controller input: R2 attacks, D-pad up quick saves, a quick save loads after a restart. The user played it and reported everything working, sound included. Start can't open the menu and R2 can't click in menus: the engine takes only Escape and the mouse button there, so Back and the touch fire button do it | The other buttons one by one with the corrected file, D-pad down to quick load, an update |
| `idtech4a-quake4` | Folder corrected to `diii4a/quake4`; file check; opens with Quake 4 chosen | Read in the source of release v1.1.0harmattan73. The engine reads its buttons from `Quake4Config.cfg` in `q4base`, with the same JOY names as DOOM 3 | Set up and play; check the pak names and Quake 4's own impulse numbers against the game files before adding `defaults` |
| `vcmi-homm3` | Copies only `Data`, `Maps` and `Mp3` (what VCMI imports); checks for `Data/H3bitmap.lod`, which the HD Edition lacks; steps name VCMI's own buttons | Retroid 2026-12-17: Set up from GOG, VCMI 1.7.5 imports the folder, a scenario plays at 60 fps by touch, the autosave loads after a restart. A, B and the D-pad work with simulated input. The user tried the sound and the sticks and reported both working. Set up again passes the new file check and keeps the save | A first Set up with the shorter file list (the second one found the old files in place), an update. The game takes about 1 GB twice (PortHub's copy and VCMI's) |
| `classic-core-doom3-bfg` | Checks for `base/_common.resources`; graphics rule raised to OpenGL ES 3.2, as the 4.3.0 release notes say. Steps rewritten from the real launcher: file access, engine, folder (the one above `base`), screen controls. Support for the port has ended | Retroid 2026-12-17: Set up from Steam (7 GB, download on the SD card); opening film, walking and turning with the controller at 60 fps; saved from the Start menu, and after a restart the launcher kept its settings and the save loaded in the same spot. Saves are in `Android/data/com.mobilerpgpack.phone/files/doombfa/base/savegame` | Sound, combat, the two expansions, PortHub's save backup |
| `pop-sot-android` | Note says the port closes on Play | Retroid 2026-12-17: Set up downloads v0.1.2, checks its SHA-256, fixes it on the device (`apk.patch`: crash on Play, occasional crash at start, controller ignored (the maintainer confirms it works now), Xbox button order, plus `pop-sot-controls.dex` from `tools/pop-controls`) and signs it. Import, menus and the first scenes play at 60 fps. By controller: move, camera, A, B, X, right trigger, both bumpers, Start, menu cursor; touch buttons hide. 8 of 8 starts. Not checked: Y, left trigger, sound, a save after a restart | Those four, then Verified. the other two games have rows of their own |
| `pop-ww-android` | Note says the port closes on Play | Retroid 2026-12-17: Set up from Steam (3.3 GB on the SD card, then 3.3 GB twice in internal storage), v0.1.8 fixed on the device as above. Import, films, menus and the first fight run at 60 fps. By controller: menu cursor, A jumps, X attacks, Start; touch buttons hide. The game read the port's buttons in another order, so five are reordered | Right trigger, left trigger, sticks in play, sound, a save after a restart, then Verified |
| `pop-t2t-android` | Note says the port closes on Play | Retroid 2026-12-17: Set up from Steam twice (1.5 GB), v0.1.8 fixed on the device the same way. Seven starts without a crash; import, films, menus and the first area run at 60 fps. By controller: menu cursor, sticks, A jumps, RB first-person view, Start; touch buttons hide. Button order follows the game's own Controls page, which differs from Warrior Within's | A fight (X, Y, triggers), sound, a save after a restart, then Verified |
| `opensgolf` | File check | Folders named in the port's README | Set up and play |
| `alabaster-dawn` | File check; Play goes straight into the game instead of the port's list | Retroid 2026-12-16: clean Set up from Steam, file access, then the game starts by itself. With the same files: new game up to the story intro, about 60 fps. Saves: an autosave loads after a restart. Kept inside the app unless the player picks a saves folder | Sound, a longer session, an update |
| `cs16-client` | Set up installs Xash3D too; first Play opens it to ask for file access | Read in both ports' source | Set up and play, without Half-Life set up first |
| `tf15-client` | Same as Counter-Strike | Read in both ports' source | Set up and play; settings apart from Counter-Strike's |
| `gdroid` | File check | Folders named in the port's README | Set up and play |
| `ftl-pocket-wormhole` | None needed | Retroid 2026-12-16: clean Set up from Steam, file access, menu, a run started; 60 fps. Saves: Save+Quit, restart, Continue loads the run. Kept inside the app; it has its own export. Closing the app mid-run without Save+Quit loses the run | Sound, an update |
| `revc-android-evolved` | Notes: Play again after file access; don't touch the first texture conversion | Retroid 2026-12-16: clean Set up from Steam, Play, new game, walking; 60 fps. A press during the first conversion froze it 2 times of 2, 3 of 3 untouched ones finished | Sound, saves, an update; tell the port's author about the freeze |
| `doukutsu-rs-cave-story` | Steam's `legacy` branch, because the port can't read the 2026 remaster; file check for `stage.tbl`; folder picker opens in the right place | Retroid 2026-12-16: clean Set up from Steam, new game up to the first room; 60 fps. The old recipe ended in the port's error screen. Saves: a save point's save loads after a restart. Kept inside the app | Sound, an update; copying takes about 5 minutes |
| `gzselaco` | Size and notes; warning for processors without i8mm | Retroid 2026-12-16: Set up works, release v0.4.0 crashes at the intro video (SIGILL in `vpx_convolve8_horiz_neon_i8mm`; the Snapdragon 865 has no i8mm) | A device with i8mm, such as the Thor; tell the port's author |
| `stardew-cinderbox` | Semi-auto, with its wizard's steps. Copies only the files Cinderbox lists (five DLLs and `Content`) and removes the others an older PortHub left: with those the game crashed at start. Steam saves download into its save folder | Retroid 2026-12-16: Set up again cleans an old copy; new farm, a night, restart and load; 60 fps. Five real farms from Steam Cloud listed, the 157-hour one opens. A mod switched off in PortHub isn't loaded, a changed option stays | Sound, an update, sending saves to Steam. Its GitHub page has no source code |
| `sts2-mobile-launcher` | 1-Click with fork release `porthub-2` (upstream v0.1.15); Steam's `public` and `public-beta` offered as Stable and Beta in its settings; its mod is listed there too | Retroid 2026-12-16, with the released fork: clean Set up, only file access to allow, then the game's own menu; a run starts; 60 fps; Android reports it playing sound, not listened to. Switched to Beta (v0.115.0, a fight, continues after a restart) and back to Stable (v0.111.1) from PortHub. A run saved in the beta shows "Corrupt Save!" in Stable, and the game then drops that run; PortHub warns before switching. Mod on and off from PortHub (local build) | A stable run continued in the beta; maintainer plays it |
| `openomsi` | File check; now Semi-auto: the game starts from the port's launcher | Read in the port's docs | Set up and play |
| `spore-re` | GOG copies only; the Steam entry says why not; file check matches the port's own | The port's README and `re/target.sha256` name one GOG program file | Set up and play with a GOG copy |
| `singularity-recomp` | File check; now Semi-auto: the game starts from the port's launcher | Read in the port's source. Its APK contains six Microsoft and PhysX DLLs and the game's icon (its issue 10; checked in the APK's file list) | Kept (maintainer, 2026-12-16). Set up and play |
| `fallout1-ce` | None needed | Retroid 2026-12-16: clean Set up from Steam, file access, new game; 60 fps. Saves: a save loads after a restart. Kept in `PortHub/Fallout` | Sound, an update |
| `fallout2-ce` | Setup never finished: one Steam depot lists an empty folder `master.dat`, another the file. PortHub now removes empty folders that stand where a file goes | Retroid 2026-12-16: the stopped Set up continues and finishes, file access, new game; 60 fps. Saves: a save survives Set up again and loads. Kept in `PortHub/Fallout 2` | Sound, a Set up from nothing with the fix |
| `serious-sam-tfe` | None needed | Retroid 2026-12-16: clean Set up from Steam, file access, first level up to its briefing; 60 fps. Saves: a quick save loads after a restart. Kept in `SeriousSamTFE` | Sound, an update, the GOG copy |
| `serious-sam-tse` | None needed | Retroid 2026-12-16: clean Set up from Steam, file access, first level; 60 fps. Saves: a quick save loads after a restart. Kept in `SeriousSamTSE` | Sound, an update |
| `re3-gta3` | Note: Play again after file access | Retroid 2026-12-16: clean Set up from Steam with port v1.0.7, Play, new game, walking; capped at 30 fps. The port's touch buttons have some Spanish labels | Saves (the first one needs the drive to the hideout), sound, an update |
| `openjkdf2` | File check asked for `JK.EXE`, which Steam's copy doesn't have and the port doesn't read; now the files the port checks. The app has two icons and Play opened the sequel's; `start` names the right one | Retroid 2026-12-16: Set up from Steam (the files were already downloaded when the check was fixed), file access, first level; 60 fps. Saves: a save loads after a restart. Kept in `PortHub/Jedi Knight/player`. Android's status bar and a thin focus frame stay on screen | Sound, a Set up from nothing with the fix, full screen |
| `openxcom-android` | File check | Retroid 2026-12-16: clean Set up from Steam, storage access, new game, first base; 60 fps. Saves: a save loads after a restart. Kept in `openxcom/xcom1` | Sound, a battle, the GOG copy, an update |

Only the ones with a Retroid date have been set up on a device. They keep the Unverified badge until the maintainer has played them.

## All recipes

| Recipe | Plan | Set up | Verified | Phase 8 |
|---|---|---|---|---|
| `xash3d-half-life` | RETAIN | 1-Click | yes | Retroid 2026-12-26, Xash3D 0.21 (its rolling release has an Android app again since 2026-12-22): Set up from Steam with the download on the SD card, then file access; Play opens Half-Life directly. New game, tram ride, look, jump and crouch with simulated controller input, 60 fps; a save made in the menu loads after a restart; quitting returns to PortHub. Permission for nearby devices refused, and it plays. Its touch buttons stay on screen with a controller. Steam's `config.cfg` begins with `unbindall`, but Xash3D sets its controller buttons again. Not tested: shooting, a longer play, sound by ear, expansions |
| `celeste-android` | RETAIN | 1-Click | yes | Rechecked on the Retroid 2026-12-26 with CelesteAndroid 1.1.0: Set up over an existing install in about 7 minutes, the save stays. 60 fps, walk, jump and Save and Quit with simulated controller input, the save is there after a restart, no crash in the log. Only the first screen of the Prologue played; sound, touch and Import PC saves not tested |
| `shovel-knight-pc` | ADAPTER | Semi-auto or manual |  | Not started |
| `stardew-cinderbox` | RETAIN | Semi-auto or manual |  | Plays on the Retroid |
| `doukutsu-rs-cave-story` | ADAPTER | Semi-auto or manual |  | Set up tested, needs a longer play |
| `julius-caesar3` | ADAPTER | Semi-auto or manual |  | Not started |
| `openmw-morrowind` | ADAPTER | Semi-auto or manual |  | Set up tested (2026-12-16, download on the SD card): Automatic finds the folder, new game, save loads after a restart, 60 fps on the ship (no outdoor area tried). Character creation was ended with the console to reach the save menu |
| `serious-sam-tfe` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `serious-sam-tse` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `re3-gta3` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `unreal-gold` | ADAPTER | Unavailable |  | Can't run Steam's or GOG's version |
| `ut99-goty` | ADAPTER | Unavailable |  | Can't run Steam's or GOG's version |
| `ftl-pocket-wormhole` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `osbm-starbound` | ADAPTER | Semi-auto or manual |  | Set up tested (2026-12-16): file import, new character, touch stick, character loads after a restart, 60 fps. v1.1's automatic interface size is too big for 1080p; the steps say how to change it. The author's source has a fix that isn't released |
| `dual-souls-hollow-knight` | ADAPTER | Semi-auto |  | Retroid 2026-12-26, Dual Souls 2.0.89: built and played, from files on the SD card. The first try took 54 minutes, mostly a slow download of the compiler, and stopped at the end because the device's own storage was full (4 GB free at the start); with more room the second went on from there and took 8 minutes. About 13 GB of internal storage is needed whatever the SD card has; 6.5 GB comes back. New game, opening, walk, jump, attack and pause with simulated controller input; the save is there after a restart, no crash in the log. 30 fps until Frame Rate Cap is set to 60, then 60 in play. Still starts and loads the save after PortHub's copy of the game was deleted. Sound plays, not listened to. Not tested: a longer play, its Steam and GOG save sync, mods and skins, touch. Replaces `dualsouls-hollow-knight`, whose patch ships the game's content |
| `system-shock-ee` | RETAIN | 1-Click |  | Changed 2026-12-26, needs a device test with a GOG copy |
| `rimdroid` | UPSTREAM | Semi-auto |  | Set up tested (2026-12-17) with RimWorld 1.6.4871 and all five expansions: PortHub puts the Linux version straight into RimDroid, no Steam sign-in there. 60 fps in the menu and on the first map, new colony, controller (cursor, pan, pause, build menu), save there after a restart. 1.7 isn't offered: 1.7.5041 (Steam's, 2026-12-16) starts but RimDroid 0.3.4v5 shows its pictures scrambled; try it again after a RimDroid update. Needs a longer play; sound not heard yet |
| `valdroid` | UPSTREAM | Semi-auto |  | Set up tested (2026-12-17) with Valheim 1.0.32: PortHub puts the Linux version straight into ValDroid, no Steam sign-in there. 60 fps in the menu and the first area, new world, controller (move, look, menu, inventory, save), character and world there after a restart. Needs a longer play; sound not heard yet |
| `zomdroid` | UPSTREAM | Semi-auto |  | Signs in to Steam itself. PortHub can't put the files in: Zomdroid lists its installs in its private settings, so it wouldn't see them. Not tested on a device |
| `sts2-launcher` | UPSTREAM | Semi-auto or manual |  | Not started |
| `ghostship-sm64` | IMPORT | Semi-auto or manual |  | Not started |
| `soh-oot` | IMPORT | Semi-auto or manual |  | Not started |
| `2s2h-mm` | IMPORT | Semi-auto or manual |  | Not started |
| `zelda64recomp-mm` | IMPORT | Semi-auto or manual |  | Not started |
| `spaghettikart-mk64` | IMPORT | Semi-auto or manual |  | Not started |
| `starship-sf64` | IMPORT | Semi-auto or manual |  | Not started |
| `paperboat-pm` | IMPORT | Semi-auto or manual |  | Not started |
| `banjorecomp-bk` | IMPORT | Semi-auto or manual |  | Not started |
| `perfectdark-pd` | IMPORT | Semi-auto or manual |  | Not started |
| `conker-recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `dk64-recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `goemon64-recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `lasrecomp` | IMPORT | Semi-auto or manual |  | Not started |
| `mhgu-recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `primerecomp` | IMPORT | Semi-auto or manual |  | Not started |
| `acnhrecomp` | IMPORT | Semi-auto or manual |  | Not started |
| `opende-deus-ex` | RETAIN | Semi-auto or manual |  | Set up tested, needs a longer play |
| `dmc3-recomp` | ADAPTER | Semi-auto or manual |  | Not started |
| `fallout1-ce` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `fallout2-ce` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `openrct2` | RETAIN | 1-Click |  | Changed, needs a device test |
| `vcmi-homm3` | ADAPTER | Semi-auto or manual |  | Played on the Retroid 2026-12-17. Update from 1.7.5 to 1.8.0 through PortHub 2026-12-26: the 1.7.5 save loads and plays on; 1.8.0 writes its own saves in a folder per playthrough and leaves the old one alone. 1.8.0's first start has other buttons: the steps now say Select game folder, taken from its source, not tapped through on a device |
| `open-amalur` | ADAPTER | Semi-auto or manual |  | Recipe updated from the source 2026-12-17: the game is staged on the storage downloads use, and the steps match the app. On the Thor (v0.1.46, 2026-12-17) the menu, opening, controller, 60 fps and saving all work with the files copied on from a PC. PortHub's own download hasn't finished on a device: see the note below |
| `openomsi` | RETAIN | Semi-auto or manual |  | Changed, needs a device test |
| `openxray-stalker` | ADAPTER | Semi-auto or manual |  | Not started |
| `syxdroid` | UPSTREAM | Semi-auto or manual |  | Not started |
| `spore-re` | RETAIN | 1-Click |  | Changed, needs a GOG copy to test |
| `spore-re-steam` | BLOCKED | Not available |  | Blocked |
| `ff7recomp` | ADAPTER | Semi-auto |  | Set up tested (2026-12-17) with FF7Recomp 2.0.55: PortHub downloads Steam's current edition (3837340), no Steam sign-in in the port. Files on the SD card; built in 17 minutes. New game, first battle, controller, 60 fps; a save state loads after a restart. Update to 2.0.74 through PortHub 2026-12-26: Update the game took 3 seconds and needed no files; new game at 60 fps, a new save state loads after a restart. There was no save left from 2.0.55, so old saves weren't checked; the port says states from another version may be refused. The game's own save points, sound and a longer play not tested |
| `proto-re` | RETAIN | Semi-auto or manual |  | Changed, needs a device test |
| `skyrim-androidborn` | UPSTREAM | Semi-auto or manual |  | Not run (2026-12-17). Its README says the APK holds the image of the unpacked `TESV.exe` and three DLLs. Whether to keep listing it is open |
| `ra2-engine` | RETAIN | 1-Click |  | Not started |
| `openblood2` | RETAIN | 1-Click |  | Changed, needs a device test |
| `torchlight-rekindled` | RETAIN | 1-Click | yes | Set up tested (2026-12-16, download on the SD card): new game, save and load after a restart, 60 fps |
| `idtech4a-doom3` | ADAPTER | Semi-auto or manual |  | Tested on the Retroid 2026-12-16, an update left |
| `idtech4a-quake4` | ADAPTER | Semi-auto or manual |  | Changed, needs a device test |
| `re1996-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `opensgolf` | RETAIN | 1-Click |  | Changed, needs a device test |
| `tooie-recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `project-midas-ge` | IMPORT | Semi-auto or manual |  | Not started |
| `alabaster-dawn` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `barony-android` | ADAPTER | Semi-auto |  | Set up tested (2026-12-17) with Barony 5.0.2 from Steam: PortHub makes the ZIP the port imports, so no computer is needed (13,752 files, 620 MB; the import takes 10 seconds). Menu, tutorial and a new game at 60 fps, controller (look, walk, attack, menus), the character is there after a restart. DLC packs Steam confirms are unlocked; tested only with none owned. Needs a longer play; sound not heard yet |
| `bioshock-classic-gog` | ADAPTER | Semi-auto or manual |  | Not started |
| `bioshock-classic-steam` | BLOCKED | Not available |  | Blocked |
| `broforce-android` | BLOCKED | Not available |  | Blocked |
| `buckshot-roulette-godot` | PortHub's Godot runner | 1-Click | Retroid Pocket 5, 2026-12-23 | Replaces `buckshot-roulette-mobile`, which had the game inside |
| `monomoon-godot` | PortHub's Godot runner | 1-Click | Retroid Pocket 5 and AYN Thor, 2026-12-24 | New; Steam Cloud both ways, a first upload not seen yet |
| `digseum-godot` | PortHub's Godot runner | 1-Click | Retroid Pocket 5 and AYN Thor, 2026-12-24 | New |
| `nodebuster-godot` | PortHub's Godot runner | 1-Click | Retroid Pocket 5 and AYN Thor, 2026-12-24 | New |
| `funi-raccoon-game-godot` | PortHub's Godot runner | 1-Click | Retroid Pocket 5 and AYN Thor, 2026-12-24 | New |
| `undertale-butterscotch` | Our Butterscotch build | 1-Click | AYN Thor, 2026-12-24 | New |
| `deltarune-butterscotch` | Our Butterscotch build | 1-Click | Retroid Pocket 5, 2026-12-24 | New; only Chapter 1 played |
| `vital-shell-godot` | PortHub's Godot runner | 1-Click | Retroid Pocket 5, 2026-12-23 | New |
| `overlooting-godot` | PortHub's Godot runner | 1-Click | Retroid Pocket 5, 2026-12-23 | New |
| `callofrecomp` | MANUAL | Manual (files made on a computer) |  | Not started |
| `cs16-client` | ADAPTER | Semi-auto or manual |  | Changed, needs a device test |
| `tf15-client` | ADAPTER | Semi-auto or manual |  | Changed, needs a device test |
| `classic-core-doom` | ADAPTER | Semi-auto or manual |  | Not started |
| `classic-core-doom3-bfg` | ADAPTER | Semi-auto or manual |  | Plays on the Retroid; sound not checked |
| `gzdoom` | BLOCKED | Not available |  | Blocked |
| `endless-mobile` | STANDALONE | 1-Click |  | Set up tested (2026-12-16): new pilot, take-off, save loads after a restart, 60 fps. After the keyboard closes, the bottom 5% of the picture stays cut off until the next start (the port's fault) |
| `opennevada` | ADAPTER | Semi-auto or manual |  | Not started |
| `impulse-fonv` | BLOCKED | Not available |  | Blocked |
| `gdroid` | RETAIN | 1-Click |  | No public source; kept with a warning. Set up not tested |
| `gta-v-vulkan` | BLOCKED | Not available |  | Blocked |
| `revc-android-evolved` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `glassline` | BLOCKED | Not available |  | Blocked |
| `runnerrecompiled` | BLOCKED | Not available |  | Blocked |
| `mnbtool` | ADAPTER | Semi-auto or manual |  | Not started |
| `nfsmwpc-recompiled` | ADAPTER | Semi-auto or manual |  | Not started |
| `noitadroid-gog` | ADAPTER | Semi-auto or manual |  | Not started |
| `noitadroid-steam` | ADAPTER | Semi-auto or manual |  | Our fork for the Steam build. Retroid 2026-12-26, full Set up from a clean start: Steam download, copy, install, then Grant, Build on this device (about 20 minutes, about 1 GB free needed) and FMOD import in the port; a run plays at 60 fps with sound and a controller. Saves survived a reinstall. Steam Cloud download 2026-12-26: all 32 files arrived intact, the Retroid's run was backed up and replaced, nothing changed on Steam. That Steam run (2024) has no character file, so Noita offered no Continue: a complete run from Steam is still to test. `saves.whole` keeps two runs from mixing; its last part (the character next to the world folder) has unit tests only. Uploads stay off: they'd need to delete an old run's files in the cloud. Not tested: anything past the first area, less than 8 GB of memory |
| `oni-mobile` | ADAPTER | Semi-auto or manual |  | Not started |
| `pvz-portable` | RETAIN | 1-Click | yes | Rechecked on the Retroid 2026-12-26 with porthub-3: imports the game by itself, 60 fps. A controller moves a pointer (left stick; D-pad or right stick for slow moves), A clicks, B puts back a held plant, Y pauses, Start opens the menu. The texts that were wrong with Steam's 1.2.0.1096 are right, a save from porthub-2 goes on. Built on the original project's 0.3.3. Sound, a finished level and Import saves not tested |
| `pvz-dlc-edition` | BLOCKED | Not available |  | Blocked |
| `pvz-fusion` | BLOCKED | Not available |  | Blocked |
| `postal-2-android` | BLOCKED | Not available |  | Blocked |
| `pop-sot-android` | ADAPTER | Semi-auto or manual |  | Plays with PortHub's fixes; sound and saves to check |
| `pop-ww-android` | ADAPTER | Semi-auto or manual |  | Plays with PortHub's fixes; sound and saves to check |
| `pop-t2t-android` | ADAPTER | Semi-auto or manual |  | Plays with PortHub's fixes; a fight, sound and saves to check |
| `pridroid-gog` | UPSTREAM | Semi-auto or manual |  | Not started |
| `pridroid-steam` | UPSTREAM | Semi-auto or manual |  | Offered since 2026-12-26: PriDroid 0.1.5 downloads the Steam version itself. Not started |
| `repo-evr` | ADAPTER | Semi-auto or manual |  | Not started |
| `gzselaco` | RETAIN | 1-Click |  | Crashes on the Retroid, needs a newer chip |
| `rsdkv5-sonic-mania` | BLOCKED | Not available |  | Blocked |
| `spelunky-classic-hd` | STANDALONE | 1-Click |  | Set up tested (2026-12-16): first level plays, 30 fps; the game has no mid-run saves |
| `openjkdf2` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `force-engine-vr` | BLOCKED | Not available |  | Blocked |
| `tboi-recomp` | BLOCKED | Not available |  | Blocked |
| `oblivion-android` | ADAPTER | Semi-auto |  | Set up tested (2026-12-17) with Oblivion_Android 0.2.8, game and saves on the SD card. PortHub adds `d3dx9_27.dll` from Microsoft's DirectX package. New game, prison cell at 60 fps, controller, keyboard for the name; a save loads after a restart. The outside world, sound, touch and a longer play not tested |
| `skyrim-android-ttom` | ADAPTER | Manual |  | Not run (2026-12-17). The port refuses Steam's protected `TESV.exe` and wants an unpacked copy. PortHub doesn't remove that protection, so Set up can't finish the job. The DirectX files are handled |
| `openlara` | BLOCKED | Not available |  | Blocked |
| `openxcom-android` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `openmw-official` | BLOCKED | Not available |  | Blocked |
| `openmw-android-sisah2` | ADAPTER | Semi-auto or manual |  | Not started |
| `rotating-art-celeste` | ADAPTER | Semi-auto or manual |  | Not started |
| `serious-sam-tse-aarcangeli` | RETAIN | 1-Click |  | Not started |
| `sts2-mobile-launcher` | RETAIN | 1-Click |  | Plays on the Retroid, stable and beta |
| `zomdroid-etonedemid` | UPSTREAM | Semi-auto or manual |  | Not started |
| `zomdroid-liamelui` | UPSTREAM | Semi-auto or manual |  | Not started |
| `gravity-circuit-love` | RETAIN | 1-Click | yes | Tested again 2026-12-25 on the Thor (LÖVE player build 4: tilt fixed); a level with that build not played |
| `boneraiser-minions-butterscotch` | RETAIN | 1-Click | yes | Played again 2026-12-23, started again 2026-12-25 (porthub-6) on the Retroid |
| `va-11-hall-a-butterscotch` | RETAIN | 1-Click | yes | Started again 2026-12-25 (porthub-6) on the Retroid, up to its intro |
| `axiom-verge-ral` | RETAIN | 1-Click | yes | Played again 2026-12-23 and 2026-12-25 (launcher build 20) on the Retroid |
| `cobalt-core-ral` | RETAIN | 1-Click | yes | Played again 2026-12-23 and 2026-12-25 (launcher build 20) on the Retroid |
| `etg-unity` | RETAIN | 1-Click | yes | Set up again 2026-12-23 on the 64-bit player (Retroid, Mali phone) |
| `tunic-unity` | RETAIN | 1-Click | yes | Set up again and played 2026-12-24 on the Retroid |
| `holocure-windows` | RETAIN | 1-Click | yes | Set up from nothing and played 2026-12-26 on the Retroid; saves in PortHub/HoloCure/Saves |
| `otxo-windows` | RETAIN | 1-Click | yes | Set up from nothing and played 2026-12-26 on the Retroid: tutorial, shooting, Save and Quit, Continue; no PC save to test Steam Cloud with |
| `hades2-macos` | RETAIN | 1-Click | yes | Set up from nothing on the Retroid 2026-12-26: menu, first rooms and the Crossroads at 60 fps, controller; saves survive a restart |
| `megabonk-unity` | RETAIN | 1-Click | yes | Built again and played 2026-12-24 on the Retroid |
| `stacklands-unity` | RETAIN | 1-Click | yes | Set up again 2026-12-23 on the 64-bit player (Thor) |
| `bomb-rush-cyberfunk-unity` | RETAIN | 1-Click | yes | Set up again 2026-12-23 on the 64-bit player (Retroid, Mali phone) |
| `darkwood-unity` | MISSING | 1-Click | yes | Set up again 2026-12-23 on the 64-bit player (Retroid) |
| `ori-de-unity` | RETAIN | 1-Click | yes | Rechecked 2026-12-26: black screen with every PortHub up to 0.5.1, fixed in the recipe and the patcher; built again on the Retroid and played with its save at 60 fps |
| `ff9recomp` | UPSTREAM | Semi-auto or manual |  | Not started |
| `ff8recomp` | UPSTREAM | Semi-auto or manual |  | Not started |
| `acb-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `protodroid` | ADAPTER | Semi-auto or manual |  | Not started |
| `re5-recomp` | MANUAL | Semi-auto or manual |  | Not started |
| `singularity-recomp` | RETAIN | Semi-auto or manual |  | Changed, not set up. Until 2026-12-26 PortHub left out `Singularity.exe` of GOG's copy, which GOG lists as an installer file |
| `snap64recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `srw64-marchwind` | IMPORT | Semi-auto or manual |  | Not started |
| `risk-of-rain-2-unity` | RETAIN | 1-Click | yes | Set up again 2026-12-23 on the 64-bit player (Thor) |
| `slime-rancher-unity` | New | 1-Click | yes | Retroid 2026-12-22: clean Set up from Steam (7 minutes), then file access, menu, a ranch started, saved and continued after a restart; 60 fps at 1080p. Move, look, vacpack, jump and pause work with simulated controller input. Sound plays, not listened to. Still to do: a longer session, Steam Cloud saves, the Thor, touch buttons |

## Checks still open (2026-12-26)

- **Links:** `tools/check_recipes.py` finds a matching release for all 118 recipes that have one on GitHub.
- **Can be played here next**, because the games are in the maintainer's Steam libraries: Project Zomboid (`zomdroid-etonedemid`, `zomdroid-liamelui`; on hold since 2026-12-25, hard to play with a controller),
  Slay the Spire 2 (`sts2-launcher`). Fallout: New Vegas and Mount & Blade: Warband show up in Steam's settings on the PC, but aren't installed there.
- **Kept until our own ports exist:** Oxygen Not Included, R.E.P.O.
- **No copy found on the PC:** the other PC games marked "Not started" or "needs a device test". They need a tester with the game.
- **Console games:** 20 of them need the player's own dump.

## Ports without source (2026-12-16)

GitHub finds no code in these repositories, so their APKs can't be checked: `gdroid` (tinsarfal/GDroid, only a README),
`stardew-cinderbox` (Ekyso/Cinderbox), `dmc3-recomp` (sindufha/Devil-may-cry-3-recomp), `repo-evr` (Zhes-20/R.E.P.O.E.V.R).
The user decided: keep them with a warning, as long as PortHub never hosts their code or APKs. `"noSource": true` in a recipe shows the note on
the game page and asks before the first install. Every future port whose repository has no code gets it too, if it's listed at all.

## Unreal and Unreal Tournament (2026-12-16)

Both were set up from Steam on the Retroid. Unreal Gold first stops on Steam's `Unreal.ini` (Galaxy sound driver); without Steam's settings files it
stops because v226's scripts lack what the v200 engine expects. The author says v226 (Steam and GOG) "never will be" compatible (Unreal-Android issue 7).
UT99-Android checks for file version 68 and Steam's v436 files are version 69; its author supports v400 only (UT99-Android issues 3 and 5).
Both recipes are `unavailable` now. If either port adds support, test again.

Steam has one public version of each and no older ones to choose (checked 2026-12-16). Two ways to run the versions Steam sells:

- `lscardinali/UnrealTournament-Android` (MIT, with source, 2026-11-22, 1 star) runs OldUnreal's official arm64 Linux builds (469 and 227) inside an app,
  for both games, with a controller. OldUnreal patches the v436 files Steam sells. But the app only installs from a CD image it downloads itself
  (OldUnreal's mirrors, then archive.org); it can't import a Steam folder yet. It needs that import added, in a fork or by its author.
  Tried on the Retroid 2026-12-16 (Unreal Gold v1.1, SD card): installs, menus and play work with the controller at 60 fps, and a quick save
  loads after a restart. Sound was playing but nobody has listened to it. Found on the way:
  - One of its three mirrors, `files2.oldunreal.net`, gave about 5 KB/s; restarting the app draws another mirror and resumes.
  - The 227 patch comes from GitHub and was slow on the device. A copy fetched on the PC (SHA-256 checked) was pushed into its download folder instead.
  - On each start the bottom 54 pixels stay black and cover the health display: SDL starts at 1920x972, before the navigation bar hides.
    Going Home and back once fills the screen.
- `dpjudas/SurrealEngine` (open source, 1157 stars) is a new engine for both games, with no Android version.

## Slay the Spire's port (2026-12-16)

SlayTheAmethyst offers an "Automatic download (Recommended)" that needs no sign-in. Its source (`SteamStsDepotKeyResolver`, `CloudControlConfig`) shows why that
works: the author's server hands out Steam's decryption key for the game, also to accounts that don't own it. PortHub's recipe downloaded the player's own copy instead,
and its steps named "Import local desktop-1.0.jar". While open, the app also reports a hashed device ID, device model, Android version and player name to the
author's server (`GamePresenceReporter`); there's no switch for it.
The maintainer decided to drop it (2026-12-16): the recipe is gone and `Catalog.UNLISTED` hides the OpenPortsGames entry. Slay the Spire would need a port of our own, later.

## Remaining Semi-auto ports checked before testing (2026-12-16)

Read from GitHub and from the APKs' file tables (range requests; none of these APKs was downloaded or installed).

Three contain the game itself, so they install without owning it. The maintainer keeps them listed until our own ports, built from the player's Steam files, are ready (2026-12-16). Not set up or tested:

- `oni-mobile` (VitorCdSouza, 1 star): 1,146 MB. Holds `data.unity3d` (649 MB) and every sound bank. Its release notes call it complete.
- `buckshot-roulette-mobile` (officialmelon, 49 stars): 350 MB. Holds the game's scenes, music and textures; so does its repository. Replaced by our own Godot runner on 2026-12-23.
- `repo-evr` (Zhes-20, 45 stars, no source): 602 MB. Holds `data.unity3d` (327 MB), sound data and the game's compiled code.

The others:

- `mnbtool` (remixer-dec, 8 stars): the repository has the mod kit and website; the README says launcher sources "may be provided in the future". Now has the no-source warning.
- `mistria-android` (zwaetschge, 1 star, MIT, started 2026-12-08): source in the repository, no internet permission in its APK. Added at the maintainer's request. Steam's build 27421739 (game 1.0.9, 2026-12-15) moved the sound into an `audio` folder and renamed the FMOD libraries. Port v0.1.8 wants the old names, and its runtime lacks the `getdents64` system call (217) the game lists folders with, so the folder looks empty. The recipe renames the libraries and packs the folder into `audio.zip` with `stream_from_file` off, and puts it all in `Android/obb/ch.plum.fieldsofmistria`, which the port reads without an import. Set up tested on the Retroid Pocket 5 (2026-12-18): title screen and opening scene at about 60 fps. A save made on it loads again after a restart (2026-12-18). Longer play and sound by ear aren't tested. Saves can be in `Android/data/ch.plum.fieldsofmistria/files/user/FieldsOfMistria/saves` while the launcher shows another folder (its issue 3). Mods: players use MOMI (Garethp/Mods-of-Mistria-Installer, GPL-3.0, .NET), which merges mods into `assets.zip`. PortHub runs its library on the device (`tools/mistria-mods`, v0.19.0-beta-1, the first version for game 1.0.9) from the game's Mods settings. Two mods went in and out on the Retroid, and the game reached its title screen with both; they haven't been tried in play.
- `open-amalur` (Mokomis, 24 stars, MIT): source in the repository. Needs Vulkan 1.3, but the Retroid's driver has 1.1; PortHub now says so before Set up. On the Thor it plays from an exFAT card: the app's own steps take about a minute, and saves are in `Android/data/org.openamalur.originalengine/files/offline-saves` on the storage chosen. PortHub's Steam download to that card stopped partway: Android's system process hung for over a minute and restarted, closing PortHub. Card downloads are paced since then (v7-progress.md), and 30 minutes of the same download ran fine. Until Set up runs through, the port stays Unverified. The author's two Retroid test builds (v0.1.26, with a Turnip driver) are 20 releases old. 
- `pop-sot-android`, `pop-ww-android`, `pop-t2t-android` (Cleverdee, 5, 12 and 17 stars, MIT): source in the repositories; most open issues are crashes.
- `openxray-stalker` (rolipayr15, 6 stars): a development preview; its README says the full story can't be played yet.
- `classic-core-doom`, `classic-core-doom3-bfg` (sandstranger, 121 stars, GPL-3.0): the APK also carries 416 MB of `openpr06/basepr` files for another game (Prey 2006). Those are openPR06's own menus and loading screens, not the game: its README asks for the player's copy of Prey.
