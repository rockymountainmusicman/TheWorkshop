cmake_minimum_required(VERSION 3.22)

# NAM Player: a small standalone program to try .nam captures in. An experiment for the shop: no plugin, no release.
# It is The Workshop's NAM Input (../Source/effects/nam) with its own window, and builds by itself:
#   cmake -B build-player -S Player -DCMAKE_BUILD_TYPE=Release && cmake --build build-player --config Release
project(NAMPlayer VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.12 GIT_SHALLOW ON)
FetchContent_Declare(NeuralAmpModelerCore
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG 98e6836298529c130241c3a54fc990a2c841f3ec
    GIT_SUBMODULES_RECURSE TRUE
    SOURCE_SUBDIR none)                                      # only its sources, not its own build
FetchContent_MakeAvailable(JUCE NeuralAmpModelerCore)

file(GLOB_RECURSE NAM_CORE_SRC ${neuralampmodelercore_SOURCE_DIR}/NAM/*.cpp)
add_library(nam_core OBJECT ${NAM_CORE_SRC})
target_include_directories(nam_core PUBLIC
    ${neuralampmodelercore_SOURCE_DIR}
    ${neuralampmodelercore_SOURCE_DIR}/Dependencies/eigen
    ${neuralampmodelercore_SOURCE_DIR}/Dependencies/nlohmann)
target_compile_definitions(nam_core PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)

set(SHOP "${CMAKE_CURRENT_SOURCE_DIR}/..")
file(GLOB NAM_INPUT CONFIGURE_DEPENDS ${SHOP}/Source/effects/nam/*.cpp)

juce_add_plugin(NAMPlayer
    COMPANY_NAME "Umberfield Audio"
    PLUGIN_MANUFACTURER_CODE uFx1
    PLUGIN_CODE Nmpl
    FORMATS Standalone
    PRODUCT_NAME "NAM Player"
    BUNDLE_ID com.ufxaudio.namplayer
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "NAM Player needs your audio input to play your guitar through a capture."
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/icon.png")
target_sources(NAMPlayer PRIVATE Source/PluginEntry.cpp ${NAM_INPUT})
target_include_directories(NAMPlayer PUBLIC ${SHOP}/Source Source)
target_compile_definitions(NAMPlayer PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(NAMPlayer
    PRIVATE juce::juce_audio_utils nam_core
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

target_sources(NAMPlayer_Standalone PRIVATE Source/PlayerApp.cpp)
target_compile_definitions(NAMPlayer_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1 NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)
target_include_directories(NAMPlayer_Standalone PRIVATE $<TARGET_PROPERTY:nam_core,INTERFACE_INCLUDE_DIRECTORIES>)
if(WIN32)
    target_compile_definitions(NAMPlayer PUBLIC JUCE_ASIO=1 JUCE_WASAPI_EXCLUSIVE=1)     # JUCE brings the ASIO headers
endif()

enable_testing()
juce_add_console_app(PlayerTest PRODUCT_NAME "PlayerTest")
target_sources(PlayerTest PRIVATE tests/PlayerTest.cpp ${NAM_INPUT})
target_include_directories(PlayerTest PRIVATE ${SHOP}/Source Source)
target_compile_definitions(PlayerTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(PlayerTest PRIVATE juce::juce_audio_utils nam_core PUBLIC juce::juce_recommended_config_flags)
add_test(NAME PlayerTest COMMAND PlayerTest "${CMAKE_CURRENT_SOURCE_DIR}/tests/King full tone.nam")
