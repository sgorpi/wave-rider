# Wave Rider — CMake build for the plugin, tests and benchmarks
# Copyright (C) 2026 Hedde Bosman
# Based on the Pamplejuce template, Copyright (c) 2022 Sudara Williams (MIT).
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

# This tells cmake we have goodies in the /cmake folder
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include (PamplejuceVersion)

# Modern concise way to add dependencies to your project
include (CPM)

# Configures universal binaries and decides which version of macOS to support
include(PamplejuceMacOS)

# Couple tweaks that IMO should be JUCE defaults
include(JUCEDefaults)

# The internal name of the project and of JUCE's shared code target (no spaces)
set(PROJECT_NAME "WaveRider")

# The name hosts display
set(PRODUCT_NAME "Wave Rider")

# Used for the macOS bundle name and the installers
set(COMPANY_NAME "Sgorpi")

# The macOS bundle identifier, also the CLAP ID
set(BUNDLE_ID "com.sgorpi.waverider")

# The plugin formats. CLAP is added below by clap-juce-extensions.
# AUv3 is not built yet: see docs/roadmap.md.
set(FORMATS Standalone AU VST3)

# Force JUCE to work with sccache
# instruct MSVC to embed debug info (/Z7) instead of emitting a .pdb
set(CMAKE_POLICY_DEFAULT_CMP0141        NEW      CACHE STRING "" FORCE)
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded CACHE STRING "" FORCE)

# For simplicity, the name of the CMake project is also the name of the target
project(${PROJECT_NAME} VERSION ${CURRENT_VERSION})

# JUCE is setup as a submodule in the /JUCE folder
# Locally, you must run `git submodule update --init --recursive` once
# and later `git submodule update --remote --merge` to keep it up to date
# On Github Actions, this is done as a part of actions/checkout
add_subdirectory(JUCE)

# Add CLAP format
add_subdirectory(modules/clap-juce-extensions EXCLUDE_FROM_ALL)

# Add any other modules you want modules here, before the juce_add_plugin call
# juce_add_module(modules/my_module)

# This adds the melatonin inspector module
add_subdirectory (modules/melatonin_inspector)

# See `docs/CMake API.md` in the JUCE repo for all config options
juce_add_plugin("${PROJECT_NAME}"
    # Icons for the standalone app
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icon.png"

    COMPANY_NAME "${COMPANY_NAME}"
    BUNDLE_ID "${BUNDLE_ID}"

    # On MacOS, plugin is copied to /Users/yourname/Library/Audio/Plug-Ins/
    COPY_PLUGIN_AFTER_BUILD TRUE

    # Four characters; the first must be uppercase for AU
    PLUGIN_MANUFACTURER_CODE Sgor

    # MIDI input for the note-tracking modulation
    NEEDS_MIDI_INPUT TRUE
    VST_NUM_MIDI_INS 1
    VST3_CATEGORIES "Fx Distortion Filter"
    # A MIDI-controlled effect ("aumf"): Logic sends notes only to this type.
    # The type is part of the AU's identity; hosts look the plugin up by it.
    AU_MAIN_TYPE "kAudioUnitType_MusicEffect"

    # Four characters, at least one uppercase. Never change it: hosts use it
    # to find the plugin in saved sessions.
    PLUGIN_CODE Wvrd
    FORMATS "${FORMATS}"

    # macOS: the AUv3 is always sandboxed. These give it (and the Standalone
    # that contains it) the shared preset folder, the system file chooser for
    # Import/Export, and audio input for the Standalone. In-process formats
    # (AU, VST3, CLAP) run under the host's entitlements and ignore these.
    # JUCE applies them through Xcode's CODE_SIGN_ENTITLEMENTS, so they only
    # take effect with the Xcode generator. The AUv3 is not built yet; the
    # options stay for when it returns. See docs/architecture.md,
    # "macOS sandbox (AUv3)".
    APP_SANDBOX_ENABLED TRUE
    APP_SANDBOX_OPTIONS com.apple.security.files.user-selected.read-write com.apple.security.device.audio-input
    APP_SANDBOX_FILE_ACCESS_HOME_RW "/Documents/Wave Rider/"

    # The name of your final executable
    # This is how it's listed in the DAW
    # This can be different from PROJECT_NAME and can have spaces!
    # You might want to use v${MAJOR_VERSION} here once you go to v2...
    PRODUCT_NAME "${PRODUCT_NAME}")

