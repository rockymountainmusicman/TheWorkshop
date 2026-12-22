cmake_minimum_required(VERSION 3.22)

project(TheWorkshop VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)   # the NAM core needs C++20
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# NeuralAmpModelerCore (needs its Eigen submodule; GIT_SUBMODULES_RECURSE pulls it). Same setup as NamChain.
FetchContent_Declare(NeuralAmpModelerCore
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG main
    GIT_SUBMODULES_RECURSE TRUE)
FetchContent_GetProperties(NeuralAmpModelerCore)
if(NOT neuralampmodelercore_POPULATED)
    FetchContent_Populate(NeuralAmpModelerCore)
endif()

file(GLOB_RECURSE NAM_CORE_SRC ${neuralampmodelercore_SOURCE_DIR}/NAM/*.cpp)
add_library(nam_core OBJECT ${NAM_CORE_SRC})
target_include_directories(nam_core PUBLIC
    ${neuralampmodelercore_SOURCE_DIR}
    ${neuralampmodelercore_SOURCE_DIR}/Dependencies/eigen
    ${neuralampmodelercore_SOURCE_DIR}/Dependencies/nlohmann)
target_compile_definitions(nam_core PUBLIC NAM_SAMPLE_FLOAT)
set_target_properties(nam_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Optional app icon: a square PNG named icon.png next to this file is used for the standalone app.
set(WS_ICON_ARGS "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
    set(WS_ICON_ARGS ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icon.png" ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/icons/icon-small.png")
endif()

juce_add_plugin(TheWorkshop
    COMPANY_NAME "uFx"
    PLUGIN_MANUFACTURER_CODE uFx1
    PLUGIN_CODE Wksp
    FORMATS VST3 Standalone AU
    PRODUCT_NAME "The Workshop"
    BUNDLE_ID com.ufxaudio.theworkshop
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "The Workshop needs your audio input to process it."
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx
    ${WS_ICON_ARGS})

# JUCE has just made an .ico or .icns from the PNGs. Use the hand-drawn ones instead: they have a simpler drawing for the
# smallest sizes.
get_target_property(APP_ICON_FILE TheWorkshop JUCE_ICON_FILE)
if(APP_ICON_FILE)
    get_filename_component(APP_ICON_EXT "${APP_ICON_FILE}" EXT)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/icons/icon${APP_ICON_EXT}" "${APP_ICON_FILE}" COPYONLY)
endif()

target_sources(TheWorkshop PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/PluginWindow.cpp
    Source/PluginWindow.h
    Source/EffectFactory.cpp
    Source/EffectFactory.h
    Source/WindowTweaks.cpp
    Source/WindowTweaks.h
    Source/AssetUser.h
    Source/Vst3Picker.h
    Source/dsp/InputGate.h
    Source/dsp/SlotRouting.h
    Source/dsp/LaneMix.h
    Source/dsp/Patchbay.h
    Source/PatchbayView.cpp
    Source/PatchbayView.h
    Source/pack/PackFormat.h
    Source/PackDialog.h
    Source/effects/nam/PluginProcessor.cpp
    Source/effects/nam/PluginEditor.cpp
    Source/effects/tuner/PluginProcessor.cpp
    Source/effects/tuner/PluginEditor.cpp
    Source/effects/tuner/dsp/TunerDsp.h
    Source/effects/king/PluginProcessor.cpp
    Source/effects/king/PluginEditor.cpp
    Source/effects/octavefuzz/PluginProcessor.cpp
    Source/effects/octavefuzz/PluginEditor.cpp
    Source/effects/horseman/PluginProcessor.cpp
    Source/effects/horseman/PluginEditor.cpp
    Source/effects/uf76/PluginProcessor.cpp
    Source/effects/uf76/PluginEditor.cpp
    Source/effects/steward/PluginProcessor.cpp
    Source/effects/steward/PluginEditor.cpp
    Source/effects/sculptor/PluginProcessor.cpp
    Source/effects/sculptor/PluginEditor.cpp
    Source/effects/pooldeck/PluginProcessor.cpp
    Source/effects/pooldeck/PluginEditor.cpp
    Source/effects/pooldeck/dsp/PoolDeckDsp.h
    Source/effects/tremgem/PluginProcessor.cpp
    Source/effects/tremgem/PluginEditor.cpp
    Source/effects/magvibe/PluginProcessor.cpp
    Source/effects/magvibe/PluginEditor.cpp
    Source/effects/spark/PluginProcessor.cpp
    Source/effects/spark/PluginEditor.cpp
    Source/effects/bulbs/PluginProcessor.cpp
    Source/effects/bulbs/PluginEditor.cpp
    Source/effects/bulbs/dsp/BulbsDsp.h
    Source/effects/wyde/PluginProcessor.cpp
    Source/effects/wyde/PluginEditor.cpp
    Source/effects/wyde/dsp/WydeDsp.h
    Source/effects/mitch/PluginProcessor.cpp
    Source/effects/mitch/PluginEditor.cpp
    Source/effects/mitch/dsp/MitchDsp.h
    Source/effects/g7/PluginProcessor.cpp
    Source/effects/g7/PluginEditor.cpp
    Source/effects/g7/dsp/G7Dsp.h
    Source/effects/the80s/PluginProcessor.cpp
    Source/effects/the80s/PluginEditor.cpp
    Source/effects/the80s/dsp/E80Programs.h
    Source/effects/the80s/dsp/E80Dsp.h
    Source/effects/the80s/dsp/E80Vintage.h
    Source/effects/thedarkone/PluginProcessor.cpp
    Source/effects/thedarkone/PluginEditor.cpp
    Source/effects/thedarkone/dsp/DarkDsp.h
    Source/effects/thepacer/PluginProcessor.cpp
    Source/effects/thepacer/PluginEditor.cpp
    Source/effects/thepacer/dsp/PacerDsp.h
    Source/effects/commander/PluginProcessor.cpp
    Source/effects/commander/PluginEditor.cpp
    Source/effects/commander/dsp/CommanderDsp.h
    Source/effects/oxyde/PluginProcessor.cpp
    Source/effects/oxyde/PluginEditor.cpp
    Source/effects/oxyde/dsp/OxydeDsp.h
    Source/effects/ufeq/PluginProcessor.cpp
    Source/effects/ufeq/PluginEditor.cpp
    Source/effects/ufeq/dsp/UfeqDsp.h
    Source/effects/spacewheel/PluginProcessor.cpp
    Source/effects/spacewheel/PluginEditor.cpp
    Source/effects/spacewheel/dsp/WheelDsp.h
    Source/effects/gatekeeper/PluginProcessor.cpp
    Source/effects/gatekeeper/PluginEditor.cpp
    Source/effects/gatekeeper/dsp/GateDsp.h
    Source/effects/quiet/PluginProcessor.cpp
    Source/effects/quiet/PluginEditor.cpp
    Source/effects/quiet/dsp/QuietDsp.h
    Source/effects/dynamo/PluginProcessor.cpp
    Source/effects/dynamo/DynamoFace.h
    Source/effects/dynamo/dsp/DynamoEngine.h
    Source/effects/raq/PluginProcessor.cpp
    Source/effects/raq/RaqFace.h
    Source/effects/raq/RaqFonts.h
    Source/effects/raq/dsp/RaqEngine.h
    Source/effects/raq/dsp/Adaa.h
    Source/effects/ultimatefx/PluginProcessor.cpp
    Source/effects/ultimatefx/UltimateFace.h
    Source/effects/ultimatefx/dsp/UltimateEngine.h)

target_compile_definitions(TheWorkshop PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_PLUGINHOST_VST3=1)        # lets the chain host third-party VST3 plugins

target_link_libraries(TheWorkshop
    PRIVATE
        nam_core
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Helper program that scans ONE VST3 file at a time, so a plugin that crashes or hangs while being scanned cannot take
# The Workshop down with it (the helper is killed after 60 seconds and the plugin is dropped from the list).
juce_add_gui_app(TheWorkshopScanner PRODUCT_NAME "TheWorkshopScanner" COMPANY_NAME "uFx")
target_sources(TheWorkshopScanner PRIVATE Scanner/Scanner.cpp)
target_compile_definitions(TheWorkshopScanner PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1 JUCE_APPLICATION_NAME_STRING="TheWorkshopScanner"
    JUCE_APPLICATION_VERSION_STRING="1.0")
target_link_libraries(TheWorkshopScanner PRIVATE
    juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags)

# Pack installer: Export pack makes "<pack> Setup.exe" by copying this program and adding the pack to its end.
juce_add_gui_app(TheWorkshopPackInstaller PRODUCT_NAME "TheWorkshopPackInstaller" COMPANY_NAME "uFx" ${WS_ICON_ARGS})
get_target_property(APP_ICON_FILE TheWorkshopPackInstaller JUCE_ICON_FILE)
if(APP_ICON_FILE)
    get_filename_component(APP_ICON_EXT "${APP_ICON_FILE}" EXT)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/icons/icon${APP_ICON_EXT}" "${APP_ICON_FILE}" COPYONLY)
endif()
target_sources(TheWorkshopPackInstaller PRIVATE PackInstaller/PackInstaller.cpp Source/pack/PackFormat.h)
target_include_directories(TheWorkshopPackInstaller PRIVATE Source)
target_compile_definitions(TheWorkshopPackInstaller PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="TheWorkshopPackInstaller"
    JUCE_APPLICATION_VERSION_STRING="1.0")
target_link_libraries(TheWorkshopPackInstaller PRIVATE
    juce::juce_gui_basics
    PUBLIC juce::juce_recommended_config_flags)

# keep the helpers next to the standalone app, where the app looks for them first
if(TARGET TheWorkshop_Standalone)
    add_dependencies(TheWorkshop_Standalone TheWorkshopScanner TheWorkshopPackInstaller)
    add_custom_command(TARGET TheWorkshop_Standalone POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TheWorkshopScanner> $<TARGET_FILE_DIR:TheWorkshop_Standalone>)
    if(WIN32)
        add_custom_command(TARGET TheWorkshop_Standalone POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:TheWorkshopPackInstaller> $<TARGET_FILE_DIR:TheWorkshop_Standalone>)
    endif()
endif()

# Optional ASIO driver support (Windows). Steinberg's ASIO SDK is not bundled: download it from Steinberg,
# and put its "common" folder inside this repo (asiosdk/common is already provided). If it is
# not found the app still builds and uses the normal Windows audio drivers. Check the SDK's licence
# terms (GPLv3 or Steinberg proprietary) before sharing a build with ASIO inside.
if(WIN32)
    # Low-latency option that needs no extra SDK or driver: shows up in Settings as
    # "Windows Audio (Exclusive Mode)".
    target_compile_definitions(TheWorkshop PUBLIC JUCE_WASAPI_EXCLUSIVE=1)

    # Find iasiodrv.h anywhere in the repo (any SDK folder layout), ignoring build output.
    file(GLOB_RECURSE WS_ASIO_HDR "${CMAKE_CURRENT_SOURCE_DIR}/*iasiodrv.h")
    list(FILTER WS_ASIO_HDR EXCLUDE REGEX "/build/")
    if(WS_ASIO_HDR)
        list(GET WS_ASIO_HDR 0 WS_ASIO_FIRST)
        get_filename_component(WS_ASIO_DIR "${WS_ASIO_FIRST}" DIRECTORY)
        message(STATUS "ASIO enabled, SDK headers in ${WS_ASIO_DIR}")

        # JUCE's ASIO code was written for the old SDK, where ASIOInt32 was 'long'. The new open-source SDK
        # declares it as int32_t. Both are 32 bits on Windows (same layout), but C++ treats the pointer types
        # as different. We patch a COPY of the SDK headers in the build folder (the repo is not modified).
        set(WS_ASIO_PATCHED "${CMAKE_BINARY_DIR}/asio_patched")
        file(REMOVE_RECURSE "${WS_ASIO_PATCHED}")
        file(MAKE_DIRECTORY "${WS_ASIO_PATCHED}")
        # Copy ONLY the SDK's header files (never the whole folder: it may be the repo root).
        file(GLOB WS_ASIO_COPY
            "${WS_ASIO_DIR}/asio*.h"
            "${WS_ASIO_DIR}/iasiodrv.h"
            "${WS_ASIO_DIR}/combase.h"
            "${WS_ASIO_DIR}/wxdebug.h")
        file(COPY ${WS_ASIO_COPY} DESTINATION "${WS_ASIO_PATCHED}")
        if(EXISTS "${WS_ASIO_PATCHED}/asio.h")
            file(READ "${WS_ASIO_PATCHED}/asio.h" WS_ASIO_TEXT)
            string(REPLACE "typedef int32_t ASIOInt32;"   "typedef long ASIOInt32;"           WS_ASIO_TEXT "${WS_ASIO_TEXT}")
            string(REPLACE "typedef uint32_t ASIOUInt32;" "typedef unsigned long ASIOUInt32;" WS_ASIO_TEXT "${WS_ASIO_TEXT}")
            file(WRITE "${WS_ASIO_PATCHED}/asio.h" "${WS_ASIO_TEXT}")
            message(STATUS "ASIO headers patched for JUCE (long-based types)")
        endif()

        target_compile_definitions(TheWorkshop PUBLIC JUCE_ASIO=1 IEEE754_64FLOAT=1 NATIVE_INT64=0)
        target_include_directories(TheWorkshop PUBLIC "${WS_ASIO_PATCHED}")
    else()
        message(STATUS "ASIO SDK not found - building without ASIO")
    endif()
endif()

# JUCE-free DSP test (no framework needed)
enable_testing()
add_executable(WorkshopDspCoexistTest tests/DspCoexistTest.cpp)
target_include_directories(WorkshopDspCoexistTest PRIVATE Source/effects)
add_test(NAME WorkshopDspCoexistTest COMMAND WorkshopDspCoexistTest)

add_executable(WorkshopNewDspTest tests/NewDspTest.cpp)
target_include_directories(WorkshopNewDspTest PRIVATE Source Source/effects)
add_test(NAME WorkshopNewDspTest COMMAND WorkshopNewDspTest)

add_executable(WorkshopRoutingTest tests/RoutingTest.cpp)
target_include_directories(WorkshopRoutingTest PRIVATE Source)
add_test(NAME WorkshopRoutingTest COMMAND WorkshopRoutingTest)

add_executable(WorkshopLaneTest tests/LaneTest.cpp)
target_include_directories(WorkshopLaneTest PRIVATE Source)
add_test(NAME WorkshopLaneTest COMMAND WorkshopLaneTest)

# anti-aliasing (ADAA) helper: antiderivatives, alias level, flat response
add_executable(WorkshopAdaaTest tests/AdaaTest.cpp)
add_test(NAME WorkshopAdaaTest COMMAND WorkshopAdaaTest)

# the DSP tests that came with the effects' own repositories
foreach(fx Bulbs Wyde Mitch G7 The80s TheDarkOne ThePacer Commander Oxyde Ufeq Sculptor SpaceWheel GateKeeper Quiet)
    string(TOLOWER ${fx} fxdir)
    add_executable(Workshop${fx}DspTest tests/${fx}DspTest.cpp)
    target_include_directories(Workshop${fx}DspTest PRIVATE Source/effects/${fxdir}/dsp)
    add_test(NAME Workshop${fx}DspTest COMMAND Workshop${fx}DspTest)
endforeach()

# Opens real windows and checks that a hosted plugin's window stays in front of The Workshop (Windows only).
if(WIN32)
    juce_add_console_app(WorkshopPluginWindowTest PRODUCT_NAME "WorkshopPluginWindowTest")
    target_sources(WorkshopPluginWindowTest PRIVATE tests/PluginWindowTest.cpp Source/PluginWindow.cpp)
    target_include_directories(WorkshopPluginWindowTest PRIVATE Source)
    target_compile_definitions(WorkshopPluginWindowTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(WorkshopPluginWindowTest PRIVATE
        juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags)
    add_test(NAME WorkshopPluginWindowTest COMMAND WorkshopPluginWindowTest)
endif()
