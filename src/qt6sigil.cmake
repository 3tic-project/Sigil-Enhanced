#############################################################################
#     Build Sigil against Qt6 - requires cmake 3.16+ and a C++17 compiler
#############################################################################

set(QT6_NEEDED 6.4)

# Qt6 gets shiny new(ish) teal icons
if( UNIX AND NOT APPLE )
    LIST( APPEND QRC_FILES Resource_Files/icon/app_icons_alt/app_icons.qrc )
endif()

set( PKGS_TO_FIND Core Core5Compat Network WebEngineCore WebEngineWidgets Svg Widgets Xml Concurrent PrintSupport LinguistTools )
if (APPLE)
    list( APPEND PKGS_TO_FIND UiTools )
endif()
if ( WIN32 )
    # QtWinExtras not in Qt6 as of 6.2.2
    # list( APPEND PKGS_TO_FIND WinExtras )
    # Qt6 gets shiny new(ish) teal icons
    set(APP_ICON_PATH "${CMAKE_SOURCE_DIR}/src/Resource_Files/icon/app_icons_alt/app.ico" )

endif()
find_package( Qt6 ${QT6_NEEDED} COMPONENTS ${PKGS_TO_FIND} REQUIRED )
find_package(EXPAT REQUIRED)
find_package(LibXml2 REQUIRED)

set(CMAKE_AUTOMOC ON)

if ( NOT DEFINED PKG_SYSTEM_PYTHON )
    if (MSVC)
        set ( PKG_SYSTEM_PYTHON 1 )
    else()
        set ( PKG_SYSTEM_PYTHON 0 )
    endif()
endif()

if ( PKG_SYSTEM_PYTHON )
    add_definitions( -DBUNDLING_PYTHON )
endif()

# Default will work for building 32bit Sigil on Windows 32bit and
# building 64bit Sigil on Windows 64bit. Those building 32bit Sigil on
# Windows 64bit will probably have to set -DSYS_DLL_DIR="C:\Windows\SysWOW64"
# in the original CMAKE command.
if ( MSVC )
    if ( NOT DEFINED SYS_DLL_DIR )
        set( SYS_DLL_DIR "C:\\Windows\\System32" )
    endif()
else()
     set( SYS_DLL_DIR "" )
endif()

# use -DINSTALL_BUNDLED_DICTS=0 to disable the installation of the bundled
# hunspell directories. If disabled, the path to the system hunspell dictionaries
# will need to specified at run time with the environment variable SIGIL_DICTIONARIES
if ( NOT DEFINED INSTALL_BUNDLED_DICTS )
    set ( INSTALL_BUNDLED_DICTS 1 )
endif()

# use -DDISABLE_UPDATE_CHECK=1 to disable the builtin update check.
# Mainly for use by *nix distros whose Sigil packages can't make use of the
# new release downloads anyway.
if ( NOT DEFINED DISABLE_UPDATE_CHECK )
    set ( DISABLE_UPDATE_CHECK 0 )
endif()

set( RAW_SOURCES ${MAIN_FILES} ${TAB_FILES} ${SOURCEUPDATE_FILES} ${BOOK_MANIPULATION_FILES} ${BUILTIN_PLUGIN_FILES} ${CHINESE_CONVERSION_FILES} ${RESOURCE_OBJECT_FILES} ${DIALOG_FILES} ${WIDGET_FILES} ${FONT_PREVIEW_FILES} ${EXPORTER_FILES} ${IMPORTER_FILES} ${MISC_FILES} ${MISC_EDITORS_FILES} ${QUERY_FILES} ${PARSERS_FILES} ${EMBEDPYTHON_FILES} ${SPCRE_FILES} ${VIEW_EDITOR_FILES} ${MAINUI_FILES} ${AGENT_FILES} )

#############################################################################

# Runs UIC on specified files
qt6_wrap_ui( UI_FILES_H ${UI_FILES} )
set_property( SOURCE ${UI_FILES_H} PROPERTY SKIP_AUTOMOC ON )
# Runs RCC on specified files
qt6_add_resources( QRC_FILES_CPP ${QRC_FILES} )
set_property( SOURCE ${QRC_FILES_CPP} PROPERTY SKIP_AUTOMOC ON )
qt6_add_binary_resources( main  ${MAIN_BINARY_QRC_FILES} )
qt6_add_binary_resources( fluent ${FLUENT_BINARY_QRC_FILES} )
qt6_add_binary_resources( material ${MATERIAL_BINARY_QRC_FILES} )
# Runs lrelease on the specified files
qt6_add_translation( QM_FILES ${TS_FILES} )

# Compiled binary resource files
set( EXT_RCC_FILES
    ${PROJECT_BINARY_DIR}/main.rcc
    ${PROJECT_BINARY_DIR}/fluent.rcc
    ${PROJECT_BINARY_DIR}/material.rcc
    )

