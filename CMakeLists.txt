cmake_minimum_required(VERSION 3.25)

# Suppress CMake 3.31+ policy warnings
if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.31.0") 
    cmake_policy(SET CMP0175 NEW)
endif()

# allows clang-based tools to work with the source:
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# This tells cmake we have goodies in the /cmake folder
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PamplejuceVersion)

# -----------------------------------------------------------------------
# Options
# -----------------------------------------------------------------------
option(CTRLRX_ENABLE_CPM "Enable CPM-based optional dependencies" OFF)
option(CTRLRX_USE_SYSTEM_JUCE "Use system-installed JUCE instead of vendored JUCE submodule" OFF)
option(CTRLRX_COPY_PLUGIN_AFTER_BUILD "Copy plugin artefacts to user/system plugin folders after build" OFF)
option(CTRLRX_USE_LUAJIT "Use LuaJIT instead of standard Lua" ON)

if(CTRLRX_ENABLE_CPM)
    include(CPM)
endif()

include(PamplejuceMacOS)
include(JUCEDefaults)

if(UNIX AND NOT APPLE)
    set(LINUX TRUE)
endif()

# -----------------------------------------------------------------------
# Project identity
# -----------------------------------------------------------------------
set(BASE_ID_NAME "CtrlrX")
set(PROJECT_NAME "${BASE_ID_NAME}")
set(CMAKE_CXX_STANDARD 14) 
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PLUGIN_DISPLAY_NAME "CtrlrX")
set(PRODUCT_NAME "CtrlrX")
set(COMPANY_NAME "CtrlrX Project")
set(BUNDLE_ID "com.${BASE_ID_NAME}.${PROJECT_NAME}")
set(FORMATS Standalone AU VST3)

project(${PROJECT_NAME} VERSION ${CURRENT_VERSION})

# -----------------------------------------------------------------------
# Linux System Packages
# -----------------------------------------------------------------------
if(LINUX)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(libudev REQUIRED libudev)
    pkg_check_modules(x11 REQUIRED x11)
    pkg_check_modules(zlib REQUIRED zlib)
    pkg_check_modules(gtk3 REQUIRED gtk+-3.0) 
    pkg_check_modules(webkit REQUIRED webkit2gtk-4.1)
    pkg_check_modules(curl REQUIRED libcurl)
    if(CTRLRX_USE_SYSTEM_JUCE)
        pkg_check_modules(flac QUIET flac)
        pkg_check_modules(vorbisfile QUIET vorbisfile)
        pkg_check_modules(vorbisenc QUIET vorbisenc)
        pkg_check_modules(vorbis QUIET vorbis)
        pkg_check_modules(ogg QUIET ogg)
    endif()

    include_directories(SYSTEM
        ${gtk3_INCLUDE_DIRS}
        ${webkit_INCLUDE_DIRS}
        ${x11_INCLUDE_DIRS}
        ${curl_INCLUDE_DIRS}
    )
    set(JUCE_USE_WEBKIT_4_1 ON CACHE INTERNAL "")
endif()

# -----------------------------------------------------------------------
# Subdirectories (JUCE)
# -----------------------------------------------------------------------
if(CTRLRX_USE_SYSTEM_JUCE)
    find_package(JUCE CONFIG REQUIRED)
    message(STATUS "Using system JUCE package")
else()
    add_subdirectory(JUCE)
    message(STATUS "Using vendored JUCE submodule")
endif()

# -----------------------------------------------------------------------
# Lua / LuaJIT Architecture Routing (Isolated cleanly)
# -----------------------------------------------------------------------
if(CTRLRX_USE_LUAJIT)
    # cmake/luajit/CMakeLists.txt builds the LuaJIT source vendored in
    # Source/Misc/luajit and defines the `libluajit` target. It carries the
    # LuaJIT include directories (both the source tree and the generated
    # headers) as INTERFACE include directories, so linking it is enough.
    #
    # It lives under cmake/ rather than in the vendored tree so that tree stays
    # pristine upstream; it finds the sources via CTRLRX_LUAJIT_SOURCE_DIR,
    # which defaults to Source/Misc/luajit. Generated files land in
    # ${CMAKE_BINARY_DIR}/cmake/luajit/gen/.
    add_subdirectory(cmake/luajit)
