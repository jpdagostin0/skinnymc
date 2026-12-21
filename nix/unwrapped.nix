{
  lib,
  stdenv,
  cmake,
  fetchFromGitHub,
  git,
  jdk17,
  ninja,
  scdoc,
  self,
  stripJavaArchivesHook,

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

  # The libraries cmake/Dependencies.cmake fetches (same revisions), built from source and linked statically
  deps = {
    wolfssl = fetchFromGitHub {
      owner = "wolfSSL";
      repo = "wolfssl";
      rev = "v5.9.6-stable";
      hash = "sha256-txM2aDdeGyOagZpu4cyCGb0jJ2NZF+M9D6LG24TFwz0=";
    };
    curl = fetchFromGitHub {
      owner = "curl";
      repo = "curl";
      rev = "curl-8_24_0";
      hash = "sha256-b6okQsMKJMxO/MCl2gUah+85T5S5d+8zIwpQivzN+Dg=";
    };
    miniz = fetchFromGitHub {
      owner = "richgel999";
      repo = "miniz";
      rev = "3.1.2";
      hash = "sha256-/MAJWZXZ+pbelFduGE75rK/x9qEzxSFEj8RJWe3JUv0=";
    };
    nlohmann-json = fetchFromGitHub {
      owner = "nlohmann";
      repo = "json";
      rev = "v3.12.0";
      hash = "sha256-cECvDOLxgX7Q9R3IE86Hj9JJUxraDQvhoyPDF03B2CY=";
    };
    tomlplusplus = fetchFromGitHub {
      owner = "marzer";
      repo = "tomlplusplus";
      rev = "v3.5.1";
      hash = "sha256-I10kkBxE5h052ZN2MfZVguk23XCxO/vQCeDkEXAcpto=";
    };
    ftxui = fetchFromGitHub {
      owner = "ArthurSonzogni";
      repo = "FTXUI";
      rev = "v7.0.3";
      hash = "sha256-hKdmzraAgKwvOGQXpglD9lm0465j92AAn2MhS9ZM4jA=";
    };
    cli11 = fetchFromGitHub {
      owner = "CLIUtils";
      repo = "CLI11";
      rev = "v2.7.2";
      hash = "sha256-lFMv7WH/Gv+lRjs9tH6QYk+E/QC39ndzvtYKwpGNkmg=";
    };
    stb = fetchFromGitHub {
      owner = "nothings";
      repo = "stb";
      rev = "21866938dc8288aec83f31bb02e655a0d3847cd7";
      hash = "sha256-M6vqFKPF58KoQwroSbJUJ+2acjCyx7Fv3TtUmy+imtI=";
    };
    libwebp = fetchFromGitHub {
      owner = "webmproject";
      repo = "libwebp";
      rev = "v1.6.0";
      hash = "sha256-7i4fGBTsTjAkBzCjVqXqX4n22j6dLgF/0mz4ajNA45U=";
    };
    doctest = fetchFromGitHub {
      owner = "doctest";
      repo = "doctest";
      rev = "v2.5.3";
      hash = "sha256-+/IEISqN9HdaCJ0udLVUitOUziLvF/D3POecZMoXuho=";
    };
  };
in

stdenv.mkDerivation {
  pname = "skinnymc-unwrapped";
  version = "13.0-unstable-${date}";

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../COPYING.md

      ../cmake
      ../libraries
      ../program_info
      ../src
      ../tests
    ];
  };

  nativeBuildInputs = [
    cmake
    git
    ninja
    jdk17
    scdoc
    stripJavaArchivesHook
  ];

  cmakeFlags = [
    (lib.cmakeBool "Launcher_FETCH_CURSEFORGE_API_KEY" false)
    (lib.cmakeFeature "Launcher_CURSEFORGE_API_KEY" curseforgeApiKey)
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_WOLFSSL" "${deps.wolfssl}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_CURL" "${deps.curl}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_MINIZ" "${deps.miniz}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON" "${deps.nlohmann-json}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS" "${deps.tomlplusplus}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_FTXUI" "${deps.ftxui}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_CLI11" "${deps.cli11}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_STB" "${deps.stb}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_LIBWEBP" "${deps.libwebp}")
    (lib.cmakeFeature "FETCHCONTENT_SOURCE_DIR_DOCTEST" "${deps.doctest}")
  ];

  doCheck = true;
  # the network tests need the internet, which the sandbox doesn't have
  checkPhase = ''
    runHook preCheck
    ./skinny_tests -tce="*[net]*"
    runHook postCheck
  '';

  meta = {
    description = "Small terminal Minecraft launcher (Prism Launcher's data format, no Qt)";
    longDescription = ''
      Keeps multiple, separate instances of Minecraft (each with their own
      mods, resource packs, saves, etc) from the terminal.
    '';
    homepage = "https://github.com/jpdagostin0/skinnymc";
    license = lib.licenses.gpl3Only;
    maintainers = [ ];
    mainProgram = "skinnymc";
    platforms = lib.platforms.linux ++ lib.platforms.darwin;
  };
}
