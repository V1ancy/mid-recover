cmake_minimum_required(VERSION 3.22)
project(DVIANCE_MidRecover VERSION 1.9.2)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(MIDRECOVER_JUCE_TAG "8.0.4" CACHE STRING "JUCE version")
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${MIDRECOVER_JUCE_TAG}
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(FORMATS VST3)
if(APPLE)
    list(APPEND FORMATS AU)
endif()

juce_add_plugin(MidRecover
    COMPANY_NAME "DVIANCE"
    PRODUCT_NAME "DVIANCE Mid Recover"
    PLUGIN_MANUFACTURER_CODE Dvnc
    PLUGIN_CODE Dmrc
    FORMATS ${FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx|Spatial|Mastering")

juce_add_binary_data(MidRecoverFonts SOURCES
    Resources/fonts/Inter-Light.otf
    Resources/fonts/Inter-Regular.otf
    Resources/fonts/Inter-Medium.otf
    Resources/fonts/Inter-SemiBold.otf)

target_sources(MidRecover PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(MidRecover PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(MSVC)
    target_compile_options(MidRecover PRIVATE /utf-8)
endif()

target_link_libraries(MidRecover
    PRIVATE MidRecoverFonts juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(MIDRECOVER_TESTS "Build offline test tools" OFF)
if(MIDRECOVER_TESTS)
    juce_add_console_app(MidRecoverSnapshot PRODUCT_NAME "MidRecoverSnapshot")
    target_sources(MidRecoverSnapshot PRIVATE tests/snapshot.cpp)
    target_compile_definitions(MidRecoverSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(MidRecoverSnapshot PRIVATE MidRecover MidRecoverFonts juce::juce_audio_utils juce::juce_dsp)
endif()
