# Mono for 64-bit Android

A trial for the Unity games that are 32-bit only (issue 23; plan and findings in `docs/backlog.md`). Unity ships Mono for 32-bit Android only;
`build.sh` builds the same Mono for arm64 from Unity's public source. Nothing in PortHub uses it yet.

## Build

On Linux (done on Ubuntu 24.04, in Docker) with `autoconf automake libtool libtool-bin pkg-config gettext bison make python3` and the Android NDK r27:

- `Unity-Technologies/mono`, branch `unity-2021.3-mbe`, commit `327211d7f29f5628582ac7962d97aee9db8d63ec`
- `Unity-Technologies/bdwgc`, commit `f0abb338ad0356f03e72f831460e061103157d4a`

```sh
NDK=/path/ndk MONO=/path/mono BDWGC=/path/bdwgc WORK=/path/work ./build.sh
```

The result is `libmono64.so`, 4.4 MB. Its source is under the MIT licence with some BSD parts; the notices must go with it if it's ever shipped.

## Test

`test/Test.cs` is a C# program for the parts a game leans on, `host.c` starts it, and `helper.c` stands in for `libmono-native`, which isn't built
yet. Compile `Test.cs` against a Unity 2021.3 game's own `mscorlib.dll`, `System.dll` and `System.Core.dll`, and `host.c` and `helper.c` with the
NDK, then from `adb shell`:

```sh
./host libmono64.so <folder with the three dlls> Test.exe libhelper.so
```
