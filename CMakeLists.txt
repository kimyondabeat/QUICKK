cmake_minimum_required(VERSION 3.22)
project(QUICKK VERSION 0.9.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded automatically, unless you point FETCHCONTENT_SOURCE_DIR_JUCE at a local copy.
set(QUICKK_JUCE_TAG "7.0.12" CACHE STRING "JUCE version")
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        ${QUICKK_JUCE_TAG}
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

set(QUICKK_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND QUICKK_FORMATS AU)
endif()

juce_add_plugin(QUICKK
    COMPANY_NAME                "kimyondabeat"
    PRODUCT_NAME                "QUICKK"
    ICON_BIG                    "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    PLUGIN_MANUFACTURER_CODE    Kimy
    PLUGIN_CODE                 Qukk
    FORMATS                     ${QUICKK_FORMATS}
    AU_MAIN_TYPE                kAudioUnitType_Effect
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Fx Dynamics EQ
    BUNDLE_ID                   com.kimyondabeat.quickk
    COPY_PLUGIN_AFTER_BUILD     FALSE)

juce_add_binary_data(QuickkData
    HEADER_NAME BinaryData.h
    NAMESPACE   BinaryData
    SOURCES     "${CMAKE_CURRENT_SOURCE_DIR}/Resources/fonts/SpaceGrotesk-Bold.ttf"
                "${CMAKE_CURRENT_SOURCE_DIR}/Resources/fonts/SpaceGrotesk-Medium.ttf")

set(QUICKK_SOURCES
    Source/Modules.cpp
    Source/BusModules.cpp
    Source/PluginProcessor.cpp
    Source/Presets.cpp
    Source/Controls.cpp
    Source/ModuleViews.cpp
    Source/PluginEditor.cpp)

target_sources(QUICKK PRIVATE ${QUICKK_SOURCES})

set(QUICKK_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_compile_definitions(QUICKK PUBLIC ${QUICKK_DEFS})

target_link_libraries(QUICKK
    PRIVATE
        QuickkData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Offline tests (Linux/Mac dev only):  cmake -DQUICKK_TESTS=ON ... && ./build/QuickkTest_artefacts/Release/QuickkTest
option(QUICKK_TESTS "Build the offline test program" OFF)
if(QUICKK_TESTS)
    juce_add_console_app(QuickkTest PRODUCT_NAME "QuickkTest")
    target_sources(QuickkTest PRIVATE tests/QuickkTest.cpp ${QUICKK_SOURCES})
    target_compile_definitions(QuickkTest PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 ${QUICKK_DEFS})
    target_link_libraries(QuickkTest PRIVATE QuickkData juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
