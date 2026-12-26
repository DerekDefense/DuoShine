# NSIS Packaging
# see options at: https://cmake.org/cmake/help/latest/cpack_gen/nsis.html

set(CPACK_NSIS_INSTALLED_ICON_NAME "${PROJECT__DIR}\\\\${PROJECT_EXE}")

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
        MessageBox MB_YESNO|MB_ICONQUESTION \
          'Do you want to remove $INSTDIR (this includes the configuration, cover images, and settings)?' \
          /SD IDNO IDNO no_delete
          RMDir /r \\\"$INSTDIR\\\"; skipped if no
        no_delete:
        ")

# Adding an option for the start menu
set(CPACK_NSIS_MODIFY_PATH OFF)

# duoshine: its own name and icon, in the installer, the start menu and the list of installed apps. The folder, the service and the
# entry's key in the registry stay Sunshine's, so that settings are kept and each installer replaces the other's program.
set(CPACK_NSIS_PACKAGE_NAME "DuoShine")
set(CPACK_NSIS_DISPLAY_NAME "DuoShine")
set(CPACK_NSIS_MUI_ICON "${CMAKE_SOURCE_DIR}/sunshine.ico")
set(CPACK_NSIS_MUI_UNIICON "${CMAKE_SOURCE_DIR}/sunshine.ico")

set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
# This will be shown on the installed apps Windows settings
set(CPACK_NSIS_INSTALLED_ICON_NAME "${CMAKE_PROJECT_NAME}.exe")
set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "${CPACK_NSIS_CREATE_ICONS_EXTRA}
        SetOutPath '\$INSTDIR'
        CreateShortCut '\$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\DuoShine.lnk' \
            '\$INSTDIR\\\\${CMAKE_PROJECT_NAME}.exe' '--shortcut'
        ")
set(CPACK_NSIS_DELETE_ICONS_EXTRA
        "${CPACK_NSIS_DELETE_ICONS_EXTRA}
        Delete '\$SMPROGRAMS\\\\$MUI_TEMP\\\\DuoShine.lnk'
        ")

# Checking for previous installed versions
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL "ON")

# duoshine: if the one before can't be uninstalled, CMake's installer says so and waits for a click. When DuoShine updates itself, nobody
# sees that, and the PC would be left with neither. So a silent installer stops what still runs, removes the old
# start menu, and puts its files over the old ones.
file(READ "${CMAKE_ROOT}/Modules/Internal/CPack/NSIS.template.in" nsis_template)
string(REPLACE "uninst_failed:\n" "uninst_failed:
  IfSilent 0 uninst_failed_seen
  nsExec::Exec 'net stop SunshineService'
  Pop $2
  nsExec::Exec 'taskkill /f /im sunshine.exe'
  Pop $2
  SetShellVarContext all
  RMDir /r '$SMPROGRAMS\\Sunshine'
  RMDir /r '$SMPROGRAMS\\DuoShine'
  SetShellVarContext current
  Goto inst
uninst_failed_seen:
" nsis_changed "${nsis_template}")
if(nsis_changed STREQUAL nsis_template)
    message(FATAL_ERROR "CMake's NSIS.template.in has changed. See cmake/packaging/windows_nsis.cmake")
endif()
file(WRITE "${CMAKE_BINARY_DIR}/nsis/NSIS.template.in" "${nsis_changed}")
set(CPACK_MODULE_PATH "${CMAKE_BINARY_DIR}/nsis")

# duoshine: questions about it go to its own pages, not to LizardByte
set(CPACK_NSIS_HELP_LINK "https://github.com/DerekDefense/DuoShine/blob/main/docs/guide.md")
set(CPACK_NSIS_URL_INFO_ABOUT "https://github.com/DerekDefense/DuoShine")
set(CPACK_NSIS_CONTACT "https://github.com/DerekDefense/DuoShine/issues")

set(CPACK_NSIS_MENU_LINKS
        "https://github.com/DerekDefense/DuoShine/blob/main/docs/guide.md" "DuoShine guide"
        "https://docs.lizardbyte.dev/projects/sunshine" "Sunshine documentation")
set(CPACK_NSIS_MANIFEST_DPI_AWARE true)