else()
    # FALLBACK: Standard Vanilla Lua 5.1 Configuration
    #
    # There is no library to build or link here. Source/Misc/lua/src/lua.c is a
    # self-contained Lua 5.1.4 amalgamation and is compiled straight into
    # SharedCode
    set(LUA_INCLUDE_TARGET "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/lua/include")
    message(STATUS "Lua: building the vendored Lua 5.1.4 amalgamation (CTRLRX_USE_LUAJIT=OFF)")
endif()

# -----------------------------------------------------------------------
# SDK Paths
# -----------------------------------------------------------------------
if("VST" IN_LIST FORMATS)
    juce_set_vst2_sdk_path("${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/vst2sdk")
endif()

if("AAX" IN_LIST FORMATS)
    juce_set_aax_sdk_path("${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/aax-sdk-2-8-1")
endif()

# -----------------------------------------------------------------------
# JUCE Plugin Target Configuration
# -----------------------------------------------------------------------
juce_add_plugin("${PROJECT_NAME}"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Source/Resources/Icons/ctrlrx_logo.svg"
    PLUGIN_NAME "${PLUGIN_DISPLAY_NAME}"
    COMPANY_NAME "${COMPANY_NAME}"
    BUNDLE_ID "${BUNDLE_ID}"
    COPY_PLUGIN_AFTER_BUILD ${CTRLRX_COPY_PLUGIN_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE cTrX
    PLUGIN_CODE cTrl
    FORMATS "${FORMATS}"
    IS_SYNTH TRUE
    IS_MIDI_EFFECT FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    PRODUCT_NAME "${PRODUCT_NAME}"
)

# --- Format Specific Overrides ---
if ("VST3" IN_LIST FORMATS)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        JUCE_PLUGIN_NAME "CtrlrX                          "
        JUCE_COMPANY_NAME "CtrlrX Project                  "
    )
endif()

if ("AU" IN_LIST FORMATS)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        JUCE_AU_MAIN_TYPE kAudioUnitType_MusicDevice
        JUCE_PLUGIN_NAME "CtrlrX                          "
        JUCE_COMPANY_NAME "CtrlrX Project                  "
    )
endif()

# -----------------------------------------------------------------------
# SharedCode Library & Source Files
# -----------------------------------------------------------------------
add_library(SharedCode INTERFACE)
include(SharedCodeDefaults)

# Optimization fix for LuaBind
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/luabind/src/object_rep.cpp"
    PROPERTIES COMPILE_FLAGS "-O0"
)

file(GLOB_RECURSE SourceFiles CONFIGURE_DEPENDS
    "Source/Misc/luabind/*.cpp" "Source/Misc/luabind/*.hpp"
    "Source/Misc/luabind/*.c" "Source/Misc/luabind/*.h"
    "Source/Misc/libusb/src/*.c" "Source/Misc/libusb/src/*.h"
    "Source/Misc/*.c*" "Source/Misc/*.h*"
    "Source/Core/*.cpp" "Source/Core/*.h"
    "Source/Lua/*.cpp" "Source/Lua/*.h"
    "Source/MIDI/*.cpp" "Source/MIDI/*.h"
    "Source/Native/*.cpp" "Source/Native/*.h"
    "Source/Plugin/*.cpp" "Source/Plugin/*.h"
    "Source/UIComponents/*.cpp" "Source/UIComponents/*.h"
)

if(NOT LINUX)
    list(FILTER SourceFiles EXCLUDE REGEX "CtrlrLinux\\.(cpp|h)$")
endif()

# Exclude generated/foreign sources
list(FILTER SourceFiles EXCLUDE REGEX ".*/Source/Misc/luajit/.*")

if(CTRLRX_USE_LUAJIT)
    # Vanilla Lua's symbols would collide with LuaJIT's, so keep it out.
    #
    # With CTRLRX_USE_LUAJIT=OFF it is compiled in instead.
    list(FILTER SourceFiles EXCLUDE REGEX ".*/Source/Misc/lua/src/.*")
