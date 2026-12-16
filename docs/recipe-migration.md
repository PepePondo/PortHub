# Recipe migration (V7 phase 8)

One row per recipe. **Plan** is the class in V7's appendix C: RETAIN keeps the route and checks it, ADAPTER adds a way to choose or
import the game, IMPORT automates the port's own importer, UPSTREAM waits on the port, MANUAL and BLOCKED stay as they are.
**Set up** is the label the app gives today. "Verified" means the app's Verified badge, so played from a real Set up.
A change here counts as done only after its device test.

## Changed so far

| Recipe | Change | Evidence | Still to test or do |
|---|---|---|---|
| `xash3d-half-life` | File check; opens Half-Life directly once Xash3D has file access | Check matches the maintainer's Steam copy; start read in Xash3D's source | Set up and play; expansions |
| `unreal-gold` | File check | Same files the port looks for | Switched off 2026-12-16, see below |
| `ut99-goty` | File check | Same files the port looks for | Switched off 2026-12-16, see below |
| `system-shock-ee` | File check | Same folders the port imports | Set up and play |
| `opende-deus-ex` | File check; package name, so PortHub sees it installed. Now Semi-auto: OpenDE always opens its own menu first | Retroid 2026-12-16: clean Set up from Steam, file access, Play, main menu. With the same files: training map walked with touch, 60 fps. Saves: a quick save loads after a restart. They are in the app's own folder and go when it is uninstalled | Sound, a longer session, an update |
| `openrct2` | File check | Same file the port looks for | Set up and play |
| `proto-re` | File check covers everything the port needs at start | Same list as in the port | Set up and play |
| `openblood2` | File check | Same file the port looks for | Set up and play |
| `torchlight-rekindled` | File check | Same file the port looks for | Passed 2026-12-16 |
| `idtech4a-doom3` | Folder corrected to `diii4a/doom3`; file check; opens with DOOM 3 chosen. Now Semi-auto: the player starts it from the launcher | Read in the source of release v1.1.0harmattan73 | Set up and play |
| `idtech4a-quake4` | Folder corrected to `diii4a/quake4`; file check; opens with Quake 4 chosen | Read in the source of release v1.1.0harmattan73 | Set up and play |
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
| `xash3d-half-life` | RETAIN | 1-Click |  | Changed, needs a device test |
| `celeste-android` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `shovel-knight-pc` | ADAPTER | Semi-auto or manual |  | Not started |
| `stardew-cinderbox` | RETAIN | Semi-auto or manual |  | Plays on the Retroid |
| `doukutsu-rs-cave-story` | ADAPTER | Semi-auto or manual |  | Set up tested, needs a longer play |
| `julius-caesar3` | ADAPTER | Semi-auto or manual |  | Not started |
| `openmw-morrowind` | ADAPTER | Semi-auto or manual |  | Not started |
| `serious-sam-tfe` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `serious-sam-tse` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `re3-gta3` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `unreal-gold` | ADAPTER | Unavailable |  | Can't run Steam's or GOG's version |
| `ut99-goty` | ADAPTER | Unavailable |  | Can't run Steam's or GOG's version |
| `ftl-pocket-wormhole` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `osbm-starbound` | ADAPTER | Semi-auto or manual |  | Not started |
| `dualsouls-hollow-knight` | ADAPTER | Semi-auto or manual |  | Not started |
| `system-shock-ee` | RETAIN | 1-Click |  | Changed, needs a device test |
| `rimdroid` | UPSTREAM | Semi-auto or manual |  | Not started |
| `valdroid` | UPSTREAM | Semi-auto or manual |  | Not started |
| `zomdroid` | UPSTREAM | Semi-auto or manual |  | Not started |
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
| `vcmi-homm3` | ADAPTER | Semi-auto or manual |  | Not started |
| `open-amalur` | ADAPTER | Semi-auto or manual |  | Not started |
| `openomsi` | RETAIN | Semi-auto or manual |  | Changed, needs a device test |
| `openxray-stalker` | ADAPTER | Semi-auto or manual |  | Not started |
| `syxdroid` | UPSTREAM | Semi-auto or manual |  | Not started |
| `spore-re` | RETAIN | 1-Click |  | Changed, needs a GOG copy to test |
| `spore-re-steam` | BLOCKED | Not available |  | Blocked |
| `ff7recomp` | UPSTREAM | Semi-auto or manual |  | Not started |
| `proto-re` | RETAIN | Semi-auto or manual |  | Changed, needs a device test |
| `skyrim-androidborn` | UPSTREAM | Semi-auto or manual |  | Not started |
| `ra2-engine` | RETAIN | 1-Click |  | Not started |
| `openblood2` | RETAIN | 1-Click |  | Changed, needs a device test |
| `torchlight-rekindled` | RETAIN | 1-Click | yes | Set up tested (2026-12-16, download on the SD card): new game, save and load after a restart, 60 fps |
| `idtech4a-doom3` | ADAPTER | Semi-auto or manual |  | Changed, needs a device test |
| `idtech4a-quake4` | ADAPTER | Semi-auto or manual |  | Changed, needs a device test |
| `re1996-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `opensgolf` | RETAIN | 1-Click |  | Changed, needs a device test |
| `tooie-recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `project-midas-ge` | IMPORT | Semi-auto or manual |  | Not started |
| `alabaster-dawn` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `barony-android` | MANUAL | Manual (files made on a computer) |  | Not started |
| `bioshock-classic-gog` | ADAPTER | Semi-auto or manual |  | Not started |
| `bioshock-classic-steam` | BLOCKED | Not available |  | Blocked |
| `broforce-android` | BLOCKED | Not available |  | Blocked |
| `buckshot-roulette-mobile` | UPSTREAM | Semi-auto or manual |  | Not started |
| `callofrecomp` | MANUAL | Manual (files made on a computer) |  | Not started |
| `cs16-client` | ADAPTER | Semi-auto or manual |  | Changed, needs a device test |
| `tf15-client` | ADAPTER | Semi-auto or manual |  | Changed, needs a device test |
| `classic-core-doom` | ADAPTER | Semi-auto or manual |  | Not started |
| `classic-core-doom3-bfg` | ADAPTER | Semi-auto or manual |  | Not started |
| `gzdoom` | BLOCKED | Not available |  | Blocked |
| `endless-mobile` | STANDALONE | 1-Click |  | Not started |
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
| `noitadroid-steam` | BLOCKED | Not available |  | Blocked |
| `oni-mobile` | ADAPTER | Semi-auto or manual |  | Not started |
| `pvz-portable` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `pvz-dlc-edition` | BLOCKED | Not available |  | Blocked |
| `pvz-fusion` | BLOCKED | Not available |  | Blocked |
| `postal-2-android` | BLOCKED | Not available |  | Blocked |
| `pop-sot-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `pop-ww-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `pop-t2t-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `pridroid-gog` | UPSTREAM | Semi-auto or manual |  | Not started |
| `pridroid-steam` | BLOCKED | Not available |  | Blocked |
| `repo-evr` | ADAPTER | Semi-auto or manual |  | Not started |
| `gzselaco` | RETAIN | 1-Click |  | Crashes on the Retroid, needs a newer chip |
| `slaytheamethyst` | ADAPTER | Semi-auto or manual |  | Not started |
| `rsdkv5-sonic-mania` | BLOCKED | Not available |  | Blocked |
| `spelunky-classic-hd` | STANDALONE | 1-Click |  | Set up tested (2026-12-16): first level plays, 30 fps; the game has no mid-run saves |
| `openjkdf2` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `force-engine-vr` | BLOCKED | Not available |  | Blocked |
| `tboi-recomp` | BLOCKED | Not available |  | Blocked |
| `oblivion-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `skyrim-android-ttom` | ADAPTER | Semi-auto or manual |  | Not started |
| `openlara` | BLOCKED | Not available |  | Blocked |
| `openxcom-android` | RETAIN | 1-Click |  | Set up tested, needs a longer play |
| `openmw-official` | BLOCKED | Not available |  | Blocked |
| `openmw-android-sisah2` | ADAPTER | Semi-auto or manual |  | Not started |
| `rotating-art-celeste` | ADAPTER | Semi-auto or manual |  | Not started |
| `serious-sam-tse-aarcangeli` | RETAIN | 1-Click |  | Not started |
| `sts2-mobile-launcher` | RETAIN | 1-Click |  | Plays on the Retroid, stable and beta |
| `zomdroid-etonedemid` | UPSTREAM | Semi-auto or manual |  | Not started |
| `zomdroid-liamelui` | UPSTREAM | Semi-auto or manual |  | Not started |
| `gravity-circuit-love` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `boneraiser-minions-butterscotch` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `va-11-hall-a-butterscotch` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `axiom-verge-ral` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `cobalt-core-ral` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `etg-unity` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `tunic-unity` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `hades2-macos` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `megabonk-unity` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `stacklands-unity` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `bomb-rush-cyberfunk-unity` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `darkwood-unity` | MISSING | 1-Click | yes | Verified before V7, not rechecked |
| `ori-de-unity` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |
| `ff9recomp` | UPSTREAM | Semi-auto or manual |  | Not started |
| `ff8recomp` | UPSTREAM | Semi-auto or manual |  | Not started |
| `acb-android` | ADAPTER | Semi-auto or manual |  | Not started |
| `protodroid` | ADAPTER | Semi-auto or manual |  | Not started |
| `re5-recomp` | MANUAL | Semi-auto or manual |  | Not started |
| `singularity-recomp` | RETAIN | Semi-auto or manual |  | Changed, not set up |
| `snap64recomp` | IMPORT | Semi-auto or manual |  | Not started |
| `srw64-marchwind` | IMPORT | Semi-auto or manual |  | Not started |
| `risk-of-rain-2-unity` | RETAIN | 1-Click | yes | Verified before V7, not rechecked |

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
