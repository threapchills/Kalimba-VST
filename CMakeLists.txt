cmake_minimum_required(VERSION 3.22)
project(KalimbaEngine VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local checkout if given (-DKALIMBA_JUCE_DIR=...), otherwise fetch the pinned release.
if(KALIMBA_JUCE_DIR)
    add_subdirectory(${KALIMBA_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.12 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(KalimbaEngine
    COMPANY_NAME "ThreapChills"
    PLUGIN_MANUFACTURER_CODE Thrp
    PLUGIN_CODE Klmb
    PRODUCT_NAME "Kalimba Engine"
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    NEEDS_WEB_BROWSER TRUE
    NEEDS_WEBVIEW2 TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(KalimbaUI SOURCES ui/index.html ui/engine.js ui/face.jpg ui/linen.jpg)

target_sources(KalimbaEngine PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/HostFocus.cpp)

target_compile_definitions(KalimbaEngine PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(KalimbaEngine
    PRIVATE KalimbaUI juce::juce_audio_utils juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
