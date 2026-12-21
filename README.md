# SkinnyMC

A small Minecraft launcher. SkinnyMC is a slimmed-down fork of
[Prism Launcher](https://github.com/PrismLauncher/PrismLauncher). It is **not** Prism Launcher and is
not affiliated with or endorsed by the Prism Launcher project, so please don't report SkinnyMC
problems to them.

## What's different

- Offline accounts only.
- A plain instance list with a fixed instance toolbar, the system Qt style and one tinted icon atlas.
- Instance settings open as a sub-window of the main window.
- A terminal interface: `skinnymc --tui`.
- Removed: Microsoft login, skins, news, the updater, themes and cat packs, translations, instance
  icons and groups, FTB/ATLauncher/Technic, paste upload, profilers, game-time tracking and most
  launch workarounds.

Kept: Fabric, Forge, NeoForge and Quilt; Modrinth and CurseForge mods and modpacks; worlds,
resource packs and shader packs; Java management; the game console.

## CurseForge

CurseForge requires derivative works to use their own API key, so none is bundled. Get a key at
<https://console.curseforge.com/> and enter it in Settings > APIs, or configure the build with
`-DLauncher_CURSEFORGE_API_KEY=<key>`.

## Building

```sh
git submodule update --init libraries/libnbtplusplus
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/skinnymc
```

Dependencies: Qt 6.8+ (Core, Widgets, Concurrent, Network, Svg),
cmark, libarchive, tomlplusplus, zlib, extra-cmake-modules, FTXUI (fetched at configure time if not installed), and a JDK 17 for the bundled Java
helpers. Newer JDKs reject their `-source 7`; point CMake at JDK 17 with
`-DJava_JAVAC_EXECUTABLE=/path/to/jdk17/bin/javac` if needed.

## Terminal interface

`skinnymc --tui` lists your instances in the terminal. Enter launches the selected instance and
shows its download progress and game log; `l` opens the log, `k` kills the game, `a` switches to
the next account, `n` adds an offline account and `q` quits. It shares the data directory with
the GUI, so only one of them can run at a time.

## License

GPL-3.0-only, like Prism Launcher. See [LICENSE](LICENSE) and [COPYING.md](COPYING.md) for bundled
third-party code. The launcher icon is Prism Launcher's artwork under CC BY-SA 4.0
(see [program_info/LICENSE](program_info/LICENSE)).
