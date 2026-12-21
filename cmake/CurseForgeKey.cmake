# The CurseForge API key. None is committed here: pass -DLauncher_CURSEFORGE_API_KEY=... or let configure take
# the one Prism Launcher publishes in its CMakeLists.txt. Never print the key.
set(Launcher_CURSEFORGE_API_KEY "" CACHE STRING "API key for the CurseForge platform")
option(Launcher_FETCH_CURSEFORGE_API_KEY "Fetch Prism Launcher's CurseForge API key when none is given" ON)
set(Launcher_CURSEFORGE_API_KEY_SOURCE "https://raw.githubusercontent.com/PrismLauncher/PrismLauncher/develop/CMakeLists.txt"
    CACHE STRING "File to take the CurseForge API key from")
if(Launcher_CURSEFORGE_API_KEY STREQUAL "" AND Launcher_FETCH_CURSEFORGE_API_KEY)
    set(_cf_source "${CMAKE_CURRENT_BINARY_DIR}/curseforge-key-source.txt")
    file(DOWNLOAD "${Launcher_CURSEFORGE_API_KEY_SOURCE}" "${_cf_source}" TIMEOUT 15 STATUS _cf_status)
    list(GET _cf_status 0 _cf_code)
    if(_cf_code EQUAL 0)
        file(STRINGS "${_cf_source}" _cf_line REGEX "^set\\(Launcher_CURSEFORGE_API_KEY \"[^\"]+\"")
        string(REGEX REPLACE "^set\\(Launcher_CURSEFORGE_API_KEY \"([^\"]+)\".*" "\\1" _cf_key "${_cf_line}")
    endif()
    file(REMOVE "${_cf_source}")
    if(_cf_code EQUAL 0 AND NOT _cf_key STREQUAL "" AND NOT _cf_key STREQUAL "${_cf_line}")
        set(Launcher_CURSEFORGE_API_KEY "${_cf_key}" CACHE STRING "API key for the CurseForge platform" FORCE)
        message(STATUS "CurseForge API key: fetched from ${Launcher_CURSEFORGE_API_KEY_SOURCE}")
    else()
        message(WARNING "Could not fetch a CurseForge API key (${_cf_status}); CurseForge will be disabled. "
                        "Pass -DLauncher_CURSEFORGE_API_KEY=... or set FlameKeyOverride in skinnymc.cfg.")
    endif()
endif()
