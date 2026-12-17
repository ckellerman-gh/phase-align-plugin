cmake_minimum_required(VERSION 3.22)

project(PhaseLockSub VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(COPY_PLUGIN_AFTER_BUILD "Copy built plugin to system plugin folder" FALSE)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.12
    GIT_SHALLOW    TRUE
)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.8.1
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(JUCE Catch2)

juce_add_plugin(PhaseLockSub
    COMPANY_NAME "CarsonK"
    PLUGIN_MANUFACTURER_CODE Plsa
    PLUGIN_CODE Plsb
    FORMATS AU Standalone
    PRODUCT_NAME "PhaseLockSub"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_PLUGIN_AFTER_BUILD}
)

target_sources(PhaseLockSub
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/DSP/Parameters.h
        Source/DSP/HilbertNetwork.h
        Source/DSP/LookaheadDelay.h
        Source/DSP/PhaseDetector.h
        Source/DSP/PhaseLockEngine.h
        Source/UI/ScopeBuffer.h
        Source/UI/RollingScopeBuffer.h
        Source/UI/LookAndFeel.h
        Source/UI/LookAndFeel.cpp
        Source/UI/OscilloscopeComponent.h
        Source/UI/OscilloscopeComponent.cpp
        Source/UI/RollingScopeComponent.h
        Source/UI/RollingScopeComponent.cpp
        Source/UI/HelpComponent.h
        Source/UI/HelpComponent.cpp
        Source/UI/TelemetryBarComponent.h
        Source/UI/TelemetryBarComponent.cpp
)

target_include_directories(PhaseLockSub
    PRIVATE
        Source
)

target_compile_definitions(PhaseLockSub
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(PhaseLockSub
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

add_executable(PhaseLockSubTests
    Tests/DspTests.cpp
)

target_include_directories(PhaseLockSubTests
    PRIVATE
        Source
)

target_compile_definitions(PhaseLockSubTests
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(PhaseLockSubTests
    PRIVATE
        Catch2::Catch2WithMain
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_audio_basics
        juce::juce_core
)

include(CTest)
include(Catch)
catch_discover_tests(PhaseLockSubTests)
