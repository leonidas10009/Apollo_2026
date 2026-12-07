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
# now; install.bat refuses to trust the bundled development certificate unless
# the installer is built with APOLLO_HID_BUNDLE_ALLOW_DEV_CERT=ON. A release
# package must be OV/SignPath signed and omit apollohid-dev.cer.
option(APOLLO_HID_BUNDLE_ALLOW_DEV_CERT
       "Allow the Apollo installer to trust the bundled self-signed Apollo HID development certificate" OFF)
set(APOLLOHID_INSTALL_ARGS "")
if(APOLLO_HID_BUNDLE_ALLOW_DEV_CERT)
    set(APOLLOHID_INSTALL_ARGS "--allow-dev-cert")
endif()
set(APOLLOHID_DRIVER_DIR "${SUNSHINE_SOURCE_ASSETS_DIR}/windows/drivers/apollohid")
foreach(APOLLOHID_REQUIRED_FILE
        "apollohid.inf"
        "apollohid_umdf.dll"
        "apollo_xusb360.dll"
        "apollohid.cat"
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

# The installer must never ship a stale driver. Keep the bundle's INF version in
# lockstep with the vendored Apollo HID client/core. A missing match is a release
# blocker, not a warning.
set(_apollohid_version_header "${CMAKE_SOURCE_DIR}/libs/apollo-hid/include/apollo/hid/version.hpp")
if(EXISTS "${_apollohid_version_header}")
    file(STRINGS "${_apollohid_version_header}" _apollohid_driver_version_line
         REGEX "^#define APOLLO_HID_DRIVER_VERSION_STRING \"[0-9.]+\"$")
    if(_apollohid_driver_version_line)
        string(REGEX REPLACE ".*\"([0-9.]+)\".*" "\\1" APOLLOHID_EXPECTED_VERSION
               "${_apollohid_driver_version_line}")
    endif()
endif()
if(APOLLOHID_EXPECTED_VERSION)
    file(READ "${APOLLOHID_DRIVER_DIR}/apollohid.inf" _apollohid_inf_text)
    if(_apollohid_inf_text MATCHES "DriverVer[ \t]*=[ \t]*[^,\r\n]+,[ \t]*([0-9.]+)")
        set(APOLLOHID_BUNDLE_VERSION "${CMAKE_MATCH_1}")
    else()
        message(FATAL_ERROR "Apollo HID bundle INF has no parseable DriverVer: ${APOLLOHID_DRIVER_DIR}/apollohid.inf")
    endif()
    if(NOT APOLLOHID_BUNDLE_VERSION STREQUAL APOLLOHID_EXPECTED_VERSION)
        message(FATAL_ERROR
            "Apollo HID driver bundle is stale: bundle=${APOLLOHID_BUNDLE_VERSION}, "
            "expected=${APOLLOHID_EXPECTED_VERSION} from libs/apollo-hid. "
            "Rebuild and copy the 0.1.5.9+ package before packaging Apollo.")
    endif()
    message(STATUS "Apollo HID driver bundle: ${APOLLOHID_BUNDLE_VERSION} (expected)")
else()
    message(FATAL_ERROR "Cannot determine the expected Apollo HID driver version from ${_apollohid_version_header}")
endif()
if(NOT EXISTS "${APOLLOHID_DRIVER_DIR}/SHA256SUMS.txt")
    message(FATAL_ERROR "Apollo HID bundle is missing SHA256SUMS.txt: ${APOLLOHID_DRIVER_DIR}")
endif()
file(READ "${APOLLOHID_DRIVER_DIR}/VERSION" _apollohid_bundle_version_text)
string(STRIP "${_apollohid_bundle_version_text}" _apollohid_bundle_version)
if(NOT _apollohid_bundle_version STREQUAL APOLLOHID_EXPECTED_VERSION)
    message(FATAL_ERROR
        "Apollo HID bundle VERSION is '${_apollohid_bundle_version}', expected '${APOLLOHID_EXPECTED_VERSION}'")
endif()
file(STRINGS "${APOLLOHID_DRIVER_DIR}/SHA256SUMS.txt" _apollohid_hash_lines)
foreach(_apollohid_hash_line IN LISTS _apollohid_hash_lines)
    if(_apollohid_hash_line MATCHES "^([0-9A-Fa-f]{64})[ \t]+(.+)$")
        set(_apollohid_expected_hash "${CMAKE_MATCH_1}")
        set(_apollohid_hash_name "${CMAKE_MATCH_2}")
        file(SHA256 "${APOLLOHID_DRIVER_DIR}/${_apollohid_hash_name}" _apollohid_actual_hash)
        if(NOT _apollohid_actual_hash STREQUAL _apollohid_expected_hash)
            message(FATAL_ERROR
                "Apollo HID bundle hash mismatch for ${_apollohid_hash_name}: "
                "expected ${_apollohid_expected_hash}, got ${_apollohid_actual_hash}")
        endif()
    endif()
endforeach()
message(STATUS "Apollo HID bundle hashes: OK")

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
        "Optional free virtual gamepad driver (UMDF2 + VHF). Opt-in only: it installs a locally trusted development certificate unless the release package is OV/SignPath signed. Requires the Apollo service account to access the control interface.")
set(CPACK_COMPONENT_APOLLOHID_GROUP "Drivers")
# Never trust a development certificate or install a virtual HID driver without
# an explicit choice. The release installer may preselect this only after an OV
# signed package and a clean-VM security review are complete.
set(CPACK_COMPONENT_APOLLOHID_DISABLED TRUE)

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
