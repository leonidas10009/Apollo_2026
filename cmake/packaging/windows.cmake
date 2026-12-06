# windows specific packaging
install(TARGETS sunshine RUNTIME DESTINATION "." COMPONENT application)

# Hardening: include zlib1.dll (loaded via LoadLibrary() in openssl's libcrypto.a)
install(FILES "${ZLIB}" DESTINATION "." COMPONENT application)

# ARM64: include minhook-detours DLL (shared library for ARM64)
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64" AND DEFINED _MINHOOK_DLL)
    install(FILES "${_MINHOOK_DLL}" DESTINATION "." COMPONENT application)
endif()

# Adding tools
install(TARGETS dxgi-info RUNTIME DESTINATION "tools" COMPONENT dxgi)
install(TARGETS audio-info RUNTIME DESTINATION "tools" COMPONENT audio)

# Mandatory tools
install(TARGETS sunshinesvc RUNTIME DESTINATION "tools" COMPONENT application)

# Drivers
# The Windows installer must ship a complete SudoVDA package. Fail early instead
# of producing an installer that silently cannot create the virtual display.
set(SUDOVDA_DRIVER_DIR "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/drivers/sudovda")
foreach(SUDOVDA_REQUIRED_FILE
        "SudoVDA.dll"
        "SudoVDA.inf"
        "sudovda.cat"
        "sudovda.cer"
        "nefconc.exe"
        "install.bat"
        "uninstall.bat")
    if(NOT EXISTS "${SUDOVDA_DRIVER_DIR}/${SUDOVDA_REQUIRED_FILE}")
        message(FATAL_ERROR
                "Missing SudoVDA package file: ${SUDOVDA_DRIVER_DIR}/${SUDOVDA_REQUIRED_FILE}. "
                "See src_assets/windows/drivers/sudovda/README.md for provenance and hashes.")
    endif()
endforeach()
install(DIRECTORY "${SUDOVDA_DRIVER_DIR}"
        DESTINATION "drivers"
        COMPONENT sudovda)

# Apollo HID (optional free gamepad backend). The package is self-signed for
# now; install.bat trusts the bundled certificate before creating the
# root-enumerated device. Replace it with a SignPath/OV-signed package before
# broad public distribution.
set(APOLLOHID_DRIVER_DIR "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/drivers/apollohid")
foreach(APOLLOHID_REQUIRED_FILE
        "apollohid.inf"
        "apollohid_umdf.dll"
        "apollo_xusb360.dll"
        "apollohid.cat"
        "apollohid-dev.cer"
        "nefconc.exe"
        "install.bat"
        "uninstall.bat")
    if(NOT EXISTS "${APOLLOHID_DRIVER_DIR}/${APOLLOHID_REQUIRED_FILE}")
        message(FATAL_ERROR
                "Missing Apollo HID package file: ${APOLLOHID_DRIVER_DIR}/${APOLLOHID_REQUIRED_FILE}. "
                "See src_assets/windows/drivers/apollohid/README.md for provenance and hashes.")
    endif()
endforeach()
install(DIRECTORY "${APOLLOHID_DRIVER_DIR}"
        DESTINATION "drivers"
        COMPONENT apollohid)

# Mandatory scripts
install(FILES
        "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/sunshine-setup.ps1"
        "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/sunshine-setup-process.ps1"
        "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/harden-acl.ps1"
        "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/update-apollo.ps1"
        DESTINATION "scripts"
        COMPONENT assets)
install(DIRECTORY "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/service/"
        DESTINATION "scripts"
        COMPONENT assets)
install(DIRECTORY "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/migration/"
        DESTINATION "scripts"
        COMPONENT assets)
install(DIRECTORY "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/path/"
        DESTINATION "scripts"
        COMPONENT assets)

# Configurable options for the service
install(DIRECTORY "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/autostart/"
        DESTINATION "scripts"
        COMPONENT autostart)

# scripts
install(DIRECTORY "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/firewall/"
        DESTINATION "scripts"
        COMPONENT firewall)

# Sunshine assets
install(DIRECTORY "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/assets/"
        DESTINATION "${SUNSHINE_ASSETS_DIR}"
        COMPONENT assets)

# copy assets (excluding shaders) to build directory, for running without install
file(COPY "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/assets/"
        DESTINATION "${CMAKE_BINARY_DIR}/assets"
        PATTERN "shaders" EXCLUDE)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/scripts")
