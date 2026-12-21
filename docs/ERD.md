# SkinnyMC without Qt: design

SkinnyMC is a terminal-only Minecraft launcher: offline and authlib-injector (Ely.by, Drasl) accounts, Prism Launcher's instance format. This
rewrite removes Qt. The program is plain C++23 and builds to one fully static executable (musl, see
`scripts/build-musl.sh`) that loads nothing at runtime: no shared libraries, no dlopen, no files besides the
user's data and the system's CA certificates.

The Qt version lives in git history (last commit with it: `56fb37e26`); `launcher/` stays in the tree as a
read-only reference until the rewrite replaces it, then it is deleted.

## Requirements

1. Data compatibility with Prism Launcher / the Qt SkinnyMC: same data directory layout, `instance.cfg`
   (QSettings INI), `mmc-pack.json`, `accounts.json` (offline entries, Fjord's AuthlibInjector entries), `skinnymc.cfg`, `instgroups.json`,
   Prism's `.index/*.pw.toml` mod metadata, `libraries/`, `assets/`, `meta/`. An existing data dir keeps working.
2. Instances: list, create (Minecraft version + optional loader: Forge, NeoForge, Fabric, Quilt, LiteLoader),
   rename, copy, delete, change versions/loader, per-instance settings (memory, Java, JVM args, window size).
3. Launch: resolve components through Prism's meta server, download libraries/client/assets/natives with hash
   checks, find or download a compatible Java, start the game through Prism's Java launcher (`NewLaunch.jar`,
   fed a launch script on stdin), capture and colour the log, kill. Join server / world on launch.
4. Content: mods, resource packs, shader packs per instance: list (name, version, icon from the jar or
   `pack.png`), enable/disable, delete, search + install from Modrinth and CurseForge (newest compatible file;
   required dependencies for mods), Prism-compatible metadata.
5. Import: `.mrpack`, CurseForge modpack zip, Prism/MultiMC instance zip, packwiz `pack.toml` URL; local path
   or URL. From the CLI (`-I`, positional args) and the TUI.
6. Accounts: offline, or logged in on an authlib-injector server (Ely.by by default) and played through the
   Loki agent (from meta.unmojang.org), like Fjord Launcher. Add, remove, pick the active one, log in again.
   Never a Microsoft login.
7. Terminal UI (FTXUI): everything above reachable by keyboard; plain single-letter keys shown in a footer;
   the terminal's own colours; pictures (instance key art, mod icons, search logos) through the kitty graphics
   protocol where supported, else half blocks; `SKINNYMC_IMAGES=0|kitty` overrides.
8. CLI without the UI: `--launch` (with `--server --world --profile --offline`), `--import`, `--dir`,
   `--help`, `--version`. Exit codes: 0 ok, 1 failure.
9. Builds: normal (glibc, dynamic libc allowed, every third-party library still static) and fully static musl.
   Linux first; keep code POSIX (macOS/BSD later), no Linux-only calls outside `core/Platform`.

## Stack (all pinned, built from source with FetchContent, linked statically)

| Library | Version | Use |
|---|---|---|
| curl | 8.24.0 | HTTP(S) |
| wolfSSL | 5.9.6 | TLS for curl; SHA-1/256/512 (wolfCrypt) |
| miniz | 3.1.2 | zip read/write (jars, mrpack, instance zips) |
| nlohmann/json | 3.12.0 | JSON |
| toml++ | 3.5.1 | packwiz / mods.toml / .pw.toml |
| FTXUI | 7.0.3 | terminal UI |
| stb_image | pinned commit | PNG/JPEG/GIF decoding |
| libwebp | 1.6.0 | WebP decoding (most Modrinth logos) |
| doctest | 2.5.3 | unit tests |

The Java launcher (`libraries/launcher` → `NewLaunch.jar`) and `JavaCheck.jar` are still built with a JDK
and EMBEDDED in the executable (`src/core/Embedded.h`); they are written to `<data>/cache/jars/` when needed.