# This lets us use our code in both the JUCE targets and our Test target
# Without running into ODR violations
add_library(SharedCode INTERFACE)

clap_juce_extensions_plugin(TARGET "${PROJECT_NAME}"
    CLAP_ID "${BUNDLE_ID}"
    CLAP_FEATURES audio-effect)

# Enable fast math, C++20 and a few other target defaults
include(SharedCodeDefaults)


# Manually list all .h and .cpp files for the plugin
# If you are like me, you'll use globs for your sanity.
# Just ensure you employ CONFIGURE_DEPENDS so the build system picks up changes
# If you want to appease the CMake gods and avoid globs, manually add files like so:
# set(SourceFiles Source/PluginEditor.h Source/PluginProcessor.h Source/PluginEditor.cpp Source/PluginProcessor.cpp)
file(GLOB_RECURSE SourceFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/source/*.h")
target_sources(SharedCode INTERFACE ${SourceFiles})

# The factory presets, compiled in. See docs/architecture.md, "Presets".
file(GLOB FactoryPresetFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/presets/factory/*.wrpreset")
juce_add_binary_data(FactoryPresets HEADER_NAME FactoryPresets.h NAMESPACE FactoryPresets SOURCES ${FactoryPresetFiles})
set_target_properties(FactoryPresets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# The logo in the editor's header: the app icon, drawn as vectors.
juce_add_binary_data(EditorAssets HEADER_NAME EditorAssets.h NAMESPACE EditorAssets SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icon.svg")
set_target_properties(EditorAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# MacOS only: Cleans up folder and target organization on Xcode.
include(XcodePrettify)

# This is where you can set preprocessor definitions for JUCE and your plugin
target_compile_definitions(SharedCode
    INTERFACE

    # JUCE_WEB_BROWSER and JUCE_USE_CURL off by default
    JUCE_WEB_BROWSER=0  # If you set this to 1, add `NEEDS_WEB_BROWSER TRUE` to the `juce_add_plugin` call
    JUCE_USE_CURL=0     # If you set this to 1, add `NEEDS_CURL TRUE` to the `juce_add_plugin` call
    JUCE_VST3_CAN_REPLACE_VST2=0

    # Uncomment if you are paying for a an Indie/Pro license or releasing under GPLv3
    JUCE_DISPLAY_SPLASH_SCREEN=0

    # lets the app known if we're Debug or Release
    CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    VERSION="${CURRENT_VERSION}"

    # JucePlugin_Name is for some reason doesn't use the nicer PRODUCT_NAME
    PRODUCT_NAME_WITHOUT_VERSION="${PRODUCT_NAME}"
)

# Link-time optimisation (Release only)
#   THIN (default): ThinLTO on Clang and AppleClang. Full LTO merges the whole
#         program into one module in every final link and optimises it on one
#         thread; ThinLTO optimises each module on its own, on all cores.
#   FULL: full LTO, JUCE's juce_recommended_lto_flags.
#   OFF:  no LTO. The fast CI builds use it: the link only joins the objects.
# MSVC has no ThinLTO: THIN and FULL both use JUCE's /GL + /LTCG.
# GCC has no ThinLTO either: THIN and FULL both use -flto=auto (GCC 10+)
# instead of JUCE's plain -flto. With -flto, GCC runs its LTRANS jobs in
# parallel only under a make jobserver; Ninja has none, so they run one after
# the other. The output does not depend on the number of jobs.
set(WAVE_RIDER_LTO "THIN" CACHE STRING "Link-time optimisation in Release builds: THIN, FULL or OFF")
set_property(CACHE WAVE_RIDER_LTO PROPERTY STRINGS THIN FULL OFF)
if (NOT WAVE_RIDER_LTO MATCHES "^(THIN|FULL|OFF)$")
    message(FATAL_ERROR "WAVE_RIDER_LTO must be THIN, FULL or OFF, not '${WAVE_RIDER_LTO}'")
endif ()

add_library(wave_rider_lto_flags INTERFACE)
if (WAVE_RIDER_LTO STREQUAL "OFF")
    # nothing
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 10)
    target_compile_options(wave_rider_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=auto>)
    target_link_libraries(wave_rider_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=auto>)
elseif (WAVE_RIDER_LTO STREQUAL "THIN"
        AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$"
        AND NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(wave_rider_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=thin>)
    target_link_libraries(wave_rider_lto_flags INTERFACE $<$<CONFIG:Release>:-flto=thin>)
    if (CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
        # The Xcode 15 workaround of juce_recommended_lto_flags
        target_link_libraries(wave_rider_lto_flags INTERFACE $<$<CONFIG:Release>:-Wl,-weak_reference_mismatches,weak>)
    endif ()
else ()
    target_link_libraries(wave_rider_lto_flags INTERFACE juce::juce_recommended_lto_flags)
endif ()
message(STATUS "Wave Rider: WAVE_RIDER_LTO=${WAVE_RIDER_LTO} (Release only)")

# Link to any other modules you added (with juce_add_module) here!
# Usually JUCE modules must have PRIVATE visibility
# See https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md#juce_add_module
# However, with Pamplejuce, you'll link modules to SharedCode with INTERFACE visibility
# This allows the JUCE plugin targets and the Tests target to link against it
target_link_libraries(SharedCode
    INTERFACE
    FactoryPresets
    EditorAssets
    melatonin_inspector
    juce_audio_utils
    juce_audio_processors
    juce_dsp
    juce_gui_basics
    juce_gui_extra
    juce::juce_recommended_config_flags
    wave_rider_lto_flags
    juce::juce_recommended_warning_flags)

# Link the JUCE plugin targets our SharedCode target
target_link_libraries("${PROJECT_NAME}" PRIVATE SharedCode)

# IPP support, comment out to disable
include(PamplejuceIPP)

# Everything related to the tests target
include(Tests)

# FFAL is third-party reference code for the tests. Keep it unmodified and
# silence its warnings. See tests/reference/ffal/README.md.
file(GLOB FfalSources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/reference/ffal/*.cpp")
if (MSVC)
    # MSVC's <cmath> defines M_PI only with _USE_MATH_DEFINES. /fp:precise:
    # see PolyFit below.
    set_source_files_properties(${FfalSources} PROPERTIES COMPILE_OPTIONS "/w;/fp:precise" COMPILE_DEFINITIONS _USE_MATH_DEFINES)
else ()
    set_source_files_properties(${FfalSources} PROPERTIES COMPILE_OPTIONS "-w")
endif ()

# A separate target for Benchmarks (keeps the Tests target fast)
include(Benchmarks)

# MSVC: the fit uses /fp:precise. /fp:fast reorders its recurrences enough to
# change the result by up to 1e-6 of full scale against FFAL (degree 8, read
# beyond a long window). GCC and Clang keep -Ofast: with it they match FFAL
# within 1e-9. A file's options come after the target's /fp:fast on the
# command line, and the last /fp wins.
if (MSVC)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/PolyFit.cpp" PROPERTIES COMPILE_OPTIONS "/fp:precise")
endif ()

# The tests and benchmarks make processors on the stack. MSVC's default stack
# is 1 MB; give them the 8 MB of Linux. Hosts make processors on the heap.
if (MSVC)
    target_link_options(Tests PRIVATE /STACK:8388608)
    target_link_options(Benchmarks PRIVATE /STACK:8388608)
endif ()

# Output some config for CI (like our PRODUCT_NAME)
include(GitHubENV)
