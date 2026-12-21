# SkinnyMC

A small Minecraft launcher. SkinnyMC is a slimmed-down fork of
[Prism Launcher](https://github.com/PrismLauncher/PrismLauncher). It is **not** Prism Launcher and is
not affiliated with or endorsed by the Prism Launcher project, so please don't report SkinnyMC
problems to them.

## What's different

- Runs in the terminal; there is no GUI. Only Qt Core, Network and Concurrent are linked.
- Offline accounts only.
- Removed: Microsoft login, skins, news, the updater, themes, translations, instance icons and
  groups, FTB/ATLauncher/Technic, paste upload, profilers, game-time tracking, shortcuts, the mod
  updater and browser, pack export, pre-1.6 texture packs and most launch workarounds.

Kept: Fabric, Forge, NeoForge and Quilt; Modrinth and CurseForge modpack import; worlds, mods,
resource packs and shader packs in instance folders; Java management; the game log.

## CurseForge

No CurseForge API key is committed. When none is given, configuring the build downloads Prism Launcher's
`CMakeLists.txt` and takes the key from it (`-DLauncher_FETCH_CURSEFORGE_API_KEY=OFF` turns this off). To use your own
key from <https://console.curseforge.com/>, configure with `-DLauncher_CURSEFORGE_API_KEY=<key>` or set `FlameKeyOverride`
in `skinnymc.cfg`. Offline builds (such as Nix's sandbox) get no key and have CurseForge disabled.

## Building

```sh
git submodule update --init libraries/libnbtplusplus
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/skinnymc
```

Dependencies: Qt 6.8+ (Core, Concurrent, Network),
libarchive, tomlplusplus, zlib, extra-cmake-modules, stb (fetched at configure time if not installed), meson and
pkg-config, and a JDK 17 for the bundled Java helpers. The terminal interface uses [Tui Widgets](https://tuiwidgets.namepad.de/)
with termpaint and PosixSignalManager, and libwebp's decoder for icons; the build fetches pinned versions and
links them statically. They are POSIX
only, so SkinnyMC builds for Linux, macOS and the BSDs. Newer JDKs reject their `-source 7`; point CMake at JDK 17 with
`-DJava_JAVAC_EXECUTABLE=/path/to/jdk17/bin/javac` if needed.

## Usage

`skinnymc` lists your instances. Enter launches the selected instance and shows its download
progress and game log. The keys are shown at the bottom: n creates an instance, e edits it, k kills the
game, l shows only the log (Esc goes back), a switches to the next account, o adds an offline account and
q quits. F10 opens a menu with the same commands.

Editing an instance (e) has tabs for mods, resource packs, shader packs and settings (←/→ or 1–4). In the
lists, i installs from Modrinth or CurseForge (the newest file that fits, with a mod's dependencies),
Space or Enter turns the selected file on or off and d deletes it. Settings has the name, memory, Java,
JVM arguments, the Minecraft version and mod loader, and deleting the instance.

Instances, mods, resource packs and search results have icons: an instance shows its Minecraft version's key
art, a mod the icon in its jar, a resource pack its pack.png and a search result the project's logo.

Creating an instance: pick a Minecraft version (Alt-V filters, Alt-S shows snapshots), a mod loader
(its newest compatible version is used) and a name, then Enter. The dialog shows each version's key art:
as a real picture in terminals with the kitty graphics protocol (kitty, Ghostty, WezTerm), otherwise
drawn with coloured blocks. `SKINNYMC_IMAGES=0` or `=kitty` overrides the detection.

Without the interface:

- `skinnymc --launch <instance> [--offline <name>] [--server <address> | --world <world>]` launches
  an instance and prints its log; the exit status says whether the launch worked.
- `skinnymc --import <path or URL>` imports a Modrinth (`.mrpack`), CurseForge or Prism/MultiMC zip.
  Optional mods are installed. Files CurseForge won't serve to other launchers are picked up from
  your Downloads folder; if any are missing, the import fails and lists where to get them.

## Static build (no Qt at runtime)

`scripts/build-static-qt.sh` downloads Qt's qtbase source (checksum verified) and builds a static Qt with only
Core, Network and Concurrent, with unused features off (GUI, D-Bus, ICU, time zones, extra calendars, the
public-suffix list, …). Then point CMake at it:

```sh
scripts/build-static-qt.sh                     # installs to ~/.cache/skinnymc-qt/static
cmake -S . -B build-static -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
      -DCMAKE_PREFIX_PATH=$HOME/.cache/skinnymc-qt/static
cmake --build build-static
```

The result is one ~10 MB binary (stripped) that needs no Qt libraries; HTTPS still uses the system's
libssl. Don't add `-ltcg` to the Qt build: LTO across Qt broke regular-expression matching at runtime.

## Fully static build (musl)

```sh
scripts/build-musl.sh
```

builds one executable with everything linked in, the C library (musl) and OpenSSL included: it runs on any
x86_64 Linux, glibc or musl, with nothing installed but Java. Outside Alpine Linux the script sets up an Alpine
root in `~/.cache/skinnymc-musl` and builds in it with bubblewrap (no root rights needed); in an Alpine
container it builds directly. The binary ends up in `~/.cache/skinnymc-musl/home/build/skinnymc`. CMake's
`-DLauncher_STATIC_BUILD=ON` is what makes the link static.

## License

GPL-3.0-only, like Prism Launcher. See [LICENSE](LICENSE) and [COPYING.md](COPYING.md) for bundled
third-party code. The launcher icon is Prism Launcher's artwork under CC BY-SA 4.0
(see [program_info/LICENSE](program_info/LICENSE)).
