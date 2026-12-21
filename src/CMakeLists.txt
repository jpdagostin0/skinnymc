# Every module is a static library; dependencies point down only:
# core <- net <- meta <- instances <- game, content <- cli, tui
configure_file(core/BuildInfo.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/core/BuildInfo.h @ONLY)

set(SKINNY_WARNINGS -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
if(Launcher_WARNING_AS_ERROR)
    list(APPEND SKINNY_WARNINGS -Werror)
endif()

function(skinny_module name)
    cmake_parse_arguments(ARG "" "" "SOURCES;DEPENDS" ${ARGN})
    add_library(skinny_${name} STATIC ${ARG_SOURCES})
    target_include_directories(skinny_${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/generated)
    target_compile_options(skinny_${name} PRIVATE ${SKINNY_WARNINGS})
    target_link_libraries(skinny_${name} PUBLIC ${ARG_DEPENDS})
endfunction()

# the Java launcher and Java checker, embedded in the executable
set(SKINNY_JARS ${CMAKE_JAVA_TARGET_OUTPUT_DIR}/NewLaunch.jar ${CMAKE_JAVA_TARGET_OUTPUT_DIR}/NewLaunchLegacy.jar
                ${CMAKE_JAVA_TARGET_OUTPUT_DIR}/JavaCheck.jar)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedFiles.cpp
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedFiles.cpp
            "-DFILES=NewLaunch.jar=${CMAKE_JAVA_TARGET_OUTPUT_DIR}/NewLaunch.jar\\;NewLaunchLegacy.jar=${CMAKE_JAVA_TARGET_OUTPUT_DIR}/NewLaunchLegacy.jar\\;JavaCheck.jar=${CMAKE_JAVA_TARGET_OUTPUT_DIR}/JavaCheck.jar"
            -P ${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake
    DEPENDS ${SKINNY_JARS} NewLaunch NewLaunchLegacy JavaCheck ${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake
    VERBATIM)

skinny_module(core
    SOURCES
        core/Config.cpp core/Config.h
        core/Embedded.cpp core/Embedded.h ${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedFiles.cpp
        core/Fs.cpp core/Fs.h
        core/Hash.cpp core/Hash.h
        core/Ini.cpp core/Ini.h
        core/Job.cpp core/Job.h
        core/Json.cpp core/Json.h
        core/Log.h
        core/Paths.cpp core/Paths.h
        core/Platform.cpp core/Platform.h
        core/Process.cpp core/Process.h
        core/Result.h
        core/Version.cpp core/Version.h
        core/Zip.cpp core/Zip.h
    DEPENDS nlohmann_json::nlohmann_json wolfssl miniz)

skinny_module(net
    SOURCES net/Http.cpp net/Http.h
    DEPENDS skinny_core CURL::libcurl)

skinny_module(meta
    SOURCES
        meta/LaunchProfile.cpp meta/LaunchProfile.h
        meta/Meta.cpp meta/Meta.h
        meta/PackProfile.cpp meta/PackProfile.h
    DEPENDS skinny_net)

skinny_module(instances
    SOURCES
        instances/Instance.cpp instances/Instance.h
        instances/InstanceList.cpp instances/InstanceList.h
    DEPENDS skinny_meta)

skinny_module(game
    SOURCES
        game/Accounts.cpp game/Accounts.h
        game/Java.cpp game/Java.h
        game/Launch.cpp game/Launch.h
    DEPENDS skinny_instances)

skinny_module(content
    SOURCES
        content/Import.cpp content/Import.h
        content/Platforms.cpp content/Platforms.h
        content/Resources.cpp content/Resources.h
    DEPENDS skinny_instances tomlplusplus::tomlplusplus)

skinny_module(cli
    SOURCES cli/Cli.cpp cli/Cli.h
    DEPENDS skinny_game skinny_content)

skinny_module(tui
    SOURCES tui/Tui.cpp tui/Tui.h
    DEPENDS skinny_game skinny_content ftxui::component stb webp_decoder)

add_executable(skinnymc main.cpp)
target_compile_options(skinnymc PRIVATE ${SKINNY_WARNINGS})
target_link_libraries(skinnymc PRIVATE skinny_cli skinny_tui CLI11::CLI11)
install(TARGETS skinnymc)
