cmake_minimum_required(VERSION 3.25)

# rrapps: a tray app that lists my apps that publish update.json, with the installed and latest
# version of each, and installs or upgrades them. A tool of personal-ai-shared (tools/README.md):
# its version comes from the tag rrapps/vX.Y.Z, which the release passes as -DRRAPPS_VERSION.
set(RRAPPS_VERSION "0.0.0" CACHE STRING "rrapps version (major.minor.patch)")
project(rrapps VERSION ${RRAPPS_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# The repository root: the shared modules in cpp/ and the LICENSE.
get_filename_component(RRAPPS_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(RRAPPS_LICENSE "${RRAPPS_REPO_ROOT}/LICENSE")

# Qt comes from the same place as cpp/'s: below $QT_ROOT, else cpp/.qt/ (cpp/scripts/setup.*
# downloads it). The presets name the folder in aqtinstall's layout, for example
# 6.10.3/msvc2022_64.
if(RRAPPS_QT_SUBDIR)
    if(NOT "$ENV{QT_ROOT}" STREQUAL "")
        file(TO_CMAKE_PATH "$ENV{QT_ROOT}" rrapps_qt_root)
    else()
        set(rrapps_qt_root "${RRAPPS_REPO_ROOT}/cpp/.qt")
    endif()
    list(PREPEND CMAKE_PREFIX_PATH "${rrapps_qt_root}/${RRAPPS_QT_SUBDIR}")
endif()

find_package(Qt6 6.10 REQUIRED COMPONENTS Widgets Network Concurrent Test)
qt_standard_project_setup()

# The shared modules of this same checkout, as an app would fetch them: only update-check.
set(PAS_BUILD_UPDATE_CHECK ON)
add_subdirectory("${RRAPPS_REPO_ROOT}/cpp" personal_ai_shared)

# Discovery, installed versions, downloads and settings; no widgets.
qt_add_library(rrapps_core STATIC
    src/core/AppEntry.h src/core/AppEntry.cpp
    src/core/Catalog.h src/core/Catalog.cpp
    src/core/Discovery.h src/core/Discovery.cpp
    src/core/Download.h src/core/Download.cpp
    src/core/GitHub.h src/core/GitHub.cpp
    src/core/IconCache.h src/core/IconCache.cpp
    src/core/IconRules.h src/core/IconRules.cpp
    src/core/LocalClones.h src/core/LocalClones.cpp
    src/core/InstalledApps.h src/core/InstalledApps.cpp
    src/core/ReleaseStream.h src/core/ReleaseStream.cpp
    src/core/SecretStore.h
    src/core/Settings.h src/core/Settings.cpp
)
target_include_directories(rrapps_core PUBLIC src)
target_link_libraries(rrapps_core PUBLIC Qt6::Core Qt6::Network shared::update_check)
target_link_libraries(rrapps_core PRIVATE Qt6::Concurrent)
if(WIN32)
    target_sources(rrapps_core PRIVATE src/platform/InstalledApps_win.cpp
        src/platform/SecretStore_win.cpp)
    target_link_libraries(rrapps_core PRIVATE Advapi32)
elseif(APPLE)
    target_sources(rrapps_core PRIVATE src/platform/InstalledApps_mac.cpp
        src/platform/SecretStore_mac.cpp)
    target_link_libraries(rrapps_core PRIVATE "-framework Security" "-framework CoreFoundation")
else()
    target_sources(rrapps_core PRIVATE src/platform/InstalledApps_none.cpp
        src/platform/SecretStore_none.cpp)
endif()

# Widgets, shared by the app and the GUI test.
qt_add_library(rrapps_ui STATIC
    src/ui/AppRow.h src/ui/AppRow.cpp
    src/ui/Desktop.h src/ui/Desktop.cpp
    src/ui/Icons.h src/ui/Icons.cpp
    src/ui/Installer.h src/ui/Installer.cpp
    src/ui/SetupFile.h src/ui/SetupFile.cpp
    src/ui/LoginItem.h
    src/ui/MainWindow.h src/ui/MainWindow.cpp
    src/ui/SettingsDialog.h src/ui/SettingsDialog.cpp
    src/ui/TrayIcon.h
)
target_link_libraries(rrapps_ui PUBLIC rrapps_core Qt6::Widgets)
if(APPLE)
    enable_language(OBJCXX)
    target_sources(rrapps_ui PRIVATE src/ui/TrayIcon_mac.mm src/ui/LoginItem_mac.mm
        src/ui/Desktop_mac.mm src/ui/SetupFile_mac.cpp)
    set_source_files_properties(src/ui/TrayIcon_mac.mm src/ui/LoginItem_mac.mm
        src/ui/Desktop_mac.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_link_libraries(rrapps_ui PUBLIC "-framework AppKit" "-framework ServiceManagement")
else()
    target_sources(rrapps_ui PRIVATE src/ui/TrayIcon.cpp)
endif()
if(WIN32)
    target_sources(rrapps_ui PRIVATE src/ui/LoginItem_win.cpp src/ui/Desktop_win.cpp
        src/ui/SetupFile_other.cpp)
    target_link_libraries(rrapps_ui PUBLIC Ole32 Dwmapi)
elseif(NOT APPLE)
    target_sources(rrapps_ui PRIVATE src/ui/LoginItem_none.cpp src/ui/Desktop_none.cpp
        src/ui/SetupFile_other.cpp)
endif()

qt_add_executable(rrapps WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/platform/SingleInstance.h src/platform/SingleInstance.cpp
)

# The executable icon. Regenerate the files with the make_icons target after changing the
# drawing in src/ui/Icons.cpp.
if(WIN32)
    target_sources(rrapps PRIVATE resources/rrapps.rc)
elseif(APPLE)
    target_sources(rrapps PRIVATE resources/rrapps.icns)
    set_source_files_properties(resources/rrapps.icns PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(rrapps PROPERTIES MACOSX_BUNDLE_ICON_FILE rrapps.icns)
endif()

target_compile_definitions(rrapps PRIVATE RRAPPS_VERSION="${PROJECT_VERSION}")
target_link_libraries(rrapps PRIVATE rrapps_ui)

set_target_properties(rrapps PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER com.rangelreale.rrapps
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
)

qt_add_executable(make_icons EXCLUDE_FROM_ALL tools/make_icons.cpp)
target_link_libraries(make_icons PRIVATE rrapps_ui)

qt_add_executable(make_screenshot EXCLUDE_FROM_ALL tools/make_screenshot.cpp)
target_link_libraries(make_screenshot PRIVATE rrapps_ui)

# Copy the Qt runtime next to the executable so it runs from the build tree.
if(WIN32)
    add_custom_command(TARGET rrapps POST_BUILD
        COMMAND $<TARGET_FILE:Qt6::windeployqt> --no-translations --no-compiler-runtime
                --no-system-d3d-compiler --no-opengl-sw $<TARGET_FILE:rrapps>
        VERBATIM)
endif()

enable_testing()

foreach(test_name tst_releasestream tst_discovery tst_installedapps tst_iconrules tst_download tst_catalog
        tst_mainwindow tst_desktop tst_localclones)
    qt_add_executable(${test_name} tests/${test_name}.cpp)
    target_link_libraries(${test_name} PRIVATE rrapps_ui Qt6::Test)
    # TAP: the plain-text logger prints nothing when stdout is a pipe on Windows.
    add_test(NAME ${test_name} COMMAND ${test_name} -o -,tap)
    if(WIN32)
        set_tests_properties(${test_name} PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
    endif()
    set_property(TEST ${test_name} APPEND PROPERTY ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen"
        "QT_PLUGIN_PATH=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}")
endforeach()

# `cmake --install` produces a self-contained app: windeployqt or macdeployqt copy the Qt
# libraries and plugins next to it.
include(GNUInstallDirs)
install(TARGETS rrapps
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${RRAPPS_LICENSE} DESTINATION .)
# windeployqt only: the runtime DLLs come from InstallRequiredSystemLibraries below, and Qt
# Widgets on Direct3D 11 needs neither the redistributable installer nor the shader compilers.
set(_deploy_options)
if(WIN32)
    set(_deploy_options --no-compiler-runtime --no-system-d3d-compiler
                        --no-system-dxc-compiler --no-opengl-sw)
endif()
qt_generate_deploy_app_script(
    TARGET rrapps
    OUTPUT_SCRIPT deploy_script
    NO_TRANSLATIONS
    NO_UNSUPPORTED_PLATFORM_ERROR
    DEPLOY_TOOL_OPTIONS ${_deploy_options})
install(SCRIPT ${deploy_script})

# macdeployqt edits the bundle's binaries, which leaves it unsigned, and macOS on Apple silicon
# does not start unsigned code. "-" signs ad hoc; a downloaded copy then needs Open Anyway in
# Privacy & Security on its first start. scripts/release-macos.sh passes a Developer ID instead,
# with the hardened runtime and secure timestamp that notarisation requires.
if(APPLE)
    set(RRAPPS_CODESIGN_IDENTITY "-" CACHE STRING "codesign identity for the installed app")
    set(_codesign_options)
    if(NOT RRAPPS_CODESIGN_IDENTITY STREQUAL "-")
        set(_codesign_options --options runtime --timestamp)
    endif()
    install(CODE "
        execute_process(
            COMMAND codesign --force --deep ${_codesign_options}
                    --sign \"${RRAPPS_CODESIGN_IDENTITY}\"
                    \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/rrapps.app\"
            COMMAND_ERROR_IS_FATAL ANY)
    ")
endif()

# The MSVC runtime DLLs, so the app runs on PCs without the Visual C++ Redistributable.
if(WIN32)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
endif()

# Setup: `cpack -C Release` in build/<preset> builds rrapps-<version>-win64.exe with NSIS on
# Windows and rrapps-<version>-macos.dmg on macOS.
set(CPACK_PACKAGE_NAME rrapps)
set(CPACK_PACKAGE_VENDOR rrapps)
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "My apps, their versions, and one-click upgrades")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/RangelReale/personal-ai-shared/tree/master/tools/rrapps")
set(CPACK_PACKAGE_INSTALL_DIRECTORY rrapps)
set(CPACK_PACKAGE_EXECUTABLES rrapps rrapps)
if(APPLE)
    set(CPACK_GENERATOR DragNDrop)
    set(CPACK_PACKAGE_FILE_NAME rrapps-${PROJECT_VERSION}-macos)
    set(CPACK_DMG_VOLUME_NAME rrapps)
else()
    set(CPACK_GENERATOR NSIS)
endif()
set(CPACK_NSIS_PACKAGE_NAME rrapps)
set(CPACK_NSIS_DISPLAY_NAME rrapps)
set(CPACK_NSIS_INSTALLED_ICON_NAME [=[bin\rrapps.exe]=])
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(CPACK_NSIS_URL_INFO_ABOUT "${CPACK_PACKAGE_HOMEPAGE_URL}")
# Shown on the setup's license page.
set(CPACK_RESOURCE_FILE_LICENSE "${RRAPPS_LICENSE}")
file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/resources/rrapps.ico" _rrapps_ico)

# Icons, and two checkboxes on the last page: run rrapps now, and start it at sign-in. CPack
# has no hook for finish page options, so they go in with the icon defines, which come right
# before the pages. The sign-in value goes in the per-user Run key; --hidden starts rrapps in
# the tray.
#
# The sign-in checkbox starts ticked on a first install and keeps the installed version's
# choice on an upgrade. The old version's uninstaller removes the Run value before the new
# files go in, so RrappsReadStartAtSignIn reads it first, at the start of .onInit.
set(_nsis_code [=[
!define MUI_ICON "@ICO@"
!define MUI_UNICON "@ICO@"
!define MUI_FINISHPAGE_RUN ""
!define MUI_FINISHPAGE_RUN_TEXT "Run rrapps"
!define MUI_FINISHPAGE_RUN_FUNCTION RrappsRun
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Start rrapps when I sign in"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION RrappsAutostart
Var RrappsStartAtSignIn
Function RrappsReadStartAtSignIn
  Push $0
  StrCpy $RrappsStartAtSignIn 1
  ReadRegStr $0 HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\rrapps" "UninstallString"
  StrCmp $0 "" done
  ClearErrors
  ReadRegStr $0 HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "rrapps"
  IfErrors 0 done
  StrCpy $RrappsStartAtSignIn 0
done:
  Pop $0
FunctionEnd
Function RrappsAutostart
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "rrapps" '"$INSTDIR\bin\rrapps.exe" --hidden'
FunctionEnd
; The setup runs elevated; Explorer starts rrapps as the signed-in user instead.
Function RrappsRun
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\bin\rrapps.exe"'
FunctionEnd
]=])
string(REPLACE "@ICO@" "${_rrapps_ico}" CPACK_NSIS_INSTALLER_MUI_ICON_CODE "${_nsis_code}")
# Close a running rrapps so its files can be replaced, and remove the Run value, which may
# point at an old folder. The finish page writes it again; a silent install has no finish
# page, so it writes the value here.
set(CPACK_NSIS_EXTRA_PREINSTALL_COMMANDS [=[
  nsExec::Exec 'taskkill /F /IM rrapps.exe'
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "rrapps"
  ${If} ${Silent}
  ${AndIf} $RrappsStartAtSignIn == 1
    Call RrappsAutostart
  ${EndIf}
]=])
# CPack's NSIS template has no hook in .onInit or on the finish page, so CPack gets a copy
# that calls RrappsReadStartAtSignIn and unticks the sign-in checkbox when needed.
if(WIN32)
    file(READ "${CMAKE_ROOT}/Modules/Internal/CPack/NSIS.template.in" _nsis_template)
    set(_nsis_oninit "Function .onInit\n")
    set(_nsis_finish "!insertmacro MUI_PAGE_FINISH\n")
    foreach(_anchor IN ITEMS _nsis_oninit _nsis_finish)
        string(FIND "${_nsis_template}" "${${_anchor}}" _pos)
        if(_pos EQUAL -1)
            message(FATAL_ERROR "CPack's NSIS template has no \"${${_anchor}}\"; update CMakeLists.txt.")
        endif()
    endforeach()
    string(REPLACE "${_nsis_oninit}" "${_nsis_oninit}  Call RrappsReadStartAtSignIn\n"
        _nsis_template "${_nsis_template}")
    string(REPLACE "${_nsis_finish}" [=[!define MUI_PAGE_CUSTOMFUNCTION_SHOW RrappsFinishShow
  !insertmacro MUI_PAGE_FINISH
  Function RrappsFinishShow
    StrCmp $RrappsStartAtSignIn 1 +2
      SendMessage $mui.FinishPage.ShowReadme ${BM_SETCHECK} ${BST_UNCHECKED} 0
  FunctionEnd
]=] _nsis_template "${_nsis_template}")
    file(WRITE "${CMAKE_BINARY_DIR}/cpack/NSIS.template.in" "${_nsis_template}")
    list(PREPEND CMAKE_MODULE_PATH "${CMAKE_BINARY_DIR}/cpack")
endif()
set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS [=[
  nsExec::Exec 'taskkill /F /IM rrapps.exe'
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "rrapps"
]=])
# Pass the NSIS code above through unchanged; without this CPack strips its quotes.
set(CPACK_VERBATIM_VARIABLES ON)
include(CPack)