endif()

list(FILTER SourceFiles EXCLUDE REGEX ".*/Source/Misc/luabind/(examples|build[^/]*|test|tests)/.*")
list(FILTER SourceFiles EXCLUDE REGEX ".*/Source/Lua/Deprecated/CtrlrLuaFile\\.cpp$")

target_sources(SharedCode INTERFACE ${SourceFiles})

# Base Include Paths
target_include_directories(SharedCode INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/rapidfuzz"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/luabind"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/libusb/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/boost"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Misc/vst2sdk"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/MIDI"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Core"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Core/CtrlrManager"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Core/CtrlrModulator"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Core/CtrlrPanel"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Native"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Plugin"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/UIComponents"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/Lua"
    "${CMAKE_CURRENT_SOURCE_DIR}/JuceLibraryCode"
)

# Conditional Engine Include Routing
if(NOT CTRLRX_USE_LUAJIT)
    target_include_directories(SharedCode INTERFACE "${LUA_INCLUDE_TARGET}")
endif()

target_compile_definitions(SharedCode INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    BOOST_BIND_GLOBAL_PLACEHOLDERS=1
    CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    VERSION="${CURRENT_VERSION}"
    # Block legacy libstdc++ compatibility types (e.g. std::auto_ptr).
    $<$<PLATFORM_ID:Linux>:_GLIBCXX_USE_DEPRECATED=0>
    $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>
)

target_compile_options(SharedCode INTERFACE
    $<$<OR:$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:AppleClang>,$<CXX_COMPILER_ID:GNU>>:-fPIC>
    # Not on Apple: universal builds also compile for arm64, where AppleClang 17 (Xcode 16.3+)
    # rejects -msse2. x86_64 has SSE2 as its baseline anyway.
    $<$<AND:$<OR:$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:GNU>>,$<NOT:$<PLATFORM_ID:Darwin>>>:-msse2>
)

if(UNIX)
    target_compile_options(SharedCode INTERFACE -w -Wno-implicit-fallthrough -Wno-maybe-uninitialized -Wno-missing-field-initializers -Wno-free-nonheap-object)
endif()

if(CTRLRX_USE_LUAJIT)
    target_compile_definitions(SharedCode INTERFACE CTRLRX_USE_LUAJIT=1)
endif()

# -----------------------------------------------------------------------
# ASSETS & BINARY DATA
# -----------------------------------------------------------------------
include(Assets)
include(XcodePrettify)

# -----------------------------------------------------------------------
# Link-time optimisation (Release only)
# -----------------------------------------------------------------------
# Added v8.0.100 CTRLRX_LTO, so that CI push and PR builds can skip LTO
#   THIN (default): ThinLTO on Clang and AppleClang, the release build. Full LTO merges the
#         whole program into one module in every final link and optimises it on one thread;
#         ThinLTO optimises each module on its own, on all cores.
#   FULL: full LTO, JUCE's juce_recommended_lto_flags (the release build before 8.0.100).
#   OFF:  no LTO. The fast CI builds use it: the link only joins the objects.
# MSVC has no ThinLTO: THIN and FULL both use JUCE's /GL + /LTCG.
# GCC has no ThinLTO either: THIN and FULL both use -flto=auto (GCC 10+) instead of JUCE's plain
# -flto. With -flto, GCC runs its LTRANS jobs in parallel only under a make jobserver; Ninja has
# none, so they run one after the other. The output doesn't depend on the number of jobs.
set(CTRLRX_LTO "THIN" CACHE STRING "Link-time optimisation in Release builds: THIN, FULL or OFF")
set_property(CACHE CTRLRX_LTO PROPERTY STRINGS THIN FULL OFF)
if(NOT CTRLRX_LTO MATCHES "^(THIN|FULL|OFF)$")
    message(FATAL_ERROR "CTRLRX_LTO must be THIN, FULL or OFF, not '${CTRLRX_LTO}'")
endif()

