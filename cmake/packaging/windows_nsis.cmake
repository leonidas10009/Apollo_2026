# NSIS Packaging
# see options at: https://cmake.org/cmake/help/latest/cpack_gen/nsis.html

# Enable detailed logging only on AMD64
if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64")
    set(NSIS_LOGSET_COMMAND "LogSet on")
else()
    set(NSIS_LOGSET_COMMAND "")
endif()

# Extra install commands
# Runs the main setup script which handles all installation tasks
SET(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
        "${CPACK_NSIS_EXTRA_INSTALL_COMMANDS}
        ${NSIS_LOGSET_COMMAND}
        ; Stop Apollo before touching drivers. The old uninstaller normally does
        ; this, but an in-place upgrade must not install a driver under a live
        ; service that holds HID/VHF handles.
        nsExec::ExecToLog 'sc stop ApolloService'
        Pop $0
        IfFileExists \\\"$INSTDIR\\\\drivers\\\\sudovda\\\\install.bat\\\" 0 sudovda_missing
        nsExec::ExecToLog '\\\"$INSTDIR\\\\drivers\\\\sudovda\\\\install.bat\\\"'
        Pop $0
        StrCmp $0 \\\"0\\\" sudovda_done
        IfSilent sudovda_done
        MessageBox MB_ICONEXCLAMATION|MB_OK \
          'SudoVDA driver installation failed. Virtual Display will not work until this is fixed.'
        Goto sudovda_done
        sudovda_missing:
        IfSilent sudovda_done
        MessageBox MB_ICONEXCLAMATION|MB_OK \
          'The SudoVDA driver package is missing from this installer. Virtual Display will not be available.'
        sudovda_done:
        IfFileExists \\\"$INSTDIR\\\\drivers\\\\apollohid\\\\install.bat\\\" 0 apollohid_done
        nsExec::ExecToLog '\\\"$INSTDIR\\\\drivers\\\\apollohid\\\\install.bat\\\" ${APOLLOHID_INSTALL_ARGS}'
        Pop $0
        StrCmp $0 \\\"0\\\" apollohid_done
        IfSilent apollohid_done
        MessageBox MB_ICONEXCLAMATION|MB_OK \
          'Apollo HID driver installation failed. The apollohid gamepad backend will not work until this is fixed.'
        apollohid_done:
        IfSilent +3 0
        nsExec::ExecToLog \
          'powershell -ExecutionPolicy Bypass \
          -File \\\"$INSTDIR\\\\scripts\\\\sunshine-setup.ps1\\\" -Action install'
        Goto +2
        nsExec::ExecToLog \
          'powershell -ExecutionPolicy Bypass \
          -File \\\"$INSTDIR\\\\scripts\\\\sunshine-setup.ps1\\\" -Action install -Silent'
        install_done:
        ")

# Extra uninstall commands
# Runs the main setup script which handles all uninstallation tasks
set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS
        "${CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS}
        ${NSIS_LOGSET_COMMAND}
        nsExec::ExecToLog \
          'powershell -ExecutionPolicy Bypass \
          -File \\\"$INSTDIR\\\\scripts\\\\sunshine-setup.ps1\\\" -Action uninstall'
        IfFileExists \\\"$INSTDIR\\\\drivers\\\\sudovda\\\\uninstall.bat\\\" 0 NoSudoVDA
        MessageBox MB_YESNO|MB_ICONQUESTION \
            'Do you want to remove SudoVDA Virtual Display Driver?' \
            /SD IDNO IDNO NoSudoVDA
            nsExec::ExecToLog '\\\"$INSTDIR\\\\drivers\\\\sudovda\\\\uninstall.bat\\\"'; skipped if no
        NoSudoVDA:
        IfFileExists \\\"$INSTDIR\\\\drivers\\\\apollohid\\\\uninstall.bat\\\" 0 NoApolloHID
        MessageBox MB_YESNO|MB_ICONQUESTION \
            'Do you want to remove the Apollo HID virtual gamepad driver?' \
            /SD IDNO IDNO NoApolloHID
            nsExec::ExecToLog '\\\"$INSTDIR\\\\drivers\\\\apollohid\\\\uninstall.bat\\\"'
        NoApolloHID:
        MessageBox MB_YESNO|MB_ICONQUESTION \
          'Do you want to remove $INSTDIR (this includes the configuration, cover images, and settings)?' \
          /SD IDNO IDNO no_delete
          RMDir /r \\\"$INSTDIR\\\"; skipped if no
        no_delete:
        ")

# Adding an option for the start menu
set(CPACK_NSIS_MODIFY_PATH OFF)
set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
# This will be shown on the installed apps Windows settings
set(CPACK_NSIS_INSTALLED_ICON_NAME "apollo.exe")
set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "${CPACK_NSIS_CREATE_ICONS_EXTRA}
        SetOutPath '\$INSTDIR'
        CreateShortCut '\$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\${CMAKE_PROJECT_NAME}.lnk' \
            '\$INSTDIR\\\\apollo.exe' '--shortcut'
        ")
set(CPACK_NSIS_DELETE_ICONS_EXTRA
        "${CPACK_NSIS_DELETE_ICONS_EXTRA}
        Delete '\$SMPROGRAMS\\\\$MUI_TEMP\\\\${CMAKE_PROJECT_NAME}.lnk'
        ")

# Checking for previous installed versions
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL "ON")

# set(CPACK_NSIS_HELP_LINK "https://docs.lizardbyte.dev/projects/sunshine/latest/md_docs_2getting__started.html")
# set(CPACK_NSIS_URL_INFO_ABOUT "${CMAKE_PROJECT_HOMEPAGE_URL}")
# set(CPACK_NSIS_CONTACT "${CMAKE_PROJECT_HOMEPAGE_URL}/support")

# set(CPACK_NSIS_MENU_LINKS
#         "https://docs.lizardbyte.dev/projects/sunshine" "Sunshine documentation"
#         "https://app.lizardbyte.dev" "LizardByte Web Site"
#         "https://app.lizardbyte.dev/support" "LizardByte Support")
set(CPACK_NSIS_MANIFEST_DPI_AWARE true)
