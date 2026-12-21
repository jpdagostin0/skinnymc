{
  lib,
  stdenv,
  cmake,
  fetchFromGitHub,
  meson,
  stb,
  jdk17,
  kdePackages,
  libnbtplusplus,
  ninja,
  pkg-config,
  self,
  stripJavaArchivesHook,
  tomlplusplus,
  zlib,
  libarchive,

  # The Nix sandbox has no network, so the build can't fetch a CurseForge key itself.
  # Without one, CurseForge is disabled unless FlameKeyOverride is set in skinnymc.cfg.
  curseforgeApiKey ? "",
}:

let
  date =
    let
      # YYYYMMDD
      date' = lib.substring 0 8 self.lastModifiedDate;
      year = lib.substring 0 4 date';
      month = lib.substring 4 2 date';
      date = lib.substring 6 2 date';
    in
    if (self ? "lastModifiedDate") then
      lib.concatStringsSep "-" [
        year
        month
        date
      ]
    else
      "unknown";

  # Tui Widgets and its dependencies, built statically by cmake/TuiWidgets.cmake (same revisions)
  termpaint = fetchFromGitHub {
    owner = "termpaint";
    repo = "termpaint";
    rev = "773b344fd6997c8c3ae1e7d83bd081e652e28f10";
    hash = "sha256-34uVWM3ao6JNJuIKKFfQGPUxNe0TijHqBSPBnTwRp0M=";
  };
  posixsignalmanager = fetchFromGitHub {
    owner = "textshell";
    repo = "posixsignalmanager";
    rev = "6fa40e48380d1179fcd6f5175b8bc9fb1e2a455d";
    hash = "sha256-5oU14xLXAAOuOz3s+9e9tOyu2xSMcrNotG3k3L/ghGY=";
  };
  tuiwidgets = fetchFromGitHub {
    owner = "tuiwidgets";
    repo = "tuiwidgets";
    rev = "37cb81f94b95d5797415d4c3b0dd575f2ac4e686";
    hash = "sha256-DN/Ky5SvrOdGgXDICTb1vlgAaHO+rln6LXAlkoVKywA=";
  };
  libwebp = fetchFromGitHub {
    owner = "webmproject";
    repo = "libwebp";
    rev = "v1.6.0";
    hash = "sha256-7i4fGBTsTjAkBzCjVqXqX4n22j6dLgF/0mz4ajNA45U=";
  };
in

stdenv.mkDerivation {
  pname = "skinnymc-unwrapped";
  version = "12.0-unstable-${date}";

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../COPYING.md

      ../buildconfig
      ../cmake
      ../launcher
      ../libraries
      ../program_info
      ../tests
    ];
  };

  postUnpack = ''
    rm -rf source/libraries/libnbtplusplus
    ln -s ${libnbtplusplus} source/libraries/libnbtplusplus
  '';

  nativeBuildInputs = [
    cmake
    meson
    ninja
    kdePackages.extra-cmake-modules
    pkg-config
    jdk17
    stripJavaArchivesHook
  ];

  buildInputs = [
    kdePackages.qtbase
    stb
    libarchive
    tomlplusplus
    zlib
  ];

  cmakeFlags = [
    # downstream branding
    (lib.cmakeFeature "Launcher_BUILD_PLATFORM" "nixpkgs")
    (lib.cmakeBool "Launcher_FETCH_CURSEFORGE_API_KEY" false)
    (lib.cmakeFeature "Launcher_CURSEFORGE_API_KEY" curseforgeApiKey)
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_TERMPAINT" "${termpaint}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_POSIXSIGNALMANAGER" "${posixsignalmanager}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_TUIWIDGETS" "${tuiwidgets}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_LIBWEBP" "${libwebp}")
  ]
  ++ lib.optionals stdenv.hostPlatform.isDarwin [
    # we wrap our binary manually
    (lib.cmakeFeature "INSTALL_BUNDLE" "nodeps")
    (lib.cmakeFeature "CMAKE_INSTALL_PREFIX" "${placeholder "out"}/Applications/")
  ];

  doCheck = true;

  dontWrapQtApps = true;
  # meson only builds the Tui Widgets libraries from inside CMake
  dontUseMesonConfigure = true;

  meta = {
    description = "Small Minecraft launcher (slimmed-down Prism Launcher fork)";
    longDescription = ''
      Keeps multiple, separate instances of Minecraft (each with their own
      mods, resource packs, saves, etc) from the terminal.
    '';
    homepage = "https://github.com/jpdagostin0/skinnymc";
    license = lib.licenses.gpl3Only;
    maintainers = [ ];
    mainProgram = "skinnymc";
    platforms = lib.platforms.linux ++ lib.platforms.darwin;  # termpaint is POSIX only
  };
}