## Layout

    CMakeLists.txt            top-level build (options, dependencies, targets)
    cmake/Dependencies.cmake  FetchContent declarations
    src/main.cpp              argument parsing, dispatch to cli/ or tui/
    src/core/                 Result, Job, Paths, Ini, Config, Fs, Hash, Json, Version, Zip, Platform, Log, Embedded
    src/net/                  Http (curl + wolfSSL)
    src/meta/                 Prism meta client, PackProfile (mmc-pack.json), component resolution, LaunchProfile,
                              game file downloads (libraries, assets, natives, client jar)
    src/instances/            Instance (settings with Prism's overrides), InstanceList, groups, creation
    src/game/                 Java (find, check, download), Accounts, Launch (script, process, log levels)
    src/content/              local resources (scan, metadata, icons, enable/disable/delete), Modrinth + CurseForge
                              (search, versions, install with dependencies, .pw.toml), Import (mrpack, CF zip,
                              Prism zip, packwiz)
    src/tui/                  FTXUI screens, images (kitty / half blocks), image cache, version key art
    src/cli/                  headless launch / import
    tests/                    doctest unit tests: <module>_test.cpp (picked up automatically), data in tests/testdata;
                              tests/qt-reference/ = the old Qt tests, reference only

Every module is a static library target (`skinny_core`, `skinny_net`, `skinny_meta`, `skinny_instances`,
`skinny_game`, `skinny_content`, `skinny_cli`, `skinny_tui`) built from every `.cpp`/`.h` in its directory (no
CMake edit to add a file) and linked into `skinnymc`. Dependencies point down only:
core ← net ← meta ← instances ← game, content ← cli, tui. Import (modpacks) lives in content because CurseForge
packs need its API.

## Conventions (fixed; not up for local reinterpretation)

- C++23, `-Wall -Wextra -Werror` (`Launcher_WARNING_AS_ERROR=ON`). Namespace = module (`core::`, `net::`,
  `meta::`, `game::`, `instances::`, `content::`, `tui::`, `cli::`). Files `PascalCase.{h,cpp}`, one main class or
  topic per file, `#pragma once`, `// SPDX-License-Identifier: GPL-3.0-only` first line.
- Errors: `core::Result<T>` (= `std::expected<T, std::string>`), `core::Status` (= `Result<void>`). Messages are
  full sentences for the user ("Couldn't download Sodium: 404 Not Found."). No exceptions across module
  boundaries; catch nlohmann/toml++ exceptions inside the module.
- Strings are UTF-8 `std::string`; paths `std::filesystem::path`. No `using namespace std`.
- Long work runs on worker threads and reports through a `core::Job&` (steps, log lines, progress,
  cancellation). Blocking APIs only; the UI runs them on `std::jthread`s. Nothing blocks the UI thread.
- Shared mutable state (caches) is guarded by a mutex inside the module that owns it.
- No comment separators like `// --- x ---`; split such sections into their own files.
- Use libraries for parsing/formats (JSON, TOML, zip, images, HTTP); don't hand-roll them.

## Contracts

The headers in `src/*/` ARE the contract and are frozen: implement them, don't change signatures. If one is
wrong, report it; the integrator changes it for everybody. Each header documents behaviour. Summary:

- `core::Job` – thread-safe progress sink: `step(key, text)` (one line per key, updated in place),
  `log(level, text)`, `progress(done, total)`, `cancelled()`; a `Job` forwards events to a callback the UI/CLI
  sets. `Job::child(prefix)` for nested work.
- `core::paths` – data dir: `--dir`, else `$SKINNYMC_DATA_DIR`, else `$XDG_DATA_HOME/SkinnyMC`
  (`~/.local/share/SkinnyMC`). Subdirectories as Prism.
- `core::Ini` – QSettings-compatible INI (`[General]` section, QSettings escaping) for `instance.cfg` and
  `skinnymc.cfg`; keeps unknown keys on save.
- `core::Config` – typed get/set with defaults over an `Ini`; `instances::Instance::setting()` layers instance
  overrides over global settings exactly like Prism (`Override*` group flags).
- `net::Http` – `get`, `getJson`, `cachedGet` (ETag/Last-Modified revalidation, offline fallback),
  `downloadAll` (parallel, hash-checked, resumable-by-skip, temp file + rename).
- `meta` – `versions(uid)`, `versionFile(uid, version)`, `PackProfile`, `resolve()`, `LaunchProfile`,
  `downloadGameFiles()`.
- `game` – `java::find/check/pickFor/download`, `accounts::*`, `launch::start()` → `GameProcess`.
- `instances` – `InstanceList`, `Instance`, `create()`, `import()`.
- `content` – `scan()`, `setEnabled()`, `remove()`, `icon()`, `search()`, `versions()`, `install()`.

## Testing

- Unit tests with doctest per module (`ctest`). Network tests are tagged `[net]` and may hit the real services.
- End to end: `build/skinnymc -d <scratch data dir> --launch <id>` must reach "Setting user:" in the log.
  Run the game ONLY without a display: `env -u DISPLAY WAYLAND_DISPLAY=skinny-none` (unsetting WAYLAND_DISPLAY is not enough: GLFW falls back to wayland-0; it then fails after start-up,
  which is fine). Never open windows on the user's desktop.
- The TUI: detached tmux with a fresh `-L` socket, `TERM=xterm-256color`, rendered with `scripts/tmuxshot.py`.
- A copy of a real data dir for tests: `/home/jp/.cache/slimtest-create` (copy it; don't modify the original).