# Keep the build-tree executable runnable from IDEs: the icon themes and UI
# catalogs are external files, and the packaging targets only copy them into
# the installer/package directories. Without this, Run/Debug from CLion uses
# text-only toolbars and falls back to English.
if ( NOT APPLE )
    set( BUILD_TREE_ICON_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/iconthemes" )
    set( BUILD_TREE_TRANSLATIONS_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/translations" )

    set( BUILD_TREE_ICON_OUTPUTS )
    foreach( RCC IN LISTS EXT_RCC_FILES )
        get_filename_component( RCC_NAME "${RCC}" NAME )
        list( APPEND BUILD_TREE_ICON_OUTPUTS "${BUILD_TREE_ICON_DIR}/${RCC_NAME}" )
    endforeach()

    set( BUILD_TREE_TRANSLATION_OUTPUTS )
    foreach( QM IN LISTS QM_FILES )
        get_filename_component( QM_NAME "${QM}" NAME )
        list( APPEND BUILD_TREE_TRANSLATION_OUTPUTS "${BUILD_TREE_TRANSLATIONS_DIR}/${QM_NAME}" )
    endforeach()

    add_custom_command(
        OUTPUT ${BUILD_TREE_ICON_OUTPUTS}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BUILD_TREE_ICON_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${EXT_RCC_FILES} "${BUILD_TREE_ICON_DIR}"
        DEPENDS ${EXT_RCC_FILES}
        COMMENT "Syncing icon themes into the build tree"
        VERBATIM )

    add_custom_command(
        OUTPUT ${BUILD_TREE_TRANSLATION_OUTPUTS}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${BUILD_TREE_TRANSLATIONS_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${QM_FILES} "${BUILD_TREE_TRANSLATIONS_DIR}"
        DEPENDS ${QM_FILES}
        COMMENT "Syncing UI translations into the build tree"
        VERBATIM )

    add_custom_target( sigil_build_tree_resources ALL
        DEPENDS ${BUILD_TREE_ICON_OUTPUTS} ${BUILD_TREE_TRANSLATION_OUTPUTS} )
    add_dependencies( sigil_build_tree_resources main fluent material )
endif()

# Define the Sigil version string for use in source files
set_source_files_properties( Dialogs/About.cpp PROPERTIES COMPILE_DEFINITIONS SIGIL_FULL_VERSION="${SIGIL_FULL_VERSION}" )
set_source_files_properties( Misc/Utility.cpp PROPERTIES COMPILE_DEFINITIONS SIGIL_FULL_VERSION="${SIGIL_FULL_VERSION}" )
set_source_files_properties( sigil_constants.cpp PROPERTIES COMPILE_DEFINITIONS SIGIL_FULL_VERSION="${SIGIL_FULL_VERSION}" )

#############################################################################

# Adds folders for Visual Studio solution explorer (and for Xcode explorer)
source_group( "Forms"             FILES ${UI_FILES} )
source_group( "Resource Files"    FILES ${QRC_FILES} )
source_group( "Book Manipulation" FILES ${BOOK_MANIPULATION_FILES} )
source_group( "Builtin Plugins"   FILES ${BUILTIN_PLUGIN_FILES} )
source_group( "Chinese Conversion" FILES ${CHINESE_CONVERSION_FILES} )
source_group( "Resource Objects"  FILES ${RESOURCE_OBJECT_FILES} )
source_group( "Dialogs"           FILES ${DIALOG_FILES} )
source_group( "Widgets"           FILES ${WIDGET_FILES} )
source_group( "Font Preview"      FILES ${FONT_PREVIEW_FILES} )
source_group( "Exporters"         FILES ${EXPORTER_FILES} )
source_group( "EmbedPython"       FILES ${EMBEDPYTHON_FILES} )
source_group( "Importers"         FILES ${IMPORTER_FILES} )
source_group( "Misc"              FILES ${MISC_FILES} )
source_group( "MiscEditors"       FILES ${MISC_EDITORS_FILES} )
source_group( "Query"             FILES ${QUERY_FILES} )
source_group( "Parsers"           FILES ${PARSERS_FILES} )
source_group( "SPCRE"             FILES ${SPCRE_FILES} )
source_group( "View Editors"      FILES ${VIEW_EDITOR_FILES} )
source_group( "Tabs"              FILES ${TAB_FILES} )
source_group( "MainUI"            FILES ${MAINUI_FILES} )
source_group( "Main Files"        FILES ${MAIN_FILES} )
source_group( "Agent"             FILES ${AGENT_FILES} )
source_group( "Source Updates"    FILES ${SOURCEUPDATE_FILES} )


#############################################################################

set( ALL_SOURCES ${RAW_SOURCES} ${UI_FILES_H} ${QRC_FILES_CPP} ${QM_FILES} )

# Location of the MathJax custom build for all platforms
set( MATHJAX_CUSTOM "${CMAKE_SOURCE_DIR}/src/Resource_Files/polyfills/custom-mathjax.min.js" )

# Adding resource (RC) files for Windows
# Grab the current year so copyright notice is updated on Windows file properties
string( TIMESTAMP SIGIL_BUILD_YEAR "%Y" )
if ( WIN32 )
    configure_file( Resource_files/windows/icon.rc.in ${PROJECT_BINARY_DIR}/icon.rc )
    configure_file( Resource_files/windows/version.rc.in ${PROJECT_BINARY_DIR}/version.rc )
    set( WINDOWS_RC_FILES
         ${PROJECT_BINARY_DIR}/icon.rc
         ${PROJECT_BINARY_DIR}/version.rc
         )
    list( APPEND ALL_SOURCES ${WINDOWS_RC_FILES} )
    source_group( "Resources" FILES {$WINDOWS_RC_FILES} )
endif()

#############################################################################

# Apple bundle configuration
if( APPLE )
    # TODO: put these in some sort of add_custom_command( TARGET ${PROJECT_NAME} PRE_BUILD COMMAND ...)
    # also delete the Sigil.app folder as PRE_BUILD of Sigil executable

    # Qt6 gets shiny new(ish) teal icons
    set( ICON_SRC_PATH  ${PROJECT_SOURCE_DIR}/Resource_Files/icon/app_icons_alt/Sigil.icns )

    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/Resources" )
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/polyfills" )
    execute_process(COMMAND cp "${MATHJAX_CUSTOM}" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/polyfills" )
    execute_process(COMMAND cp "${ICON_SRC_PATH}" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/Resources" )
    execute_process(COMMAND cp "${PROJECT_SOURCE_DIR}/Resource_Files/icon/epub.icns" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/Resources" )
    # Create translation directory.
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/translations" )
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/hunspell_dictionaries" )
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/plugin_launchers" )
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/plugin_launchers/python" )
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/python3lib" )
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/lib" )
    execute_process(COMMAND mkdir -p "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Sigil.app/Contents/examples" )

    if ( PKG_SYSTEM_PYTHON )
        configure_file( Resource_Files/python_pkg/osx_add_python_framework6.py ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/osx_add_python_framework6.py )
    endif()

    # Copy the PLIST file...
    execute_process(COMMAND cp "${PROJECT_SOURCE_DIR}/Resource_Files/mac/MacOSXBundleInfo.plist" "${PROJECT_BINARY_DIR}" )

    # ...and set the Sigil version string
    execute_process(COMMAND sed -i "" -e "s/SGVERSION/${SIGIL_FULL_VERSION}/g" "${PROJECT_BINARY_DIR}/MacOSXBundleInfo.plist" )
endif()

#############################################################################

# We need to pick up the ui*.h files,
# and the headers for the linked-to libraries.
# The directories are in reverse order because we're using before to
# put our include dirs before any system ones.
include_directories( BEFORE
                     ${HUNSPELL_INCLUDE_DIRS}
                     ${PCRE2_INCLUDE_DIRS}
                     ${MINIZIP_INCLUDE_DIRS}
                     ${ZLIB_INCLUDE_DIRS}
                     ${PYTHON_INCLUDE_DIRS}
                     ${GUMBO_INCLUDE_DIRS}
                     ${LEXBOR_INCLUDE_DIRS}
                     ${CMAKE_CURRENT_SOURCE_DIR}
                     ${CMAKE_CURRENT_BINARY_DIR} )

#############################################################################

# We make bundles for Mac OS X 
if ( APPLE )
    add_executable( ${PROJECT_NAME} MACOSX_BUNDLE ${ALL_SOURCES} )
    set_target_properties( ${PROJECT_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${PROJECT_BINARY_DIR}/MacOSXBundleInfo.plist )
    set_target_properties(${PROJECT_NAME} PROPERTIES CMAKE_SKIP_BUILD_RPATH  TRUE)
# ...and a normal executable for everything else.
else()
    add_executable( ${PROJECT_NAME} WIN32 ${ALL_SOURCES} )
endif()

# LIBS_TO_LINK for all platforms
set( LIBS_TO_LINK ${HUNSPELL_LIBRARIES} ${PCRE2_LIBRARIES} ${GUMBO_LIBRARIES} ${LEXBOR_LIBRARIES} ${MINIZIP_LIBRARIES} OpenCC::OpenCC Sigil::HarfBuzzSubset
                  Qt6::Core5Compat Qt6::Widgets  Qt6::Xml  Qt6::PrintSupport  Qt6::WebEngineCore
                  Qt6::WebEngineWidgets  Qt6::Network  Qt6::Concurrent Qt6::Svg)

# Additions to LIBS_TO_LINK for Python3
set( _BUNDLED_PYVER "${Python3_VERSION_MAJOR}.${Python3_VERSION_MINOR}" )
message(STATUS "Using newer Python3::Python target to link to Python")
list( APPEND LIBS_TO_LINK Python3::Python EXPAT::EXPAT LibXml2::LibXml2 )

set( SIGIL_CORE_PYTHON_REQUIREMENTS ${CMAKE_SOURCE_DIR}/src/Resource_Files/python_pkg/requirements-core.txt )
set( SIGIL_WINDOWS_PYTHON_REQUIREMENTS ${CMAKE_SOURCE_DIR}/src/Resource_Files/python_pkg/requirements-windows.txt )
set( SIGIL_CORE_PYTHON_CACHE_DIR ${SIGIL_PYTHON_CACHE_DIR}/core )
set_property( TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS ${SIGIL_CORE_PYTHON_REQUIREMENTS} )
# QtUiTools needed for PySide plugins
if ( APPLE )
    list( APPEND LIBS_TO_LINK Qt6::UiTools )
endif()

target_link_libraries( ${PROJECT_NAME} ${LIBS_TO_LINK} Threads::Threads )
# Direct target builds (including IDE Build Before Run) need the external icon resources.
add_dependencies( ${PROJECT_NAME} sigil_opencc_data main fluent material )
if ( NOT APPLE )
    add_dependencies( ${PROJECT_NAME} sigil_build_tree_resources )
endif()
target_compile_definitions( ${PROJECT_NAME} PRIVATE
    SIGIL_OPENCC_BUILD_DATA_DIR="${SIGIL_OPENCC_DATA_DIR}"
)

if( APPLE )
    set( SIGIL_OPENCC_APP_DATA_DIR "$<TARGET_BUNDLE_DIR:${PROJECT_NAME}>/Contents/opencc" )
else()
    set( SIGIL_OPENCC_APP_DATA_DIR "$<TARGET_FILE_DIR:${PROJECT_NAME}>/opencc" )
endif()
add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${SIGIL_OPENCC_APP_DATA_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${SIGIL_OPENCC_DATA_DIR}" "${SIGIL_OPENCC_APP_DATA_DIR}"
    VERBATIM
)

#############################################################################

# needed for correct static header inclusion
if( NOT USE_SYSTEM_LIBS OR NOT PCRE2_FOUND )
    add_definitions( -DPCRE2_STATIC )
endif()

# Speed up stirng building
add_definitions( -DQT_USE_FAST_CONCATENATION )
add_definitions( -DQT_USE_FAST_OPERATOR_PLUS )

#############################################################################

# "Link time code generation" flags for MSVC
if( MSVC )
    add_definitions( /DUNICODE /D_UNICODE /DHAVE_ROUND )
    set( CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /MP")
    set( CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /Oi /GL" )
    set( CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /LTCG" )

    # Use our custom manifest file
    set(MANIFEST_FILE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/Resource_Files/windows/${PROJECT_NAME}.exe.appmanifest")
    set_target_properties(${PROJECT_NAME} PROPERTIES
        LINK_FLAGS "/MANIFEST:NO"
    )
    # Embed the manifest using mt.exe in a post-build step
    add_custom_command(
        TARGET ${PROJECT_NAME}
        POST_BUILD
        COMMAND mt.exe
            -manifest "${MANIFEST_FILE_PATH}"
            -outputresource:"$<TARGET_FILE:${PROJECT_NAME}>";#1
        COMMENT "Embedding custom manifest into ${PROJECT_NAME}.exe"
        )

# "Print all warnings" flag for GCC
elseif( CMAKE_COMPILER_IS_GNUCXX )
    add_definitions( -Wall )
endif()

#############################################################################

get_target_property(QMAKE_EXECUTABLE Qt6::qmake LOCATION)
function(QUERY_QMAKE VAR RESULT)
    execute_process(
        COMMAND ${QMAKE_EXECUTABLE} -query ${VAR}
        ERROR_VARIABLE error_code
        OUTPUT_VARIABLE output
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(NOT error_code)
        file(TO_CMAKE_PATH "${output}" output)
        set(${RESULT} ${output} PARENT_SCOPE)
    endif(NOT error_code)
endfunction(QUERY_QMAKE)

# For Mac, add frameworks and make a DMG
if( APPLE )
    query_qmake(QT_INSTALL_TRANSLATIONS QT_TRANSLATIONS_DIR)

    # Set a define that sigil_constants.cpp can then access
    set_property (
        SOURCE sigil_constants.cpp
        PROPERTY COMPILE_DEFINITIONS
        SIGIL_FULL_VERSION="${SIGIL_FULL_VERSION}"
        DONT_CHECK_UPDATES=${DISABLE_UPDATE_CHECK}
        _BUNDLED_PYVER="${_BUNDLED_PYVER}"
    )

    if(CMAKE_GENERATOR STREQUAL Xcode)
        set( WORK_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Release" )
    else()
        set( WORK_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}" )
    endif()
    set( MAIN_PACKAGE_DIR ${WORK_DIR}/Sigil.app )

    if ("${CODE_SIGN_ID}" STREQUAL "")
        add_custom_target(  addframeworks
                            COMMAND macdeployqt Sigil.app
                            WORKING_DIRECTORY ${WORK_DIR} )
#                            DEPENDS ${PROJECT_NAME} )
    else()
        add_custom_target(  addframeworks
                            COMMAND macdeployqt  Sigil.app -codesign="${CODE_SIGN_ID}"
                            WORKING_DIRECTORY ${WORK_DIR}
                            DEPENDS ${PROJECT_NAME} )
    endif()

    # Keep the runnable app's catalogs synchronized even when a translation is
    # the only changed input. A POST_BUILD command on Sigil does not run when
    # Ninja regenerates a .qm without relinking the executable.
    set( SIGIL_APP_QM_FILES )
    foreach( QM IN LISTS QM_FILES )
        get_filename_component( QM_FILENAME "${QM}" NAME )
        set( APP_QM "${WORK_DIR}/Sigil.app/Contents/translations/${QM_FILENAME}" )
        add_custom_command(
            OUTPUT "${APP_QM}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${WORK_DIR}/Sigil.app/Contents/translations"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${QM}" "${APP_QM}"
            DEPENDS "${QM}"
            COMMENT "Syncing ${QM_FILENAME} into Sigil.app"
            VERBATIM
        )
        list( APPEND SIGIL_APP_QM_FILES "${APP_QM}" )
    endforeach()
    add_custom_target( sigil_app_translations ALL DEPENDS ${SIGIL_APP_QM_FILES} )
    add_dependencies( ${PROJECT_NAME} sigil_app_translations )
    foreach( QM ${QM_FILES} )
        # Copy Qt's qm files that coincide with the above
        # message( "QM = ${QM}")
        string( REGEX REPLACE "(.*)(sigil_)(.*)(\\.qm)" "\\1;\\2;\\3;\\4" PATH_ELEMENTS "${QM}" )
        list( GET PATH_ELEMENTS 2 LANG_ID )
        # message( "LANG_ID = ${LANG_ID}")
        set( QTBASE_QM ${QT_TRANSLATIONS_DIR}/qtbase_${LANG_ID}.qm )
        # message( "QTBASE_QM = ${QTBASE_QM}" )
        if(IS_DIRECTORY "${QTBASE_QM}" )
            add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND cp ${QTBASE_QM} ${WORK_DIR}/Sigil.app/Contents/translations/ )
        endif()
    endforeach( QM )
    add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND cp ${CMAKE_SOURCE_DIR}/src/Resource_Files/dictionaries/* ${WORK_DIR}/Sigil.app/Contents/hunspell_dictionaries )
    add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND cp -r ${CMAKE_SOURCE_DIR}/src/Resource_Files/plugin_launchers/python/* ${WORK_DIR}/Sigil.app/Contents/plugin_launchers/python )
    add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND cp -r ${CMAKE_SOURCE_DIR}/src/Resource_Files/python3lib/* ${WORK_DIR}/Sigil.app/Contents/python3lib )

    # A normal macOS Debug build does not copy the release Python.framework.
    # Give the KFX worker a dedicated in-bundle development entry, backed by
    # the exact interpreter CMake selected, so native modules in python3lib
    # cannot be loaded by an unrelated Python from preferences or PATH.
    if ( NOT PKG_SYSTEM_PYTHON )
        set( SIGIL_DEBUG_PYTHON_BIN
             ${WORK_DIR}/Sigil.app/Contents/python-runtime/bin/python3 )
        add_custom_command(
            TARGET ${PROJECT_NAME}
            POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                    -DSIGIL_CONFIG=$<CONFIG>
                    -DSIGIL_SOURCE_PYTHON=${Python3_EXECUTABLE}
                    -DSIGIL_DESTINATION_PYTHON=${SIGIL_DEBUG_PYTHON_BIN}
                    -P ${CMAKE_SOURCE_DIR}/ci_scripts/link_debug_python.cmake
            COMMENT "Preparing the macOS Debug internal Python runtime entry"
            VERBATIM
        )
    endif()

    if ( PKG_SYSTEM_PYTHON )
        set( PY_INTERP ${Python3_EXECUTABLE} )

        add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND ${PY_INTERP} ARGS ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/osx_add_python_framework6.py )
        message(STATUS "Using ${PY_INTERP} to bundle python")
    endif()
    if ( Python3_EXECUTABLE )
        set( SIGIL_PYTHON_VERIFY_ARGS
             --requirements ${SIGIL_CORE_PYTHON_REQUIREMENTS}
             --site-packages ${WORK_DIR}/Sigil.app/Contents/python3lib )
        if ( PKG_SYSTEM_PYTHON )
            list( APPEND SIGIL_PYTHON_VERIFY_ARGS
                  --site-packages ${WORK_DIR}/Sigil.app/Contents/Frameworks/Python.framework/Versions/${_BUNDLED_PYVER}/lib/python${_BUNDLED_PYVER}/site-packages
                  --extra-import PySide6 )
        endif()
        add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD
                            COMMAND ${Python3_EXECUTABLE}
                                    ${CMAKE_SOURCE_DIR}/src/Resource_Files/python_pkg/sync_python_packages.py
                                    --requirements ${SIGIL_CORE_PYTHON_REQUIREMENTS}
                                    --cache-dir ${SIGIL_CORE_PYTHON_CACHE_DIR}
                                    --dest ${WORK_DIR}/Sigil.app/Contents/python3lib
                                    --copy-all
                            COMMENT "Syncing cached Python runtime packages into Sigil.app"
                            VERBATIM )
        add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD
                            COMMAND ${Python3_EXECUTABLE} -I -S
                                    ${CMAKE_SOURCE_DIR}/ci_scripts/verify_bundled_python.py
                                    ${SIGIL_PYTHON_VERIFY_ARGS}
                            COMMENT "Verifying bundled Python runtime packages"
                            VERBATIM )
        if ( PKG_SYSTEM_PYTHON )
            set( SIGIL_KFX_PROBE_PYTHON
                 ${WORK_DIR}/Sigil.app/Contents/Frameworks/Python.framework/Versions/${_BUNDLED_PYVER}/bin/python3 )
        else()
            set( SIGIL_KFX_PROBE_PYTHON ${SIGIL_DEBUG_PYTHON_BIN} )
        endif()
        if ( SIGIL_KFX_PROBE_PYTHON )
            add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD
                                COMMAND ${SIGIL_KFX_PROBE_PYTHON} -I -S
                                        ${WORK_DIR}/Sigil.app/Contents/python3lib/sigil_kfx_import/bootstrap.py
                                        --probe-imports
                                COMMENT "Verifying KFX worker can import bundled PIL/lxml/bs4"
                                VERBATIM )
        endif()
    endif()
    add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND cp ${PROJECT_BINARY_DIR}/*.rcc ${WORK_DIR}/Sigil.app/Contents/Resources/ )
    add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND cp ${CMAKE_SOURCE_DIR}/src/Resource_Files/examples/* ${WORK_DIR}/Sigil.app/Contents/examples )
    add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND cp ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/../lib/*.dylib ${WORK_DIR}/Sigil.app/Contents/lib/ )
    add_custom_command( TARGET ${PROJECT_NAME} POST_BUILD COMMAND install_name_tool -rpath ${CMAKE_BINARY_DIR}/lib "@executable_path/../lib" ${WORK_DIR}/Sigil.app/Contents/MacOS/Sigil )

# For Linux and Windows, provide binary installers.
# For this to work on Windows, Inno Setup's iscc compiler needs to be installed and on the system path.
elseif (MSVC)
    query_qmake(QT_INSTALL_LIBS QT_LIBRARY_DIR)
    query_qmake(QT_INSTALL_BINS QT_INSTALL_BINS)
    query_qmake(QT_INSTALL_PLUGINS QT_PLUGINS_DIR)
    query_qmake(QT_INSTALL_TRANSLATIONS QT_TRANSLATIONS_DIR)

    # Set a define that sigil_constants.cpp can then access
    set_property (
        SOURCE sigil_constants.cpp
        PROPERTY COMPILE_DEFINITIONS
        SIGIL_FULL_VERSION="${SIGIL_FULL_VERSION}"
        DONT_CHECK_UPDATES=${DISABLE_UPDATE_CHECK}
    )

    set( TEMP_PACKAGE_DIR ${CMAKE_BINARY_DIR}/temp_folder )
    set( MAIN_PACKAGE_DIR ${TEMP_PACKAGE_DIR}/Sigil )
    set( OUTPUT_PACKAGE_DIR ${CMAKE_BINARY_DIR}/installer )
    set( PYTHON_DEST_DIR ${MAIN_PACKAGE_DIR}/python3 )
    # Qt6 gets shiny new(ish) teal icons
    set( ICON_SRC_PATH  ${PROJECT_SOURCE_DIR}/Resource_Files/icon/app_icons_alt )
    # Custom jxl imageformat plugin location (if present)
    set( JXL_PLUGIN_SRC_PATH ${QT_PLUGINS_DIR}/imageformats/qjpegxl6.dll )

    # ISS conf file for the Inno Setup compiler
    # We first create a CMake configured version of the ISS file,
    # and then we copy it to the temp folder every time we need to build the installer.
    if ( NOT DEFINED INNO_COMP )
        set( INNO_COMP zip/7 )
    endif()
    set( ISS_MAIN_LOCATION ${CMAKE_SOURCE_DIR}/installer/Sigil.iss  )
    set( ISS_CONFIGURED_LOCATION ${CMAKE_BINARY_DIR}/Sigil_configured.iss )
    set( ISS_TEMP_LOCATION ${CMAKE_BINARY_DIR}/temp_folder/Sigil_configured.iss )

    # Specify platform var for Inno
    if ( 64_BIT_PLATFORM )
        # Used in the ISS CMake configuration
        set( ISS_ARCH "x64compatible" )
        set( ISS_SETUP_FILENAME_PLATFORM "-x64" )
    endif()

    # Creates a copy of the ISS file in ${ISS_CONFIGURED_LOCATION} and then configures it
    # Used in the ISS CMake configuration
    set( LICENSE_LOCATION ${CMAKE_SOURCE_DIR}/installer/win_installer_note.txt  )
    configure_file( ${ISS_MAIN_LOCATION} ${ISS_CONFIGURED_LOCATION} )

    if ( PKG_SYSTEM_PYTHON )
        configure_file( Resource_Files/python_pkg/python_paths6.py ${CMAKE_BINARY_DIR}/python_paths6.py )
        configure_file( Resource_Files/python_pkg/windows_python_gather6.py ${CMAKE_BINARY_DIR}/windows_python_gather6.py COPYONLY )
    endif()

    # Run Inno Setup's iscc compiler (*AFTER* all the PRE_BUILD custom commands execute)
    add_custom_target(  makeinstaller
        COMMAND cmake -E echo "For this to work, Inno Setup's iscc compiler needs to be installed and on the system path."
        COMMAND iscc ${ISS_TEMP_LOCATION} )

    # Intermediate step to create folders and copy files
    set( TARGET_FOR_COPY copyfiles )
    add_custom_target(  copyfiles
                        COMMENT "Copying installer files to temporary location..."
                        DEPENDS ${PROJECT_NAME} )

    add_dependencies( makeinstaller copyfiles )

    # Copy ISS file to temp folder location
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
                        COMMAND cmake -E copy ${ISS_CONFIGURED_LOCATION} ${ISS_TEMP_LOCATION} )

    # windeployqt
    if ( PACKAGE_PYSIDE6 )
        # Sigil doesn't need QtUiTools or QtOpenGlWidgets to function,
        # but Pyside6 needs them to use the QUiLoader feature.
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND
        ${QT_INSTALL_BINS}/windeployqt.exe --release --no-translations --no-compiler-runtime --dir ${MAIN_PACKAGE_DIR} 
            --libdir ${MAIN_PACKAGE_DIR} -openglwidgets ${MAIN_PACKAGE_DIR}/${PROJECT_NAME}${CMAKE_EXECUTABLE_SUFFIX} )
    else()
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND
        ${QT_INSTALL_BINS}/windeployqt.exe --release --no-translations --no-compiler-runtime --dir ${MAIN_PACKAGE_DIR} 
            --libdir ${MAIN_PACKAGE_DIR} ${MAIN_PACKAGE_DIR}/${PROJECT_NAME}${CMAKE_EXECUTABLE_SUFFIX} )
    endif()

    # ImageTab/AdjustImage decode WebP via Qt's qwebp plugin, not WebEngine.
    # qtbase only ships gif/ico/jpeg; qwebp comes from the qtimageformats
    # module. A configure-time EXISTS skip used to hide a Qt install that
    # never had the plugin, and the Windows package then reported
    # "The Qt WebP plugin is not available."
    set( SIGIL_QT_WEBP_PLUGIN "${QT_PLUGINS_DIR}/imageformats/qwebp.dll" )
    if ( NOT EXISTS "${SIGIL_QT_WEBP_PLUGIN}" )
        message( FATAL_ERROR
            "Qt WebP plugin not found at ${SIGIL_QT_WEBP_PLUGIN}. "
            "Install the qtimageformats module "
            "(aqt install-qt ... -m qtimageformats) before building the Windows package." )
    endif()
    add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD
        COMMAND cmake -E make_directory "${MAIN_PACKAGE_DIR}/imageformats"
        COMMAND cmake -E copy_if_different
            "${SIGIL_QT_WEBP_PLUGIN}"
            "${MAIN_PACKAGE_DIR}/imageformats/qwebp.dll"
        COMMENT "Copying Qt WebP image plugin into the Windows package" )
    add_custom_command( TARGET makeinstaller PRE_BUILD
        COMMAND ${CMAKE_COMMAND}
            -D "SIGIL_REQUIRED_FILE=${MAIN_PACKAGE_DIR}/imageformats/qwebp.dll"
            -P "${CMAKE_SOURCE_DIR}/ci_scripts/require_exists.cmake"
        COMMENT "Verifying qwebp.dll is staged for the Windows installer" )
    message( STATUS "Bundling Qt WebP image plugin from ${QT_PLUGINS_DIR}/imageformats." )

    # Because PySide6 needs Q6tUiTools, but windeploy can't deploy it for some stupid reason when Sigil doesn't need it!!
    set( UITOOLS ${QT_INSTALL_BINS}/Qt6UiTools.dll )
    if ( EXISTS ${UITOOLS} )
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${UITOOLS} ${MAIN_PACKAGE_DIR} )
    endif()

    # Copy any ICU DLLs shipped by Qt's Windows runtime to the app root.
    # Some Qt CI packages ship these as icudt*/icuin*/icuuc* (e.g. icu*74),
    # while the standard aqtinstall MSVC packages are built against native
    # Windows APIs and ship no ICU DLLs at all. Copy them when present, but do
    # not fail packaging when they are absent.
    file( GLOB ICU_LIBS
        ${QT_INSTALL_BINS}/icudt*.dll
        ${QT_INSTALL_BINS}/icuin*.dll
        ${QT_INSTALL_BINS}/icuuc*.dll
    )
    # The unversioned icuuc.dll is a stale/incorrect artifact that is not part
    # of the versioned ICU runtime (icudt*/icuin*/icuuc* with a version suffix,
    # e.g. icu*74). Never bundle it.
    list( FILTER ICU_LIBS EXCLUDE REGEX "/icuuc\\.dll$" )
    list( LENGTH ICU_LIBS ICU_PATHS_LEN )
    if( ICU_PATHS_LEN GREATER 0 )
        message( STATUS "Bundling ${ICU_PATHS_LEN} Qt ICU DLL(s) from ${QT_INSTALL_BINS}." )
        foreach( ICU ${ICU_LIBS} )
            add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy "${ICU}" "${MAIN_PACKAGE_DIR}" )
        endforeach()
    else()
        message( STATUS "No Qt ICU DLLs found under ${QT_INSTALL_BINS}; assuming Qt was built without a separate ICU dependency." )
    endif()

    # Defensively remove any stray unversioned icuuc.dll from the package dir
    # before the installer is built. It may be deposited by windeployqt or copied
    # from elsewhere (it is not necessarily present in the custom Qt), so this
    # runs regardless of where it came from. cmake -E rm -f does not fail when
    # the file is absent.
    add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD
        COMMAND cmake -E rm -f "${MAIN_PACKAGE_DIR}/icuuc.dll" )

    # windeploy doesn't always want to pick up our custom jxl imageformat plugin so copy it manually if it exists.
    if ( EXISTS ${JXL_PLUGIN_SRC_PATH} )
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${JXL_PLUGIN_SRC_PATH} ${MAIN_PACKAGE_DIR}/imageformats/ )
    endif()

    # Copy the translation qm files
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD COMMAND cmake -E make_directory ${MAIN_PACKAGE_DIR}/translations/ )
    foreach( QM ${QM_FILES} )
        # Copy Sigil's qm files
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${QM} ${MAIN_PACKAGE_DIR}/translations/ )
        # Copy Qt's qm files that coincide with the above
        # message( "QM = ${QM}")
        string( REGEX REPLACE "(.*)(sigil_)(.*)(\\.qm)" "\\1;\\2;\\3;\\4" PATH_ELEMENTS "${QM}" )
        list( GET PATH_ELEMENTS 2 LANG_ID )
        # message( "LANG_ID = ${LANG_ID}")
        set( QTBASE_QM ${QT_TRANSLATIONS_DIR}/qtbase_${LANG_ID}.qm )
        # message( "QTBASE_QM = ${QTBASE_QM}" )
        if ( EXISTS ${QTBASE_QM} )
            add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${QTBASE_QM} ${MAIN_PACKAGE_DIR}/translations/ )
        endif()
    endforeach( QM )

    # Extract the MathJax polyfill archive into the package directory
    set( MATHJAX_CUSTOM_DEST ${MAIN_PACKAGE_DIR}/polyfills )
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD COMMAND cmake -E make_directory ${MATHJAX_CUSTOM_DEST} )
    add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${MATHJAX_CUSTOM} ${MATHJAX_CUSTOM_DEST} )

    # Copy the dictionary files
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD COMMAND cmake -E make_directory ${MAIN_PACKAGE_DIR}/hunspell_dictionaries/ )
    foreach( DIC ${DIC_FILES} )
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${DIC} ${MAIN_PACKAGE_DIR}/hunspell_dictionaries/ )
    endforeach( DIC )

    # Copy OpenCC conversion profiles and dictionaries
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD COMMAND cmake -E make_directory ${MAIN_PACKAGE_DIR}/opencc/ )
    add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy_directory ${SIGIL_OPENCC_DATA_DIR} ${MAIN_PACKAGE_DIR}/opencc/ )

    # Copy the plugin launcher files
    add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy_directory ${CMAKE_SOURCE_DIR}/src/Resource_Files/plugin_launchers/python ${MAIN_PACKAGE_DIR}/plugin_launchers/python )

    # Copy python3lib
    add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy_directory ${CMAKE_SOURCE_DIR}/src/Resource_Files/python3lib ${MAIN_PACKAGE_DIR}/python3lib )

    # Create python virtual environment
    if ( PKG_SYSTEM_PYTHON )
        set( PY_INTERP ${Python3_EXECUTABLE} )
        # windows_python_gather6.py creates the embedded interpreter under
        # MAIN_PACKAGE_DIR, where it loads Lib/site-packages at runtime.
        set( SIGIL_WINDOWS_PYTHON_SITE_PACKAGES ${MAIN_PACKAGE_DIR}/Lib/site-packages )
        message(STATUS "Using ${PY_INTERP} to bundle python")
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD
                            COMMAND ${PY_INTERP} ARGS ${CMAKE_BINARY_DIR}/windows_python_gather6.py )
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD
                            COMMAND ${PY_INTERP}
                                    ${CMAKE_SOURCE_DIR}/src/Resource_Files/python_pkg/sync_python_packages.py
                                    --requirements ${SIGIL_WINDOWS_PYTHON_REQUIREMENTS}
                                    --cache-dir ${SIGIL_CORE_PYTHON_CACHE_DIR}
                                    --dest ${SIGIL_WINDOWS_PYTHON_SITE_PACKAGES}
                                    --copy-all
                            COMMENT "Syncing complete Python dependency tree into Windows package"
                            VERBATIM )
        set( SIGIL_WINDOWS_PYTHON_VERIFY_ARGS
             --requirements ${SIGIL_WINDOWS_PYTHON_REQUIREMENTS}
             --site-packages ${SIGIL_WINDOWS_PYTHON_SITE_PACKAGES} )
        if ( PACKAGE_PYSIDE6 )
            list( APPEND SIGIL_WINDOWS_PYTHON_VERIFY_ARGS --extra-import PySide6 )
        endif()
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD
                            COMMAND ${PY_INTERP} -I -S
                                    ${CMAKE_SOURCE_DIR}/ci_scripts/verify_bundled_python.py
                                    ${SIGIL_WINDOWS_PYTHON_VERIFY_ARGS}
                            COMMENT "Verifying bundled Python runtime packages"
                            VERBATIM )
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD
                            COMMAND ${MAIN_PACKAGE_DIR}/python3.exe -I -S
                                    ${MAIN_PACKAGE_DIR}/python3lib/sigil_kfx_import/bootstrap.py
                                    --probe-imports
                            COMMENT "Verifying KFX worker can import bundled PIL/lxml/bs4"
                            VERBATIM )
    endif()

    # Add external binary resource files
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD COMMAND cmake -E make_directory ${MAIN_PACKAGE_DIR}/iconthemes/ )
    add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${EXT_RCC_FILES} ${MAIN_PACKAGE_DIR}/iconthemes )

    # Copy the example files
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD COMMAND cmake -E make_directory ${MAIN_PACKAGE_DIR}/examples/ )
    foreach( EXAMPLE ${EXAMPLE_FILES} )
        add_custom_command( TARGET ${TARGET_FOR_COPY} POST_BUILD COMMAND cmake -E copy ${EXAMPLE} ${MAIN_PACKAGE_DIR}/examples/ )
    endforeach( EXAMPLE )

    # Copy hunspell and gumbo dlls to program directory
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
                        COMMAND cmake -E copy ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/hunspell.dll ${MAIN_PACKAGE_DIR} )
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
                        COMMAND cmake -E copy ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/sigilgumbo.dll ${MAIN_PACKAGE_DIR} )

    # Set the path of the application executable
    set( EXE_PATH ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${PROJECT_NAME}${CMAKE_EXECUTABLE_SUFFIX} )

    # Copy the application executable
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
                        COMMAND cmake -E copy ${EXE_PATH} ${MAIN_PACKAGE_DIR} )

    # Copy the Changelog
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
                        COMMAND cmake -E copy ${CMAKE_SOURCE_DIR}/ChangeLog.txt ${MAIN_PACKAGE_DIR} )

    # Copy the license file
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
                        COMMAND cmake -E copy ${CMAKE_SOURCE_DIR}/COPYING.txt ${MAIN_PACKAGE_DIR} )

    # The folder for miscellaneous files (icon files etc.)
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD COMMAND cmake -E make_directory ${MAIN_PACKAGE_DIR}/misc/ )

    # Copy the icon file (used on Linux for the application icon)
    add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
                        COMMAND cmake -E copy ${ICON_SRC_PATH}/app_icon_48.png ${MAIN_PACKAGE_DIR}/misc/ )

    # Copy the SGF ICO file (used on Windows as the SGF file type icon)
    #add_custom_command( TARGET ${TARGET_FOR_COPY} PRE_BUILD
    #                    COMMAND cmake -E copy ${PROJECT_SOURCE_DIR}/Resource_Files/icon/sgf.ico ${MAIN_PACKAGE_DIR}/misc/ )

    # Remove the temp directory used for building the installer
    add_custom_command( TARGET makeinstaller POST_BUILD
                        COMMAND cmake -E remove_directory ${TEMP_PACKAGE_DIR}
                        COMMENT "Removing temporary directory..." )
