# Every module is a static library; dependencies point down only:
# core <- net <- meta <- instances <- game, content <- cli, tui
configure_file(core/BuildInfo.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/core/BuildInfo.h @ONLY)

set(SKINNY_WARNINGS -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
if(Launcher_WARNING_AS_ERROR)
    list(APPEND SKINNY_WARNINGS -Werror)
endif()

# A module is every .cpp/.h in its directory (so adding a file needs no edit here) plus EXTRA_SOURCES.
function(skinny_module name)
    cmake_parse_arguments(ARG "" "" "EXTRA_SOURCES;DEPENDS" ${ARGN})
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${name}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/${name}/*.h)
    add_library(skinny_${name} STATIC ${sources} ${ARG_EXTRA_SOURCES})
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
            "-DFILES=NewLaunch.jar=${CMAKE_JAVA_TARGET_OUTPUT_DIR}/NewLaunch.jar$<SEMICOLON>NewLaunchLegacy.jar=${CMAKE_JAVA_TARGET_OUTPUT_DIR}/NewLaunchLegacy.jar$<SEMICOLON>JavaCheck.jar=${CMAKE_JAVA_TARGET_OUTPUT_DIR}/JavaCheck.jar"
            -P ${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake
    DEPENDS ${SKINNY_JARS} NewLaunch NewLaunchLegacy JavaCheck ${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake
    VERBATIM)

skinny_module(core
    EXTRA_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedFiles.cpp
    DEPENDS nlohmann_json::nlohmann_json wolfssl miniz)

skinny_module(net
    DEPENDS skinny_core CURL::libcurl)

skinny_module(meta
    DEPENDS skinny_net)

skinny_module(instances
    DEPENDS skinny_meta)

skinny_module(game
    DEPENDS skinny_instances)

skinny_module(content
    DEPENDS skinny_instances tomlplusplus::tomlplusplus)

skinny_module(cli
    DEPENDS skinny_game skinny_content)

skinny_module(tui
    DEPENDS skinny_game skinny_content ftxui::component stb webp_decoder)

add_executable(skinnymc main.cpp)
target_compile_options(skinnymc PRIVATE ${SKINNY_WARNINGS})
target_link_libraries(skinnymc PRIVATE skinny_cli skinny_tui CLI11::CLI11)
install(TARGETS skinnymc)