# configure_file tracks the helper as a build dependency. file(COPY) only runs
# at configure time, which leaves a stale helper in the build directory after
# the script is edited.
configure_file("${SUNSHINE_SOURCE_ASSETS_DIR}/windows/misc/update-apollo.ps1"
        "${CMAKE_BINARY_DIR}/scripts/update-apollo.ps1"
        COPYONLY)
# use junction for shaders directory
cmake_path(CONVERT "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/assets/shaders"
        TO_NATIVE_PATH_LIST shaders_in_build_src_native)
cmake_path(CONVERT "${CMAKE_BINARY_DIR}/assets/shaders" TO_NATIVE_PATH_LIST shaders_in_build_dest_native)
if(NOT EXISTS "${CMAKE_BINARY_DIR}/assets/shaders")
    execute_process(COMMAND cmd.exe /c mklink /J "${shaders_in_build_dest_native}" "${shaders_in_build_src_native}")
endif()

set(CPACK_PACKAGE_ICON "${CMAKE_SOURCE_DIR}\\\\apollo.ico")

# The name of the directory that will be created in C:/Program files/
set(CPACK_PACKAGE_INSTALL_DIRECTORY "${CPACK_PACKAGE_NAME}")

# Setting components groups and dependencies
set(CPACK_COMPONENT_GROUP_CORE_EXPANDED true)

# sunshine binary
set(CPACK_COMPONENT_APPLICATION_DISPLAY_NAME "${CMAKE_PROJECT_NAME}")
set(CPACK_COMPONENT_APPLICATION_DESCRIPTION "${CMAKE_PROJECT_NAME} main application and required components.")
set(CPACK_COMPONENT_APPLICATION_GROUP "Core")
set(CPACK_COMPONENT_APPLICATION_REQUIRED true)
set(CPACK_COMPONENT_APPLICATION_DEPENDS assets)

# service auto-start script
set(CPACK_COMPONENT_AUTOSTART_DISPLAY_NAME "Launch on Startup")
set(CPACK_COMPONENT_AUTOSTART_DESCRIPTION "If enabled, launches Apollo automatically on system startup.")
set(CPACK_COMPONENT_AUTOSTART_GROUP "Core")

# assets
set(CPACK_COMPONENT_ASSETS_DISPLAY_NAME "Required Assets")
set(CPACK_COMPONENT_ASSETS_DESCRIPTION "Shaders, default box art, and web UI.")
set(CPACK_COMPONENT_ASSETS_GROUP "Core")
set(CPACK_COMPONENT_ASSETS_REQUIRED true)

# drivers
set(CPACK_COMPONENT_SUDOVDA_DISPLAY_NAME "SudoVDA")
set(CPACK_COMPONENT_SUDOVDA_DESCRIPTION "Driver required for Virtual Display to function.")
set(CPACK_COMPONENT_SUDOVDA_GROUP "Drivers")
set(CPACK_COMPONENT_SUDOVDA_REQUIRED true)

# Apollo HID gamepad driver
set(CPACK_COMPONENT_APOLLOHID_DISPLAY_NAME "Apollo HID Gamepad")
set(CPACK_COMPONENT_APOLLOHID_DESCRIPTION
        "Optional free virtual gamepad driver (UMDF2 + VHF). Installs a self-signed certificate into the local machine trusted stores.")
set(CPACK_COMPONENT_APOLLOHID_GROUP "Drivers")

# audio tool
set(CPACK_COMPONENT_AUDIO_DISPLAY_NAME "audio-info")
set(CPACK_COMPONENT_AUDIO_DESCRIPTION "CLI tool providing information about sound devices.")
set(CPACK_COMPONENT_AUDIO_GROUP "Tools")

# display tool
set(CPACK_COMPONENT_DXGI_DISPLAY_NAME "dxgi-info")
set(CPACK_COMPONENT_DXGI_DESCRIPTION "CLI tool providing information about graphics cards and displays.")
set(CPACK_COMPONENT_DXGI_GROUP "Tools")

# firewall scripts
set(CPACK_COMPONENT_FIREWALL_DISPLAY_NAME "Add Firewall Exclusions")
set(CPACK_COMPONENT_FIREWALL_DESCRIPTION "Scripts to enable or disable firewall rules.")
set(CPACK_COMPONENT_FIREWALL_GROUP "Scripts")

# include specific packaging
include(${CMAKE_MODULE_PATH}/packaging/windows_nsis.cmake)
include(${CMAKE_MODULE_PATH}/packaging/windows_wix.cmake)
