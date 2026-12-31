cmake_minimum_required(VERSION 3.22)
project(TheInspector VERSION 1.0.0 LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "The Inspector solo se compila para Windows x64 (VST3).")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Se requiere una compilacion de 64 bits (-A x64).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(INSPECTOR_BUILD_TESTS "Compilar las pruebas" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.13
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(TheInspector
    PRODUCT_NAME "The Inspector"
    COMPANY_NAME "ASTRAX"
    PLUGIN_MANUFACTURER_CODE Astx
    PLUGIN_CODE Insp
    FORMATS VST3
    VST3_CATEGORIES Fx Analyzer
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(InspectorAssets SOURCES
    Assets/chassis.png
    Assets/screen_clean.png
    Assets/key_down.png
    Assets/bpm_down.png
    Assets/led_green.png)

set(INSPECTOR_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Dsp/KeyDetector.cpp
    Source/Dsp/BpmDetector.cpp)

target_sources(TheInspector PRIVATE ${INSPECTOR_SOURCES})

target_compile_definitions(TheInspector PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(TheInspector
    PRIVATE
        InspectorAssets
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(INSPECTOR_BUILD_TESTS)
    juce_add_console_app(InspectorTests)
    target_sources(InspectorTests PRIVATE Tests/InspectorTests.cpp ${INSPECTOR_SOURCES})
    target_include_directories(InspectorTests PRIVATE Source)
    target_compile_definitions(InspectorTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(InspectorTests PRIVATE
        InspectorAssets
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
