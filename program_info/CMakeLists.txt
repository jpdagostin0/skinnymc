# The man page (when scdoc is installed) and the desktop integration files.
set(Launcher_AppID "io.github.jpdagostin0.SkinnyMC")
set(Launcher_DisplayName "SkinnyMC")
set(Launcher_CommonName "SkinnyMC")
set(Launcher_APP_BINARY_NAME "skinnymc")
string(TIMESTAMP Launcher_BUILD_TIMESTAMP "%Y-%m-%d")

configure_file(${Launcher_AppID}.desktop.in ${Launcher_AppID}.desktop @ONLY)
configure_file(${Launcher_AppID}.metainfo.xml.in ${Launcher_AppID}.metainfo.xml @ONLY)

find_program(SCDOC scdoc)
if(SCDOC)
    configure_file(skinnymc.6.scd.in skinnymc.6.scd COPYONLY)
    add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/skinnymc.6
        COMMAND ${SCDOC} < ${CMAKE_CURRENT_BINARY_DIR}/skinnymc.6.scd > ${CMAKE_CURRENT_BINARY_DIR}/skinnymc.6
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/skinnymc.6.scd
        VERBATIM)
    add_custom_target(manpage ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/skinnymc.6)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/skinnymc.6 DESTINATION share/man/man6)
endif()

if(UNIX AND NOT APPLE)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${Launcher_AppID}.desktop DESTINATION share/applications)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${Launcher_AppID}.metainfo.xml DESTINATION share/metainfo)
    install(FILES ${Launcher_AppID}.svg DESTINATION share/icons/hicolor/scalable/apps)
    install(FILES ${Launcher_AppID}.mime.xml DESTINATION share/mime/packages RENAME ${Launcher_AppID}.xml)
endif()
