cmake_minimum_required(VERSION 3.22)

project(TheWorkshop VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# Optional app icon: a square PNG named icon.png next to this file is used for the standalone app.
set(WS_ICON_ARGS "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
    set(WS_ICON_ARGS ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
endif()

juce_add_plugin(TheWorkshop
    COMPANY_NAME "TheWorkshop Audio"
    PLUGIN_MANUFACTURER_CODE Wksa
    PLUGIN_CODE Wksp
    FORMATS VST3 Standalone
    PRODUCT_NAME "The Workshop"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx
    ${WS_ICON_ARGS})

target_sources(TheWorkshop PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/EffectFactory.cpp
    Source/EffectFactory.h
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
    Source/effects/tremgem/PluginProcessor.cpp
    Source/effects/tremgem/PluginEditor.cpp
    Source/effects/magvibe/PluginProcessor.cpp
    Source/effects/magvibe/PluginEditor.cpp
    Source/effects/spark/PluginProcessor.cpp
    Source/effects/spark/PluginEditor.cpp)

target_compile_definitions(TheWorkshop PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(TheWorkshop
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# JUCE-free DSP test (no framework needed)
enable_testing()
add_executable(WorkshopDspCoexistTest tests/DspCoexistTest.cpp)
target_include_directories(WorkshopDspCoexistTest PRIVATE Source/effects)
add_test(NAME WorkshopDspCoexistTest COMMAND WorkshopDspCoexistTest)
