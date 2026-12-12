cmake_minimum_required(VERSION 3.22)
project(GP1kNinety VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout if JUCE_DIR is given, otherwise download it.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(NOT DEFINED PLUGIN_FORMATS)
    if(APPLE)
        set(PLUGIN_FORMATS VST3 AU Standalone)
    else()
        set(PLUGIN_FORMATS VST3 Standalone)
    endif()
endif()

option(COPY_AFTER_BUILD "Copy plugins to the user plug-in folders after building" OFF)

juce_add_plugin(GP1kNinety
    COMPANY_NAME "SJAS Mods"
    BUNDLE_ID "com.sjasmods.gp1kninety"
    PLUGIN_MANUFACTURER_CODE Sjas
    PLUGIN_CODE Gp9a
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "GP1k Ninety"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_AFTER_BUILD}
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect)

juce_add_binary_data(GP1kNinetyData SOURCES Resources/DefaultCab.wav)

target_sources(GP1kNinety PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(GP1kNinety PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(GP1kNinety
    PRIVATE
        GP1kNinetyData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        )

# Headless test host (not needed for the plugin; build with -DBUILD_TESTS=ON)
option(BUILD_TESTS "Build the headless test host" OFF)
if(BUILD_TESTS)
    add_executable(GP1kHostTest tests/host/HostTest.cpp)
    target_include_directories(GP1kHostTest PRIVATE $<TARGET_PROPERTY:GP1kNinety,INCLUDE_DIRECTORIES>)
    target_compile_definitions(GP1kHostTest PRIVATE $<TARGET_PROPERTY:GP1kNinety,COMPILE_DEFINITIONS>)
    target_link_libraries(GP1kHostTest PRIVATE GP1kNinety)
endif()
