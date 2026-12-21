cmake_minimum_required(VERSION 3.25)

project(SkinnyMC LANGUAGES C CXX)

if("${CMAKE_SOURCE_DIR}" STREQUAL "${CMAKE_BINARY_DIR}")
    message(FATAL_ERROR "Build in a separate directory, e.g. cmake -B build")
endif()

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})
set(CMAKE_JAVA_TARGET_OUTPUT_DIR ${PROJECT_BINARY_DIR}/jars)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(BUILD_SHARED_LIBS OFF)

set(Launcher_VERSION_NAME "13.0.0")
set(Launcher_META_URL "https://meta.prismlauncher.org/v1/" CACHE STRING "Prism Launcher meta server")
option(Launcher_WARNING_AS_ERROR "Treat compiler warnings as errors" OFF)
option(Launcher_LTO "Link-time optimization for release builds" ON)
option(BUILD_TESTING "Build the unit tests" ON)

# One self-contained executable: the C library linked in too (meant for musl, see scripts/build-musl.sh)
option(Launcher_STATIC_BUILD "Link everything statically, including the C library" OFF)
if(Launcher_STATIC_BUILD)
    set(CMAKE_FIND_LIBRARY_SUFFIXES .a)
    add_link_options(-static)
endif()

if(Launcher_LTO AND CMAKE_BUILD_TYPE MATCHES "Release|MinSizeRel")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()
add_compile_options(-ffunction-sections -fdata-sections)
add_link_options(-Wl,--gc-sections)

include(CurseForgeKey)
include(GetGitRevisionDescription)
get_git_head_revision(Launcher_GIT_REFSPEC Launcher_GIT_COMMIT)

include(Dependencies)

find_package(Java 1.7 REQUIRED COMPONENTS Development)
add_subdirectory(libraries/launcher)
add_subdirectory(libraries/javacheck)

add_subdirectory(src)
add_subdirectory(program_info)

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