add_library(ctrlrx_lto_flags INTERFACE)
if(CTRLRX_LTO STREQUAL "OFF")
    # nothing
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 10)
    target_compile_options(ctrlrx_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=auto>)
    target_link_libraries(ctrlrx_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=auto>)
elseif(CTRLRX_LTO STREQUAL "THIN"
       AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$"
       AND NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(ctrlrx_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=thin>)
    target_link_libraries(ctrlrx_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=thin>)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
        # The Xcode 15 workaround of juce_recommended_lto_flags
        target_link_libraries(ctrlrx_lto_flags INTERFACE
            $<$<CONFIG:Release>:-Wl,-weak_reference_mismatches,weak>)
    endif()
else()
    target_link_libraries(ctrlrx_lto_flags INTERFACE juce::juce_recommended_lto_flags)
endif()
message(STATUS "CtrlrX: CTRLRX_LTO=${CTRLRX_LTO} (Release only)")

# -----------------------------------------------------------------------
# Linking
# -----------------------------------------------------------------------
target_link_libraries(SharedCode INTERFACE
    Assets  
    CtrlrManual
    juce_audio_basics
    juce_audio_devices
    juce_audio_formats
    juce_audio_plugin_client
    juce_audio_processors
    juce_audio_utils
    juce_core
    juce_cryptography
    juce_data_structures
    juce_events
    juce_graphics
    juce_gui_basics
    juce_gui_extra
    juce_product_unlocking
    juce::juce_recommended_config_flags
    ctrlrx_lto_flags
    juce::juce_recommended_warning_flags
)

# Enforce explicit static engine binary targeting
if(CTRLRX_USE_LUAJIT)
    target_link_libraries(SharedCode INTERFACE libluajit)
    if(APPLE)
        target_link_libraries(SharedCode INTERFACE "-framework Security")
    endif()
# else()
#   Nothing to link. Vanilla Lua is a SharedCode *source*, not a library.
endif()

if(LINUX)
    target_link_libraries(SharedCode INTERFACE
        ${x11_LIBRARIES}
        ${gtk3_LIBRARIES}
        ${webkit_LIBRARIES}
        ${libudev_LIBRARIES}
        ${zlib_LIBRARIES}
        ${curl_LIBRARIES}
    )

    if(CTRLRX_USE_SYSTEM_JUCE)
        if(flac_FOUND AND vorbisfile_FOUND AND vorbisenc_FOUND AND vorbis_FOUND AND ogg_FOUND)
            message(STATUS "Using system FLAC/Vorbis/Ogg codec libs with system JUCE")
            target_link_libraries(SharedCode
                INTERFACE
                ${flac_LIBRARIES}
                ${vorbisfile_LIBRARIES}
                ${vorbisenc_LIBRARIES}
                ${vorbis_LIBRARIES}
                ${ogg_LIBRARIES}
            )
        else()
            message(WARNING "System JUCE selected, but FLAC/Vorbis/Ogg libs were not all found. Disabling OGG/FLAC support.")
            target_compile_definitions(SharedCode
                INTERFACE
                JUCE_USE_FLAC=0
                JUCE_USE_OGGVORBIS=0
            )
        endif()
    endif()
endif()

# Final Plugin Target Linking
target_link_libraries("${PROJECT_NAME}" PRIVATE SharedCode)

if(LINUX)
    if(TARGET "${PROJECT_NAME}_VST3")
        target_link_options("${PROJECT_NAME}_VST3" PRIVATE
            -Wl,--exclude-libs,ALL
        )
    endif()
endif()

# -----------------------------------------------------------------------
# Packaging & Distribution (CPack for Linux .deb / .rpm)
# -----------------------------------------------------------------------
if(LINUX)
    include(GNUInstallDirs)

    set(CTRLR_SVG_ICON "${CMAKE_CURRENT_SOURCE_DIR}/Source/Resources/Icons/ctrlrx_logo.svg")
    set(APPSTREAM_ID "com.ctrlrx.CtrlrX")

    install(FILES "${CTRLR_SVG_ICON}"
            DESTINATION "share/icons/hicolor/scalable/apps"
            RENAME "${APPSTREAM_ID}.svg")

    set(ICON_SIZES 16 32 48 64 128 256 512)
    find_program(RSVG_CONVERT_EXECUTABLE rsvg-convert)

    if(RSVG_CONVERT_EXECUTABLE)
        foreach(SIZE ${ICON_SIZES})
            set(PNG_OUT "${CMAKE_BINARY_DIR}/icons/${SIZE}x${SIZE}/${APPSTREAM_ID}.png")
            
            add_custom_command(
                OUTPUT "${PNG_OUT}"
                COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/icons/${SIZE}x${SIZE}"
                COMMAND ${RSVG_CONVERT_EXECUTABLE} -w ${SIZE} -h ${SIZE} -f png -o "${PNG_OUT}" "${CTRLR_SVG_ICON}"
                DEPENDS "${CTRLR_SVG_ICON}"
                COMMENT "Generating transparent ${SIZE}x${SIZE} AppStream-compliant PNG icon..."
            )

            add_custom_target(ctrlrx_icon_${SIZE} ALL DEPENDS "${PNG_OUT}")

            install(FILES "${PNG_OUT}"
                    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${SIZE}x${SIZE}/apps")
        endforeach()
    else()
        message(FATAL_ERROR
            "rsvg-convert not found — required to generate hicolor PNG icons for Linux packaging. "
            "Install it first: 'sudo apt install librsvg2-bin' (Debian/Ubuntu) or "
            "'sudo dnf install librsvg2-tools' (Fedora).")
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Resources/Linux/com.ctrlrx.CtrlrX.desktop.in")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/Source/Resources/Linux/com.ctrlrx.CtrlrX.desktop.in"
            "${CMAKE_BINARY_DIR}/com.ctrlrx.CtrlrX.desktop"
            @ONLY
        )

        install(FILES "${CMAKE_BINARY_DIR}/com.ctrlrx.CtrlrX.desktop"
                DESTINATION "/usr/share/applications")
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Resources/Linux/com.ctrlrx.CtrlrX.metainfo.xml")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/Source/Resources/Linux/com.ctrlrx.CtrlrX.metainfo.xml"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
    endif()

    if(TARGET "${PROJECT_NAME}_Standalone")
        install(TARGETS "${PROJECT_NAME}_Standalone" DESTINATION "${CMAKE_INSTALL_BINDIR}" RENAME "CtrlrX")
    elseif(TARGET "${PROJECT_NAME}")
        install(TARGETS "${PROJECT_NAME}" DESTINATION "${CMAKE_INSTALL_BINDIR}" RENAME "CtrlrX")
    endif()

    if(NOT DEFINED VST3_STAGE_DIR)
        set(VST3_STAGE_DIR "share/ctrlrx/vst3")
    endif()

    if(CMAKE_BUILD_TYPE)
        set(CURRENT_BUILD_CONFIG "${CMAKE_BUILD_TYPE}")
    else()
        set(CURRENT_BUILD_CONFIG "Release")
    endif()

    set(VST3_BUNDLE_SOURCE "${CMAKE_BINARY_DIR}/${PROJECT_NAME}_artefacts/${CURRENT_BUILD_CONFIG}/VST3/${PRODUCT_NAME}.vst3")

    install(DIRECTORY "${VST3_BUNDLE_SOURCE}"
            DESTINATION "${VST3_STAGE_DIR}"
            FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE
            DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

    set(CPACK_PACKAGE_NAME "ctrlrx")
    set(CPACK_PACKAGE_VENDOR "CtrlrX Project")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "MIDI Control Surface Framework & Editor")
    set(CPACK_PACKAGE_DESCRIPTION "With CtrlrX, control any MIDI enabled hardware")
    set(CPACK_PACKAGE_VERSION "${CURRENT_VERSION}")
    set(CPACK_PACKAGE_CONTACT "CtrlrX Team <https://github.com/damiensellier/CtrlrX>")
    set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/damiensellier/CtrlrX")
    
    if(RSVG_CONVERT_EXECUTABLE)
        set(CPACK_GUI_ICON "${CMAKE_BINARY_DIR}/ctrlrx_cpack_icon.png")
        execute_process(COMMAND ${RSVG_CONVERT_EXECUTABLE} -w 128 -h 128 -f png -o "${CPACK_GUI_ICON}" "${CTRLR_SVG_ICON}")
        set(CPACK_PACKAGE_ICON "${CPACK_GUI_ICON}")
    endif()

    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_MONOLITHIC_INSTALL ON)

    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "CtrlrX Team <https://github.com/damiensellier/CtrlrX>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/damiensellier/CtrlrX")
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_CURRENT_SOURCE_DIR}/Packaging/Linux/postinst;${CMAKE_CURRENT_SOURCE_DIR}/Packaging/Linux/postrm")
    set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION TRUE)
    # RPM Specific Graphical Metadata
    set(CPACK_RPM_PACKAGE_LICENSE "GPLv3 and BSD")
    set(CPACK_RPM_PACKAGE_GROUP "Applications/Multimedia")
    set(CPACK_RPM_PACKAGE_URL "https://github.com/damiensellier/CtrlrX")
    set(CPACK_RPM_POST_INSTALL_SCRIPT_FILE "${CMAKE_CURRENT_SOURCE_DIR}/Packaging/Linux/postinst")
    set(CPACK_RPM_POST_UNINSTALL_SCRIPT_FILE "${CMAKE_CURRENT_SOURCE_DIR}/Packaging/Linux/postrm-rpm")
    set(CPACK_RPM_PACKAGE_AUTOREQ "OFF")
    set(CPACK_RPM_PACKAGE_REQUIRES "libcurl, systemd-libs, libX11, gtk3, webkit2gtk4.1")
    set(CPACK_RPM_PACKAGE_SUMMARY "MIDI Control Surface Framework & Editor")
    set(CPACK_RPM_PACKAGE_DESCRIPTION "With CtrlrX, control any MIDI enabled hardware: synthesizers, drum machines, effects, samplers.")

    set(CPACK_GENERATOR "DEB;RPM")

    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        "/usr"
        "/usr/share"
        "/usr/share/applications"
        "/usr/share/icons"
        "/usr/share/icons/hicolor"
    )

    include(CPack)
