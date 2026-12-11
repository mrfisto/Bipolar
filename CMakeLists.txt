cmake_minimum_required(VERSION 3.22)
# Must be set before project() to take effect
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
project(Bipolar VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
# JUCE is downloaded automatically. For a local copy use:
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

set(BIPOLAR_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND BIPOLAR_FORMATS AU)
endif()

juce_add_plugin(Bipolar
    COMPANY_NAME "Bipolar Audio"
    BUNDLE_ID "com.bipolaraudio.bipolar"
    PRODUCT_NAME "Bipolar"
    PLUGIN_MANUFACTURER_CODE BpLr
    PLUGIN_CODE BpL1
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Bipolar needs the audio input to process your bass."
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    FORMATS ${BIPOLAR_FORMATS})

target_sources(Bipolar PRIVATE
    Source/Engine/AudioGraph.cpp
    Source/Engine/PatchModel.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/UI/NodeView.cpp
    Source/UI/GraphCanvas.cpp)

target_include_directories(Bipolar PUBLIC Source)

target_compile_definitions(Bipolar PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Bipolar
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_lto_flags
           juce::juce_recommended_warning_flags)

# Offline test program: cmake -DBIPOLAR_TESTS=ON
option(BIPOLAR_TESTS "Build the offline test program" OFF)
if(BIPOLAR_TESTS)
    juce_add_console_app(BipolarTest PRODUCT_NAME "BipolarTest")
    target_sources(BipolarTest PRIVATE tests/OfflineTest.cpp)
    target_compile_definitions(BipolarTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(BipolarTest PRIVATE Bipolar juce::juce_audio_utils juce::juce_dsp)
endif()

# UI snapshot (renders the editor to a PNG): cmake -DBIPOLAR_TESTS=ON, run with xvfb-run on Linux
if(BIPOLAR_TESTS)
    juce_add_console_app(BipolarUISnapshot PRODUCT_NAME "BipolarUISnapshot")
    target_sources(BipolarUISnapshot PRIVATE tests/UISnapshot.cpp)
    target_compile_definitions(BipolarUISnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(BipolarUISnapshot PRIVATE Bipolar juce::juce_audio_utils juce::juce_dsp)
endif()
