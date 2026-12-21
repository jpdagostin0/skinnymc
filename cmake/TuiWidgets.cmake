# Tui Widgets (terminal widgets for Qt) with termpaint and PosixSignalManager, built as static libraries by their
# own meson builds. Sources are pinned; set FETCHCONTENT_SOURCE_DIR_<NAME> to use local copies (e.g. for offline builds).
include(ExternalProject)
include(FetchContent)

find_program(MESON_EXECUTABLE meson REQUIRED)
find_program(NINJA_EXECUTABLE ninja REQUIRED)

FetchContent_Declare(termpaint GIT_REPOSITORY https://github.com/termpaint/termpaint.git
    GIT_TAG 773b344fd6997c8c3ae1e7d83bd081e652e28f10 SOURCE_SUBDIR none)
FetchContent_Declare(posixsignalmanager GIT_REPOSITORY https://github.com/textshell/posixsignalmanager.git
    GIT_TAG 6fa40e48380d1179fcd6f5175b8bc9fb1e2a455d SOURCE_SUBDIR none)
FetchContent_Declare(tuiwidgets GIT_REPOSITORY https://github.com/tuiwidgets/tuiwidgets.git
    GIT_TAG 37cb81f94b95d5797415d4c3b0dd575f2ac4e686 SOURCE_SUBDIR none)
FetchContent_MakeAvailable(termpaint posixsignalmanager tuiwidgets)

# meson must use the same Qt as CMake (a static Qt has other features than the system one): pkg-config only sees the
# libraries built here and a Qt6Core.pc written for CMake's Qt.
set(TUI_PREFIX "${CMAKE_BINARY_DIR}/tuiwidgets")
get_target_property(TUI_QT_INCLUDES Qt6::Core INTERFACE_INCLUDE_DIRECTORIES)
get_target_property(TUI_MOC Qt6::moc IMPORTED_LOCATION)
get_target_property(TUI_QMAKE Qt6::qmake IMPORTED_LOCATION)
list(TRANSFORM TUI_QT_INCLUDES PREPEND "-I")
list(JOIN TUI_QT_INCLUDES " " TUI_QT_CFLAGS)
cmake_path(GET TUI_MOC PARENT_PATH TUI_QT_LIBEXEC)
cmake_path(GET TUI_QMAKE PARENT_PATH TUI_QT_BIN)
file(MAKE_DIRECTORY "${TUI_PREFIX}/include" "${TUI_PREFIX}/bin")
file(WRITE "${TUI_PREFIX}/lib/pkgconfig/Qt6Core.pc" "bindir=${TUI_QT_BIN}\nlibexecdir=${TUI_QT_LIBEXEC}\n\nName: Qt6 Core\n"
    "Description: Qt Core module\nVersion: ${Qt6Core_VERSION}\nLibs:\nCflags: ${TUI_QT_CFLAGS} -DQT_CORE_LIB\n")
# per-function sections let the linker drop the widgets SkinnyMC doesn't use
set(TUI_ENV ${CMAKE_COMMAND} -E env "PKG_CONFIG_LIBDIR=${TUI_PREFIX}/lib/pkgconfig" "CC=${CMAKE_C_COMPILER}" "CXX=${CMAKE_CXX_COMPILER}"
    "CFLAGS=-ffunction-sections -fdata-sections" "CXXFLAGS=-ffunction-sections -fdata-sections")
set(TUI_MESON_ARGS --prefix=${TUI_PREFIX} --libdir=lib --default-library=static --buildtype=release -Dtests=false)

# tui_meson_project(<name> LIBS <static libs it installs> [ARGS <meson options>] [TARGETS <ninja targets>] [DEPENDS <targets>])
function(tui_meson_project name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "LIBS;ARGS;TARGETS;DEPENDS")
    list(TRANSFORM arg_LIBS PREPEND "${TUI_PREFIX}/lib/")
    ExternalProject_Add(${name}
        SOURCE_DIR "${${name}_SOURCE_DIR}"
        CONFIGURE_COMMAND ${TUI_ENV} ${MESON_EXECUTABLE} setup <BINARY_DIR> <SOURCE_DIR> ${TUI_MESON_ARGS} ${arg_ARGS}
        BUILD_COMMAND ${NINJA_EXECUTABLE} -C <BINARY_DIR> ${arg_TARGETS}
        INSTALL_COMMAND ${MESON_EXECUTABLE} install -C <BINARY_DIR> --no-rebuild --quiet
        BUILD_BYPRODUCTS ${arg_LIBS}
        DEPENDS ${arg_DEPENDS})
endfunction()

# termpaint's tty rescue helper is built without a libc; its default way doesn't compile against musl headers, the
# musl-gcc way does. On a musl system (the static build) the normal compiler is that musl-gcc.
set(TUI_TERMPAINT_ARGS)
if(Launcher_STATIC_BUILD)
    file(CREATE_LINK "${CMAKE_C_COMPILER}" "${TUI_PREFIX}/bin/musl-gcc" SYMBOLIC)
    set(TUI_ENV ${TUI_ENV} "PATH=${TUI_PREFIX}/bin:$ENV{PATH}")
    set(TUI_TERMPAINT_ARGS -Dttyrescue-fexec-blob-type=musl-gcc)
endif()
tui_meson_project(termpaint LIBS libtermpaint.a libtermpaint_image.a ARGS ${TUI_TERMPAINT_ARGS})
tui_meson_project(posixsignalmanager LIBS libposixsignalmanager-qt6.a ARGS -Dqt=qt6)
# only the library: its demo program can't link against the bare Qt6Core.pc
tui_meson_project(tuiwidgets LIBS libtuiwidgets-qt6.a ARGS -Dqt=qt6 -Dsystem-posixsignalmanager=enabled
    TARGETS src/libtuiwidgets-qt6.a DEPENDS termpaint posixsignalmanager)

add_library(TuiWidgets INTERFACE)
add_dependencies(TuiWidgets tuiwidgets)
target_include_directories(TuiWidgets INTERFACE "${TUI_PREFIX}/include")
target_link_libraries(TuiWidgets INTERFACE
    "${TUI_PREFIX}/lib/libtuiwidgets-qt6.a" "${TUI_PREFIX}/lib/libposixsignalmanager-qt6.a"
    "${TUI_PREFIX}/lib/libtermpaint_image.a" "${TUI_PREFIX}/lib/libtermpaint.a" Qt6::Core rt)