endif()

# -----------------------------------------------------------------------
# Portable tarball target
# -----------------------------------------------------------------------
if(LINUX)
    set(PORTABLE_TARBALL_NAME "${CPACK_PACKAGE_NAME}-${CURRENT_VERSION}-linux-x86_64")
    set(PORTABLE_TARBALL_STAGE "${CMAKE_BINARY_DIR}/portable_tarball_stage")

    add_custom_target(portable_tarball
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${PORTABLE_TARBALL_STAGE}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PORTABLE_TARBALL_STAGE}/${PORTABLE_TARBALL_NAME}/vst3"
        COMMAND ${CMAKE_COMMAND} -E copy
                "$<TARGET_FILE:${PROJECT_NAME}_Standalone>"
                "${PORTABLE_TARBALL_STAGE}/${PORTABLE_TARBALL_NAME}/${PRODUCT_NAME}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${VST3_BUNDLE_SOURCE}"
                "${PORTABLE_TARBALL_STAGE}/${PORTABLE_TARBALL_NAME}/vst3/${PRODUCT_NAME}.vst3"
        COMMAND ${CMAKE_COMMAND} -E chdir "${PORTABLE_TARBALL_STAGE}"
                ${CMAKE_COMMAND} -E tar cfz "${CMAKE_BINARY_DIR}/${PORTABLE_TARBALL_NAME}.tar.gz" "${PORTABLE_TARBALL_NAME}"
        DEPENDS "${PROJECT_NAME}_Standalone"
        COMMENT "Building portable tarball (executable + vst3/ only)"
        VERBATIM
    )
endif()


include(PamplejuceIPP)

# Everything related to the tests target
#include(Tests) # This would use the Catch2 framework and recompile the source-code...
enable_testing()
add_subdirectory(Tests)

# A separate target for Benchmarks (keeps the Tests target fast)
#include(Benchmarks) # enable once we have benchmarks...

# Output some config for CI (like our PRODUCT_NAME)
include(GitHubENV)
