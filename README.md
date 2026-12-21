# SkinnyMC

A small terminal launcher for Minecraft. SkinnyMC started as a slimmed-down fork of
[Prism Launcher](https://github.com/PrismLauncher/PrismLauncher) and keeps its data format, but it is
**not** Prism Launcher and is not affiliated with or endorsed by the Prism Launcher project, so please don't
report SkinnyMC problems to them.

## What it is

- One executable, written in plain C++ (no Qt). The fully static build loads nothing at runtime: no shared
  libraries, only Java to run the game.
- Runs in the terminal; there is no GUI.
- Offline accounts, and accounts on Ely.by or any other authlib-injector server (Drasl, ...), played
  through the [Loki](https://github.com/unmojang/Loki) agent. No Microsoft accounts.
- Instances with Forge, NeoForge, Fabric, Quilt or LiteLoader through Prism's meta server; mods, resource
  packs and shader packs from Modrinth and CurseForge; Modrinth (`.mrpack`), CurseForge, Prism/MultiMC and
  packwiz modpack import; Java detection and download; the game log.
- Prism Launcher's data format (instance.cfg, mmc-pack.json, accounts.json, mod metadata), so an existing
  Prism, Fjord or SkinnyMC data directory keeps working.

## Usage

`skinnymc` lists your instances. Enter launches the selected one and shows its progress and game log. The
keys are shown at the bottom: n new instance, e edit, k kill the game, l the log, a next account, o add an
offline account, q quit. F10 opens a menu with everything else: import (a file or URL), modpack search and
install, rename, copy, delete, accounts and the global settings.

Editing an instance (e) has pages for mods, resource packs, shader packs, settings and the version (←/→ or
1–5). In the lists, i installs from Modrinth or CurseForge (the newest file that fits, with a mod's
dependencies; F2 switches the site), Enter or Space turns the selected file on or off, Delete removes it.
Settings has memory, Java (j lists the installed ones), JVM arguments and the window size; g goes back to the
global value. The version page changes the Minecraft version and mod loader.

Accounts (F10, u): a adds an offline account; y logs in on Ely.by (the default) or another authlib-injector
server, by its address. The password isn't saved, only the server's token, which is refreshed at each launch;
if it has expired, select the account and press l to log in again. Such accounts play through Loki, which is
downloaded from meta.unmojang.org the first time (an instance that has authlib-injector or Loki as a component
uses that instead).

Instances, mods, resource packs and search results have pictures: an instance shows its Minecraft version's
key art, a mod the icon in its jar, a resource pack its pack.png and a search result the project's logo. They
are real pictures in terminals with the kitty graphics protocol (kitty, Ghostty, WezTerm) and coloured blocks
elsewhere; `SKINNYMC_IMAGES=0` or `=kitty` overrides the detection.

Without the interface:

- `skinnymc --launch <instance> [--offline <name>] [--server <address> | --world <world>]` launches an
  instance and prints its log; Ctrl-C stops the game.
- `skinnymc --import <path or URL>` imports a modpack or instance. Optional mods are installed. Files
  CurseForge won't serve to other launchers are picked up from your Downloads folder; if any are missing,
  the import fails and lists where to get them.

The data directory is `~/.local/share/SkinnyMC` (or `$XDG_DATA_HOME/SkinnyMC`, `$SKINNYMC_DATA_DIR`, or
`--dir`). See `man skinnymc` for everything else.

## Building

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/skinnymc
```

You need CMake 3.25+, a C++23 compiler (GCC 14+ or Clang 18+), Ninja, git and a JDK for the bundled Java
helpers (they are compiled for Java 7, which JDK 17 still accepts; point CMake at it with
`-DJava_JAVAC_EXECUTABLE=/path/to/jdk17/bin/javac` if your default JDK is newer). Everything else is fetched
at configure time in pinned versions and linked statically: curl and wolfSSL (HTTPS), miniz (zip),
nlohmann/json, toml++, FTXUI (the interface), CLI11, stb_image and libwebp (pictures), and doctest for the
tests (`build/skinny_tests`). Offline builds can point `FETCHCONTENT_SOURCE_DIR_<NAME>` at local copies.
SkinnyMC is POSIX code; it is developed on Linux.

The design is described in [docs/ERD.md](docs/ERD.md).

## Fully static build (musl)

```sh
scripts/build-musl.sh
```

builds one executable with everything linked in, the C library (musl) included: it runs on any x86_64 Linux,
glibc or musl, with nothing installed but Java. Outside Alpine Linux the script sets up an Alpine root in
`~/.cache/skinnymc-musl` and builds in it with bubblewrap (no root rights needed); in an Alpine container it
builds directly. The binary ends up in `~/.cache/skinnymc-musl/home/build/skinnymc`. CMake's
`-DLauncher_STATIC_BUILD=ON` is what makes the link static.

## CurseForge

No CurseForge API key is committed. When none is given, configuring the build downloads Prism Launcher's
`CMakeLists.txt` and takes the key from it (`-DLauncher_FETCH_CURSEFORGE_API_KEY=OFF` turns this off). To use
your own key from <https://console.curseforge.com/>, configure with `-DLauncher_CURSEFORGE_API_KEY=<key>` or
set `FlameKeyOverride` in `skinnymc.cfg`. Offline builds (such as Nix's sandbox) get no key and have
CurseForge disabled.

## License

GPL-3.0-only, like Prism Launcher. See [LICENSE](LICENSE) and [COPYING.md](COPYING.md) for bundled
third-party code. The launcher icon is Prism Launcher's artwork under CC BY-SA 4.0
(see [program_info/LICENSE](program_info/LICENSE)).
