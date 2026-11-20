# Shared by cmake --install and install.sh --uninstall. DESTDIR is only a
# staging root; the bus must launch the executable at its final runtime path.
set(service_path "${CMAKE_INSTALL_PREFIX}/share/dbus-1/services/org.gnome.NautilusPreviewer.service")
set(destination "$ENV{DESTDIR}${service_path}")
if(IS_SYMLINK "${destination}" OR IS_DIRECTORY "${destination}")
    message(STATUS "Keeping existing preview provider at ${destination}")
    return()
endif()
if(EXISTS "${destination}")
    file(READ "${destination}" existing_service)
    # Older FlashView releases wrote exactly these three lines. The embedded
    # prefix may differ from the destination after an older staged install.
    set(legacy_service "^\\[D-BUS Service\\]\nName=org\\.gnome\\.NautilusPreviewer\nExec=/([^\n]*/)?bin/flashview --previewer\n?$")
    set(current_service "^# Installed by FlashView\n\\[D-BUS Service\\]\nName=org\\.gnome\\.NautilusPreviewer\nExec='/[^\n]*/flashview' --previewer\n?$")
    if(NOT existing_service MATCHES "${current_service}"
       AND NOT existing_service MATCHES "${legacy_service}")
        message(STATUS "Keeping existing preview provider at ${destination}")
        return()
    endif()
endif()

if(FLASHVIEW_INSTALL_PREVIEWER)
    # D-Bus unescapes the service-file value before parsing the quoted argv.
    string(REPLACE "'" "'\\''" FLASHVIEW_PREVIEWER_EXEC "${CMAKE_INSTALL_PREFIX}/bin/flashview")
    string(REPLACE "\\" "\\\\" FLASHVIEW_PREVIEWER_EXEC "${FLASHVIEW_PREVIEWER_EXEC}")
    configure_file("${CMAKE_CURRENT_LIST_DIR}/../resources/org.gnome.NautilusPreviewer.service.in"
        "${destination}" @ONLY)
    list(APPEND CMAKE_INSTALL_MANIFEST_FILES "${service_path}")
elseif(EXISTS "${destination}")
    file(REMOVE "${destination}")
    if(EXISTS "${destination}")
        message(FATAL_ERROR "Could not remove FlashView preview service at ${destination}")
    endif()
endif()
