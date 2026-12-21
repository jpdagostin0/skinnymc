{
  lib,
  stdenv,
  cmake,
  cmark,
  ftxui,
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

  # Ensure that instance shortcuts point to our final wrapper, rather than this unwrapped version
  postPatch = ''
    substituteInPlace launcher/minecraft/ShortcutUtils.cpp \
      --replace-fail 'QApplication::applicationFilePath()' 'QProcessEnvironment::systemEnvironment().value("NIX_LAUNCHER_WRAPPER", "${placeholder "out"}/bin/skinnymc")'
  '';

  nativeBuildInputs = [
    cmake
    ninja
    kdePackages.extra-cmake-modules
    pkg-config
    jdk17
    stripJavaArchivesHook
  ];

  buildInputs = [
    cmark
    kdePackages.qtbase
    ftxui
    libarchive
    tomlplusplus
    zlib
  ];

  cmakeFlags = [
    # downstream branding
    (lib.cmakeFeature "Launcher_BUILD_PLATFORM" "nixpkgs")
  ]
  ++ lib.optionals stdenv.hostPlatform.isDarwin [
    # we wrap our binary manually
    (lib.cmakeFeature "INSTALL_BUNDLE" "nodeps")
    (lib.cmakeFeature "CMAKE_INSTALL_PREFIX" "${placeholder "out"}/Applications/")
  ];

  doCheck = true;

  dontWrapQtApps = true;

  meta = {
    description = "Small Minecraft launcher (slimmed-down Prism Launcher fork)";
    longDescription = ''
      Keeps multiple, separate instances of Minecraft (each with their own
      mods, resource packs, saves, etc) with a minimal GUI and a terminal UI.
    '';
    homepage = "https://github.com/jpdagostin0/skinnymc";
    license = lib.licenses.gpl3Only;
    maintainers = [ ];
    mainProgram = "skinnymc";
    platforms = lib.platforms.linux ++ lib.platforms.darwin;
  };
}
