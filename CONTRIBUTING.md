# Contributing to PortHub

Thanks for wanting to help! Bug reports, recipes, runner work, fixes and testing on devices we don't own are all welcome.

- **Found a bug?** See [Reporting bugs](README.md#reporting-bugs).
- **Made a port, or want to add a recipe?** See [Making your port work with PortHub](README.md#making-your-port-work-with-porthub).
- **Changing PortHub itself?** Read on.

## Ask first for the big things

Please open an issue before you put serious time into any of these, so you don't end up with work we can't take:

- a game that needs Box64, FEX, Wine or DXVK. PortHub is native first, so these are decided one game at a time. `tools/windows-runner` already covers 64-bit GameMaker games with Direct3D 11;
- a change to several runners at once, or to how Set up, saves or signing work;
- a new permission, online service or large dependency.

Small fixes and new runners don't need an issue. Send a new runner as its own pull request, with its source and one game that works on it.

## Keep pull requests small

- **One thing per pull request.** Faster downloads and a new game are two pull requests, even if you wrote them together.
- **Start from the current `main`,** and update your branch if it conflicts.
- **Leave out unrelated changes,** such as reformatting or files your tools changed along the way.
- **Write comments, READMEs and text in the app in English,** and leave out paths from your own computer.

Say what changed, why, and what you tested. If you measured something, include the numbers and the device.

## What we can't ship

- **Game files,** or anything made from them, such as converted assets or decompiled code.
- **Files from Unity, FMOD, Wwise or any other proprietary engine or SDK,** changed copies included. Unity's built-in shaders count too.
  Set up has to get them on the device, from the player's own copy or the maker's own download.
- **Anything that gets around copy protection or ownership checks.** PortHub never tells a game that the player owns
  something unless the store said so.
- **Keys, passwords, tokens or personal data,** including in logs and screenshots.

## Compiled files

PortHub is GPL-3.0, and nobody can review a binary by reading it. For every `.so`, `.dll`, `.jar` or `.apk` you add or change, the
pull request needs:

- its source in this repository, or a link to the exact upstream version plus your changes to it;
- the script or commands that build it, which have to work on another computer.

We build the files that go into a release ourselves. If you change the source of a binary that's already here, such as
`libunityprep.so` or the Hades runner, leave the rebuilt file out and mention that it needs a rebuild. Don't commit `.o` files or other
build leftovers.

## Credit other people's work

If you use someone else's code, mod, tool or library:

- check that its licence allows it and works with GPL-3.0. No licence means no permission, so ask the author and link their answer;
- add it to [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), and to `tools/licences.py` if it ships in the app;
- say in the pull request where it came from, even if you only adapted the idea.

## Don't break what people already have

- **Existing installs.** Players update PortHub and their games in place, so think about an app or folder made by an older
  version. If a file or setting is new, handle it being missing.
- **Older Android versions.** PortHub runs on Android 8 and up. Check `Build.VERSION.SDK_INT` before using anything newer. A missing
  method throws an `Error`, so `catch (Exception)` won't save you.
- **Other devices.** Adreno, Mali and Xclipse GPUs support different texture formats and Vulkan versions. Say which one you tested on.
- **Saves.** Losing someone's save is the worst thing we can do. Uploads stay off (`saves.upload`) until a save has gone from Android
  to the PC and back, and loaded on both.

## Adding a game or port

On top of the [recipe steps](README.md#adding-a-recipe):

- Port projects need public source, a clear licence and some track record.
- Test the full **Set up** in PortHub on a real device, from a fresh install. A separate test APK doesn't count.
- Leave out `verified`. We add it after testing on our own devices. Use `experimental` until then.
- Check where the game keeps its saves and settings, and that it works with a controller.

## Before you open it

```
./gradlew testDebugUnitTest
./gradlew lintDebug
```

If you changed recipes, also run `GITHUB_TOKEN=$(gh auth token) python3 tools/check_recipes.py`.

GitHub runs the tests, a release build and lint on every pull request. They don't open a game, so please say what you tried on a device, and
what you didn't. "Not tested on Mali" is useful to know and won't count against you.

Your contribution is released under PortHub's licence, [GPL-3.0](LICENSE).