endif()

#############################################################################
# You can change the install location by
# running cmake like this:
#
#   cmake -DCMAKE_INSTALL_PREFIX=/new/install/prefix
#
# By default, the prefix is /usr/local
#
# You can also control the share installation location
#
#   cmake -DSHARE_INSTALL_PREFIX=/new/share/install/prefix
#
# By default, the prefix is the same as CMAKE_INSTALL_PREFIX
#
# Use 'make install' to install normally
#
#
if( UNIX AND NOT APPLE )
    # Leave these so package future packaging scripts can find Qt and its plugins.
    query_qmake(QT_INSTALL_LIBS QT_LIBRARY_DIR)
    query_qmake(QT_INSTALL_PLUGINS QT_PLUGINS_DIR)

    if( APPIMAGE_BUILD )
        if( INCLUDE_GIT_SHORT_SHA )
            execute_process(
                COMMAND git rev-parse --short HEAD
                OUTPUT_VARIABLE GIT_COMMIT_SHORT_SHA
                OUTPUT_STRIP_TRAILING_WHITESPACE
            )
            set( APPIMAGE_FULL_VERSION "${SIGIL_FULL_VERSION}-${GIT_COMMIT_SHORT_SHA}" )
        else()
            set( APPIMAGE_FULL_VERSION "${SIGIL_FULL_VERSION}" )
        endif()
        # Write file that the appimage build process can use for naming the image
        file(WRITE "${CMAKE_BINARY_DIR}/appimage_version.txt" "${APPIMAGE_FULL_VERSION}")
    endif()

    if ( NOT SHARE_INSTALL_PREFIX )
        set ( SHARE_INSTALL_PREFIX ${CMAKE_INSTALL_PREFIX} )
    endif()

    set ( SIGIL_SHARE_ROOT "${SHARE_INSTALL_PREFIX}/share/sigil" )
    target_compile_definitions( ${PROJECT_NAME} PRIVATE
        SIGIL_OPENCC_INSTALL_DATA_DIR="${SIGIL_SHARE_ROOT}/opencc"
    )

    # Set some defines that sigil_constants.cpp can then access
    set_property (
        SOURCE sigil_constants.cpp
        PROPERTY COMPILE_DEFINITIONS
        SIGIL_SHARE_ROOT="${SIGIL_SHARE_ROOT}" DICTS_ARE_BUNDLED=${INSTALL_BUNDLED_DICTS}
        EXTRA_DICT_DIRS="${EXTRA_DICT_DIRS}" MATHJAX3_DIR="${MATHJAX3_DIR}"
        SIGIL_FULL_VERSION="${SIGIL_FULL_VERSION}" DONT_CHECK_UPDATES=${DISABLE_UPDATE_CHECK} VIRT_PYTHON_BIN="${Python3_EXECUTABLE}"
        _BUNDLED_PYVER="${_BUNDLED_PYVER}" _APPIMAGE_BUILD=${APPIMAGE_BUILD}
    )

    # Launch script for sigil
    set( LINUX_LAUNCH_INSTALL_SCRIPT_CONFIGURED ${CMAKE_BINARY_DIR}/sigil-sh_install_configured )
    set( SIGIL_EXECUTABLE ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${PROJECT_NAME}${CMAKE_EXECUTABLE_SUFFIX} )

    # Destination directory for our custom MathJax
    set( MATHJAX_CUSTOM_DEST "${CMAKE_BINARY_DIR}/polyfills" )
    # Remove previous directories
    if ( EXISTS ${MATHJAX_CUSTOM_DEST} )
        file( REMOVE_RECURSE ${MATHJAX_CUSTOM_DEST} )
    endif()
    # Create the polyfills dir and copy the MathJax custom build into it
    if ( NOT DEFINED MATHJAX3_DIR )
        file( MAKE_DIRECTORY ${MATHJAX_CUSTOM_DEST} )
        execute_process( COMMAND cmake -E copy ${MATHJAX_CUSTOM} ${MATHJAX_CUSTOM_DEST} )
    endif()

    # Configure Linux launch script
    configure_file( ${LINUX_LAUNCH_INSTALL_SCRIPT} ${LINUX_LAUNCH_INSTALL_SCRIPT_CONFIGURED} )

    if ( CMAKE_BUILD_TYPE STREQUAL "Debug")
        set( HUNSPELL_NAME ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/libhunspelld.so )
        set( GUMBO_NAME ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/libsigilgumbod.so )
    else()
        set( HUNSPELL_NAME ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/libhunspell.so )
        set( GUMBO_NAME ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/libsigilgumbo.so )
    endif()

    # Standard Linux 'make install'
    if( APPIMAGE_BUILD )
        install( TARGETS sigil DESTINATION ${CMAKE_INSTALL_BINDIR} )
    else()
        install( TARGETS sigil DESTINATION ${CMAKE_INSTALL_LIBDIR}/sigil )
        install( PROGRAMS ${LINUX_LAUNCH_INSTALL_SCRIPT_CONFIGURED} DESTINATION ${CMAKE_INSTALL_BINDIR} RENAME ${PROJECT_NAME} )
    endif()

    if( NOT USE_SYSTEM_LIBS OR NOT HUNSPELL_FOUND )
        if( APPIMAGE_BUILD )
            install( PROGRAMS ${HUNSPELL_NAME} DESTINATION ${CMAKE_INSTALL_LIBDIR} )
        else()
            install( PROGRAMS ${HUNSPELL_NAME} DESTINATION ${CMAKE_INSTALL_LIBDIR}/sigil )
        endif()
    endif()

    if( APPIMAGE_BUILD )
        install( PROGRAMS ${GUMBO_NAME} DESTINATION ${CMAKE_INSTALL_LIBDIR} )
    else()
        install( PROGRAMS ${GUMBO_NAME} DESTINATION ${CMAKE_INSTALL_LIBDIR}/sigil )
    endif()

    if( APPIMAGE_BUILD )
        install( PROGRAMS ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/exec_wrapper.so DESTINATION ${CMAKE_INSTALL_PREFIX}/optional )
    endif()

    if( BUILD_PATCHED_LIBXML2 )
        install( PROGRAMS ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/libsigilxml2.so.2.9.4 DESTINATION ${CMAKE_INSTALL_LIBDIR}/sigil )
        install( FILES ${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/libxml2.so.2 DESTINATION ${CMAKE_INSTALL_LIBDIR}/sigil )
    endif()

    set( LINUX_DESKTOP_FILE_CONFIGURED ${CMAKE_BINARY_DIR}/sigil.desktop )
    if( APPIMAGE_BUILD )
        configure_file( ${LINUX_DESKTOP_FILE} ${LINUX_DESKTOP_FILE_CONFIGURED} )
    else()
        configure_file( ${LINUX_DESKTOP_FILE} ${LINUX_DESKTOP_FILE_CONFIGURED} COPYONLY )
    endif()
    install( FILES ${LINUX_DESKTOP_FILE_CONFIGURED} DESTINATION ${SHARE_INSTALL_PREFIX}/share/applications/ )

    # Qt6 gets shiny new(ish) teal icons
    set( ICON_SRC_PATH  ${PROJECT_SOURCE_DIR}/Resource_Files/icon/app_icons_alt )
    if( INSTALL_HICOLOR_ICONS )
        set( ICON_SIZE 16 32 48 64 128 256 512)
        foreach( SIZE ${ICON_SIZE} )
            install( FILES ${ICON_SRC_PATH}/app_icon_${SIZE}.png DESTINATION
                               ${SHARE_INSTALL_PREFIX}/share/icons/hicolor/${SIZE}x${SIZE}/apps RENAME sigil.png )
        endforeach( SIZE )
        install( FILES ${ICON_SRC_PATH}/app_icon_scalable.svg DESTINATION
                               ${SHARE_INSTALL_PREFIX}/share/icons/hicolor/scalable/apps RENAME sigil.svg )
    else()
        install( FILES ${ICON_SRC_PATH}/${LINUX_DESKTOP_ICON_FILE} DESTINATION ${SHARE_INSTALL_PREFIX}/share/pixmaps RENAME sigil.png )
    endif()
    install( FILES ${QM_FILES} DESTINATION ${SIGIL_SHARE_ROOT}/translations/ )
    if ( INSTALL_BUNDLED_DICTS )
        install( FILES ${DIC_FILES} DESTINATION ${SIGIL_SHARE_ROOT}/hunspell_dictionaries/ )
    endif()
    install( FILES ${EXT_RCC_FILES} DESTINATION ${SIGIL_SHARE_ROOT}/iconthemes/ )
    install( DIRECTORY ${SIGIL_OPENCC_DATA_DIR}/ DESTINATION ${SIGIL_SHARE_ROOT}/opencc/
             FILES_MATCHING PATTERN "*.json" PATTERN "*.ocd2" PATTERN "LICENSE" )
    if ( MATHJAX3_DIR )
        # Fixme - we need to figure out how to specify svg with mml3 extension only for external mathjax
        # install( FILES ${CMAKE_SOURCE_DIR}/src/Resource_Files/polyfills/SIGIL_EBOOK_MML_SVG.js DESTINATION ${MATHJAX3_DIR}/config/local/ )
    else()
        install( FILES ${MATHJAX_CUSTOM} DESTINATION ${SIGIL_SHARE_ROOT}/polyfills/ )
    endif()
    install( DIRECTORY ${CMAKE_SOURCE_DIR}/src/Resource_Files/plugin_launchers/python/ DESTINATION ${SIGIL_SHARE_ROOT}/plugin_launchers/python )
    install( DIRECTORY ${CMAKE_SOURCE_DIR}/src/Resource_Files/python3lib/ DESTINATION ${SIGIL_SHARE_ROOT}/python3lib )
    install( FILES ${EXAMPLE_FILES} DESTINATION ${SIGIL_SHARE_ROOT}/examples/ )
endif()
