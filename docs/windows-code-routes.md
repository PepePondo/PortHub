# Windows games without a native version: the routes (V8.1 Gate 3 research, 2026-12-25)

Read on the projects' own pages and in our notes. Nothing was downloaded, built or measured for this, so speeds are the projects' own numbers.

## The routes

| Route | Fits | What stands in the way |
|---|---|---|
| **1. Static recompilation:** the game's x86 code is turned into C ahead of time and built for ARM | 32-bit and some 64-bit games that draw with Direct3D 9 | A port per game. The finished app holds the game's own code in translated form (see below). Direct3D 11 isn't covered by the public tools |
| **2. Box64 with our own Windows functions, no Wine** (`tools/hades-runner`; `tools/windows-runner` for GameMaker games with Direct3D 11) | 64-bit games that use few Windows functions | Each game needs its missing functions written. 32-bit games need Box32, which its author still calls experimental. Direct3D 11 needs DXVK on top: done for the Windows runner, with 1.10.3 |
| **3. Wine for ARM with FEX** | The most games, 32-bit too | A whole Windows layer to ship and keep up. GameNative builds Proton 11 for Android, marked for testing only. Without a container it still needs a screen, sound and controller link of our own. Shelved: native only |

Current versions: FEX 2612.1 (MIT), Box64 0.4.4 (MIT), Hangover 12.0-rc3 (LGPL-2.1), DXVK 3.2.1 (zlib). New DXVK needs Vulkan 1.3, so Adreno devices need Turnip and many Mali devices are out.

**Public tools for route 1:** [android-port-template](https://github.com/Plastiquewind/android-port-template) and its parts (GPL-3.0, like PortHub), from the maker of the Batman ports. Their numbers
come from a Snapdragon 865 with an Adreno 650, the same graphics chip as the Retroid Pocket 5.

**To decide before any port of our own by route 1:** the app contains the game's program, translated. PortHub's rule is that game files are never shipped. The Batman ports and proto-re work this way,
and PortHub only links to them. Ours would have to be built by each player from their own copy, which needs a PC, or stay private.

## Prototype (2009)

- Nothing to port: [proto-re](https://github.com/VinTeRuS/proto-re) does it by route 1 and is listed. Its author reports about 40 fps at 720p on an Adreno 735 and 38 to 46 fps on a Pixel 6.
- **Size of that work:** about 103,000 functions in a 20 MB engine file, and about 1 MB of tools and Windows functions written for it. The public history runs from the first tools on 2026-10-21 to released
  versions on 2026-10-25, then fixes for a month. Work done before it was public isn't visible.
- It has no license, so its code can't go into a port of ours.
- **Left for PortHub:** play it on the Retroid. That needs an owned copy (Steam 10150).

## Prototype 2 (2012)

- No port exists. It looks like a candidate for route 1: a 32-bit program, Direct3D 9, the same family of engine (`prototype2engine.dll`, 15.5 MB), the same kind of archives, Bink movies.
- **What it takes:** an owned copy (Steam 115320); a check whether its program is wrapped by copy protection, which PortHub won't remove; lifting the engine; the Windows functions, sound, movies and
  controls it uses; then the crashes, memory order faults and speed on real devices.
- **Risks:** one report says the 2025 Steam version crashes at start on Windows 10 and 11 because a file is missing from it, another that it starts under CrossOver. It asks more of the processor than the first game,
  which is already held back by it. The rule about shipping translated code (above) has to be settled first.
- **First step, if wanted:** look at an owned copy on the PC: copy protection, functions used, drawing calls. That shows whether it's worth starting.

## Fallout 4 (and New Vegas, Fallout 3): rebuilt source code

Read on 2026-12-25: [f4decomp.com](https://f4decomp.com), [f4_decomp](https://github.com/momusdigital/f4_decomp) and
[f4_decomp_exe](https://github.com/momusdigital/f4_decomp_exe). Nothing was downloaded or built.

- **What it is:** a community rewrote the code of Fallout 4 for PC, version 1.10.163, as C++ that compiles to the same bytes: 273,058 of 273,101 functions, finished on 2026-12-23. No game files are in it.
  The same people did [New Vegas](https://github.com/momusdigital/fnv_decomp) and [Fallout 3](https://github.com/momusdigital/f3_decomp) before.
- **What it isn't:** a port. Their tool puts the rebuilt functions into a copy of the player's own `Fallout4.exe`. It's still a 64-bit Windows program with Direct3D 11, tried only on Linux under Proton, and
  it crashed in three of their test runs while loading an area. No Android or ARM port of Fallout 4 was found.
- **What a port would take:** most functions sit alone, named after their address, each with its own copy of the types, and rely on the game's data being at fixed addresses. That has to become ordinary source
  that an ARM compiler accepts. Then Direct3D 11, sound, input, files and threads need Android versions, and the game has to fit a phone's memory and speed. Far more than Prototype 2 would take.
- **Rights:** their own work is CC0, which can't cover the game's code or the libraries rebuilt with it (Havok, Scaleform, NVIDIA's). PortHub doesn't copy or host any of it; the legal review
  has to come before any port of ours. They also need an executable without copy protection, which PortHub won't make.
- **New Vegas is ahead:** it's a smaller 32-bit Direct3D 9 game, and PortHub already lists two ports of it, OpenNevada and Impulse-FONV. Two more were found, neither added:
  [PopeyeP1ay's](https://github.com/PopeyeP1ay/Fallout-New-Vegas-Android) (6 stars, an APK based on Impulse-FONV, its changed source isn't public) and
  [Ace707-dev's](https://github.com/Ace707-dev/fallout-new-vegas-android-port) (1 star, source without a license, no APK, built on a PC from an unpacked executable).
- **Next:** look again for an ARM or Android port that grows out of f4_decomp. Until then, try the two New Vegas ports PortHub already lists.

## Recommendation

- Keep route 3 shelved. Use route 2 only for 64-bit games that need few Windows functions.
- For route 1, link to other people's ports for now. Prototype 2 is worth the first look only when the maintainer has a copy.
