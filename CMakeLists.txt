cmake_minimum_required(VERSION 3.22)
project(BronTune VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(BRON_BUILD_PLUGIN "Build the VST3 (needs JUCE)" ON)

# ---- engine (no dependencies) -------------------------------------------------
add_library(bron_dsp STATIC
    Source/dsp/BronTuneEngine.cpp
    Source/dsp/PitchDetectionEngine.cpp
    Source/dsp/PitchShifter.cpp)
set_target_properties(bron_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(bron_tests tests/engine_tests.cpp)
target_link_libraries(bron_tests PRIVATE bron_dsp)
add_executable(bron_render tools/render.cpp)
target_link_libraries(bron_render PRIVATE bron_dsp)

enable_testing()
add_test(NAME engine COMMAND bron_tests)

if(NOT BRON_BUILD_PLUGIN)
    return()
endif()

# ---- plugin -------------------------------------------------------------------
set(JUCE_PATH "" CACHE PATH "Use a local JUCE checkout instead of downloading it")
if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(BRON_FORMATS VST3)
if(APPLE)
    list(APPEND BRON_FORMATS AU)
endif()

juce_add_plugin(BronTune
    COMPANY_NAME "Hachitune"
    PRODUCT_NAME "Bron Tune"
    PLUGIN_MANUFACTURER_CODE Hcht
    PLUGIN_CODE Brtn
    FORMATS ${BRON_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Fx "Pitch Shift"
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(BRON_PLUGIN_SOURCES
    Source/plugin/ParameterManager.cpp
    Source/plugin/PresetManager.cpp
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.cpp
    Source/plugin/PitchVisualization.cpp)
target_sources(BronTune PRIVATE ${BRON_PLUGIN_SOURCES})

target_compile_definitions(BronTune PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_XRANDR=0
    JUCE_USE_XINERAMA=0
    JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0)

target_link_libraries(BronTune
    PRIVATE
        bron_dsp
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless test of the real processor: presets, state recall, MIDI, latency, UI rendering.
juce_add_console_app(bron_plugin_tests)
target_sources(bron_plugin_tests PRIVATE tests/plugin_tests.cpp ${BRON_PLUGIN_SOURCES})
target_compile_definitions(bron_plugin_tests PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0)
target_link_libraries(bron_plugin_tests PRIVATE
    bron_dsp juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags)
add_test(NAME plugin COMMAND bron_plugin_tests)
