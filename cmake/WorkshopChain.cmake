# The Workshop's chain (WorkshopProcessor, its editor and every effect) as something any JUCE program can build in.
#
#   include(cmake/WorkshopChain.cmake)
#   workshop_add_chain(MyTarget)          # MyTarget: a JUCE plugin or app; JUCE must be there before the include
#
# Then make a WorkshopProcessor (#include <TheWorkshop.h>) and use it as a juce::AudioProcessor. The Workshop plugin and
# Modular DAW both do exactly this, so an effect added here is in both.
#
# EFFECTS ARE FOUND, NOT LISTED: every folder in Source/effects with an effect.txt is built in and shows in the Add effect
# menu. tools/bundle-effect.py makes that folder from a plugin's own repository. effect.txt has one "key: value" per line:
#   id      stored in saved rigs; never change it
#   class   the juce::AudioProcessor in the folder's PluginProcessor.h
#   name    in the menu
#   blurb   in the menu, after the name
#   category  its group in the menu, in signal order (optional; the groups are in Source/EffectFactory.h)
#   order   place in its group (optional; without it the effect goes to the end)
#   data    namespace for the files in the folder's assets/ (optional): they are compiled in as <data>.h
include_guard(GLOBAL)

set(WORKSHOP_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
get_filename_component(WORKSHOP_ROOT "${WORKSHOP_ROOT}" ABSOLUTE)

# NeuralAmpModelerCore (needs its Eigen submodule), unless the program already has it as nam_core
if(NOT TARGET nam_core)
    include(FetchContent)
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
    target_compile_definitions(nam_core PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST)   # the core's own quicker code for A2 captures
    set_target_properties(nam_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# ---- find the effects and write EffectList.h ----
set(WORKSHOP_GENERATED "${CMAKE_BINARY_DIR}/workshop_generated")
set(WORKSHOP_EFFECT_SOURCES "")
set(WORKSHOP_EFFECT_DATA "")
set(WORKSHOP_EFFECT_DIRS "")
set(entries "")
set(ids "")
set(classes "")
file(GLOB manifests CONFIGURE_DEPENDS "${WORKSHOP_ROOT}/Source/effects/*/effect.txt")
foreach(manifest IN LISTS manifests)
    get_filename_component(dir "${manifest}" DIRECTORY)
    get_filename_component(folder "${dir}" NAME)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
    file(READ "${manifest}" text)
    foreach(key id class name blurb category order data)
        set(${key} "")
        if("\n${text}" MATCHES "\n${key}:[ \t]*([^\r\n]*)")
            string(STRIP "${CMAKE_MATCH_1}" ${key})
        endif()
    endforeach()
    if("${category}" STREQUAL "")
        set(category "Other")
    endif()
    foreach(key id class name blurb category)
        if("${${key}}" STREQUAL "")
            message(FATAL_ERROR "${manifest} has no '${key}:' line")
        endif()
        if("${${key}}" MATCHES "[\"\\;|]")
            message(FATAL_ERROR "${manifest}: '${key}' can't have quotes, backslashes, semicolons or |")
        endif()
    endforeach()
    if("${id}" IN_LIST ids)
        message(FATAL_ERROR "${manifest}: another effect already has the id '${id}'")
    endif()
    if("${class}" IN_LIST classes)
        message(FATAL_ERROR "${manifest}: another effect already has the class '${class}'")
    endif()
    list(APPEND ids "${id}")
    list(APPEND classes "${class}")
    if("${order}" STREQUAL "")
        set(order 99999)
    endif()
    math(EXPR key "1000000 + ${order}")              # so they sort as text
    list(APPEND entries "${key}|${folder}|${id}|${class}|${name}|${blurb}|${category}")

    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${dir}/*.cpp" "${dir}/*.h")
    list(FILTER sources EXCLUDE REGEX "/effects/${folder}/tests/")
    list(APPEND WORKSHOP_EFFECT_SOURCES ${sources})
    list(APPEND WORKSHOP_EFFECT_DIRS "${dir}")

    if(data)
        file(GLOB assets CONFIGURE_DEPENDS "${dir}/assets/*")
        list(FILTER assets EXCLUDE REGEX "\\.txt$")   # font licences
        if(NOT TARGET ${data})
            juce_add_binary_data(${data} NAMESPACE ${data} HEADER_NAME ${data}.h SOURCES ${assets})
            set_target_properties(${data} PROPERTIES POSITION_INDEPENDENT_CODE ON)
        endif()
        list(APPEND WORKSHOP_EFFECT_DATA ${data})
    endif()
endforeach()

list(SORT entries)
list(LENGTH entries count)
set(includes "")
set(list "")
foreach(entry IN LISTS entries)
    string(REPLACE "|" ";" f "${entry}")
    list(GET f 1 folder)
    list(GET f 2 id)
    list(GET f 3 class)
    list(GET f 4 name)
    list(GET f 5 blurb)
    list(GET f 6 category)
    string(APPEND includes "#include \"${WORKSHOP_ROOT}/Source/effects/${folder}/PluginProcessor.h\"\n")
    string(APPEND list "WORKSHOP_EFFECT (${class}, \"${id}\", \"${name}\", \"${blurb}\", \"${category}\")\n")
endforeach()
file(CONFIGURE OUTPUT "${WORKSHOP_GENERATED}/EffectCount.h" CONTENT "#pragma once\nconstexpr int kNumEffects = ${count};\n" @ONLY)
file(CONFIGURE OUTPUT "${WORKSHOP_GENERATED}/EffectHeaders.inc" CONTENT "${includes}" @ONLY)
file(CONFIGURE OUTPUT "${WORKSHOP_GENERATED}/EffectList.inc" CONTENT "${list}" @ONLY)
message(STATUS "The Workshop: ${count} effects")

set(WORKSHOP_CHAIN_SOURCES
    ${WORKSHOP_ROOT}/Source/PluginProcessor.cpp
    ${WORKSHOP_ROOT}/Source/PluginProcessor.h
    ${WORKSHOP_ROOT}/Source/PluginEditor.cpp
    ${WORKSHOP_ROOT}/Source/PluginEditor.h
    ${WORKSHOP_ROOT}/Source/PluginWindow.cpp
    ${WORKSHOP_ROOT}/Source/PluginWindow.h
    ${WORKSHOP_ROOT}/Source/EffectFactory.cpp
    ${WORKSHOP_ROOT}/Source/EffectFactory.h
    ${WORKSHOP_ROOT}/Source/WindowTweaks.cpp
    ${WORKSHOP_ROOT}/Source/WindowTweaks.h
    ${WORKSHOP_ROOT}/Source/PatchbayView.cpp
    ${WORKSHOP_ROOT}/Source/PatchbayView.h
    ${WORKSHOP_EFFECT_SOURCES})

function(workshop_add_chain target)
    target_sources(${target} PRIVATE ${WORKSHOP_CHAIN_SOURCES})
    target_include_directories(${target} PRIVATE "${WORKSHOP_GENERATED}" "${WORKSHOP_ROOT}/include")
    target_link_libraries(${target} PRIVATE nam_core ${WORKSHOP_EFFECT_DATA} juce::juce_audio_utils juce::juce_dsp juce::juce_opengl)
endfunction()
