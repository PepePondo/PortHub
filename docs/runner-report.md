# How well the shared runners work (2026-12-23)

Tested on one device, the Retroid Pocket 5 (Android 13), with the gamepad. "Plays" means it was taken from the menu into the game and controlled there.
All runs were short, and nobody has listened to the sound.

## Results

| Runner | Game | Result | Speed |
|---|---|---|---|
| GameMaker (Butterscotch, porthub-4) | Boneraiser Minions | Plays, keeps its progress | 60 fps |
| | Undertale | Plays: intro, naming, first room | 30 fps, the game's own speed |
| | Downwell | Plays: start area, walking | 60 fps |
| | VA-11 HALL-A | Title and menu work; not taken further | 30 fps |
| | Void War (demo) | **Black screen** | - |
| | MINDWAVE (demo) | **Stuck** at its first question: the pointer moves, choosing does nothing | 60 fps |
| FNA (Rotating Art launcher) | Axiom Verge | Plays, save kept (build 17) | 60 fps |
| | Salt and Sanctuary, Linux version | Stopped at once in build 16. **Plays since build 17**: first level, save written | 60 fps |
| MonoGame (Rotating Art launcher) | Cobalt Core | Plays, save kept (build 17) | 60 fps |
| | Solar 2 | Not recognised by build 16. Since build 17 it runs, but **in a corner of the screen and as a demo** | 60 fps |

**In short**

- **GameMaker:** good for older and simpler games, not yet for games made with recent GameMaker versions. Three of six play and a fourth reaches its menu.
  It only covers bytecode games: 13 of the 19 owned GameMaker games are compiled, and no runner can play those.
- **FNA:** the strongest. Both games play at full speed. What stopped Salt and Sanctuary was around the game (Steam, SDL), not the game itself.
- **MonoGame:** works, but each new game has needed something. Two games are too few to promise more.
- Speed was never the problem. Games fail at starting, on missing functions, or on the screen and input around them.

## Issues

| # | Issue | Cause | State |
|---|---|---|---|
| 1 | Salt and Sanctuary stops at start | Our stand-in for Steam lacked 38 calls of that Steamworks version | Fixed in build 17 |
| 2 | The same game then crashes | It always picks SDL3 while the launcher had set up SDL2 | Fixed in build 17 |
| 3 | MonoGame games that come as a folder aren't recognised; Steam missing for .NET games | Only games packed into one file were handled | Fixed in build 17 |
| 4 | Solar 2 draws at 800x480 in a corner | It keeps its starting window size; why isn't known yet | Open |
| 5 | Solar 2 runs as a demo | It asks Steam whether the game is owned and the stand-in says no (read from its function names, not traced) | Open, needs a decision |
| 6 | Void War: black screen | A call to a function the runner can't find, early in the start | Open |
| 7 | MINDWAVE: can't choose | 77 functions missing, 20 of them hit before that question. Which one matters isn't known; it could also be input | Open |
| 8 | `gamemaker_check.py` found nothing missing for Void War | It lists functions by name and missed this one | Open |
| 9 | Test commands added two games twice | They named the same file by another path than PortHub does; PortHub itself doesn't | Fixed in build 17 |

## Plan

**Step 1: release what's fixed (issues 1 to 3, 9). Done 2026-12-23.** Axiom Verge and Cobalt Core were played again on the new code before it was
published as build 17. On the published build both start with their saves, and Salt and Sanctuary reaches its title. Celeste, which shares the changed Steam
stand-in, wasn't run again.

**Step 2: MonoGame screen size (4).** Find why the size isn't updated and fix it for every MonoGame game in the launcher, not for Solar 2 alone.

**Step 3: GameMaker's newer games (6 to 8).** First make the checker catch what Void War needs, so it can be trusted. Then add functions in the order games
hit them: Void War's, then what MINDWAVE uses before its first question. Offer general fixes to Butterscotch's authors.

**Step 4: a check that repeats itself.** One script that installs a build, starts each owned test game, and records whether it draws, reacts, saves and
restarts, its fps and its errors. Run it before every runner release, so one game's fix can't quietly break another.

**Step 5: say what to expect.** PortHub already refuses games that can't run. Add "might not work" when functions are missing, and mark a game verified only
after it has been played.

**Decision needed (5): owned or demo.** Proposal: PortHub passes on what the player's own Steam account says, so an owner gets the full game and everyone
else the demo. Never a fixed "yes".

## What may come up later

| Risk | What to do about it |
|---|---|
| Games move to compiled GameMaker, DirectX or XNA in an update | Already checked at Set up. Offer the Linux version where it uses FNA, as Salt and Sanctuary's does. Terraria is worth a look |
| Another Steamworks version lacks calls again | Collect the calls of all known versions once, instead of game by game |
| Games with their own native libraries (FMOD, video, physics) | `dotnet_check.py` lists them before setup; keep a table of what exists for Android |
| Shaders that don't compile on other graphics chips (VA-11's CRT filter already fails) | Test on Mali once that phone is paired, and on the Thor |
| Games that need a mouse or typing | Pointer mode per game. Typing a name works in Salt and Sanctuary, but its keyboard only opened at the first prompt |
| Saves in unexpected places | Check for every new game that saves land in `PortHub/<game>/Saves` and survive a restart |
| 64-bit-only phones | Both runners are 64-bit already; confirm on such a device |
| Changes in the projects our forks follow | Step 4's check before merging them |
| Two copies of each game take space (Salt and Sanctuary: 0.5 GB zip and 0.9 GB unpacked) | Let the launcher unpack once and drop the zip |
