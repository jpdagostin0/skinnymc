# Third-party libraries: pinned, built from source, linked statically. Offline builds can point
# FETCHCONTENT_SOURCE_DIR_<NAME> at local checkouts.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

function(skinny_fetch name repository tag)
    FetchContent_Declare(${name} GIT_REPOSITORY ${repository} GIT_TAG ${tag} GIT_SHALLOW TRUE EXCLUDE_FROM_ALL SYSTEM ${ARGN})
endfunction()

# wolfSSL: TLS for curl, hashes for us. Alternate chains: servers behind Google Trust Services send a
# cross-signed root, which needs them.
set(WOLFSSL_EXAMPLES no CACHE STRING "" FORCE)
set(WOLFSSL_CRYPT_TESTS no CACHE STRING "" FORCE)
set(WOLFSSL_SNI yes CACHE STRING "" FORCE)
set(WOLFSSL_ALPN yes CACHE STRING "" FORCE)
set(WOLFSSL_TLSX yes CACHE STRING "" FORCE)
set(WOLFSSL_CURVE25519 yes CACHE STRING "" FORCE)
set(WOLFSSL_OPENSSLEXTRA yes CACHE STRING "" FORCE)
set(WOLFSSL_MD5 yes CACHE STRING "" FORCE)
set(WOLFSSL_INSTALL no CACHE STRING "" FORCE)
add_compile_definitions(WOLFSSL_ALT_CERT_CHAINS)
skinny_fetch(wolfssl https://github.com/wolfSSL/wolfssl.git v5.9.6-stable)
FetchContent_MakeAvailable(wolfssl)

# curl, HTTP(S) only, on wolfSSL
set(WOLFSSL_INCLUDE_DIR ${wolfssl_SOURCE_DIR} ${wolfssl_BINARY_DIR})
set(WOLFSSL_LIBRARY wolfssl)
set(CURL_USE_WOLFSSL ON)
set(CURL_USE_OPENSSL OFF)
set(CURL_USE_LIBPSL OFF)
set(CURL_USE_LIBSSH2 OFF)
set(CURL_BROTLI OFF)
set(CURL_ZSTD OFF)
set(CURL_ZLIB OFF)
set(USE_NGHTTP2 OFF)
set(USE_LIBIDN2 OFF)
set(CURL_DISABLE_LDAP ON)
set(HTTP_ONLY ON)
set(BUILD_CURL_EXE OFF)
set(BUILD_LIBCURL_DOCS OFF)
set(BUILD_MISC_DOCS OFF)
set(ENABLE_CURL_MANUAL OFF)
set(CURL_ENABLE_EXPORT_TARGET OFF)
set(_skinny_testing ${BUILD_TESTING})
set(BUILD_TESTING OFF)
skinny_fetch(curl https://github.com/curl/curl.git curl-8_24_0)
FetchContent_MakeAvailable(curl)
set(BUILD_TESTING ${_skinny_testing})

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
skinny_fetch(miniz https://github.com/richgel999/miniz.git 3.1.2)
FetchContent_MakeAvailable(miniz)

set(JSON_Install OFF CACHE BOOL "" FORCE)
skinny_fetch(nlohmann_json https://github.com/nlohmann/json.git v3.12.0)
FetchContent_MakeAvailable(nlohmann_json)

skinny_fetch(tomlplusplus https://github.com/marzer/tomlplusplus.git v3.5.1)
FetchContent_MakeAvailable(tomlplusplus)

set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
skinny_fetch(ftxui https://github.com/ArthurSonzogni/FTXUI.git v7.0.3)
FetchContent_MakeAvailable(ftxui)

skinny_fetch(cli11 https://github.com/CLIUtils/CLI11.git v2.7.2)
FetchContent_MakeAvailable(cli11)

# stb_image (PNG, JPEG, GIF) – header only, no CMake project
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7
    SOURCE_SUBDIR none EXCLUDE_FROM_ALL SYSTEM)
FetchContent_MakeAvailable(stb)
add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${stb_SOURCE_DIR})

# libwebp's decoder: most Modrinth logos are WebP
set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
foreach(tool CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO LIBWEBPMUX WEBPMUX EXTRAS)
    set(WEBP_BUILD_${tool} OFF CACHE BOOL "" FORCE)
endforeach()
skinny_fetch(libwebp https://github.com/webmproject/libwebp.git v1.6.0)
FetchContent_MakeAvailable(libwebp)
add_library(webp_decoder INTERFACE)
target_link_libraries(webp_decoder INTERFACE webpdecoder)
target_include_directories(webp_decoder SYSTEM INTERFACE ${libwebp_SOURCE_DIR}/src)

if(BUILD_TESTING)
    skinny_fetch(doctest https://github.com/doctest/doctest.git v2.5.3)
    FetchContent_MakeAvailable(doctest)
endif()
