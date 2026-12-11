cmake_minimum_required(VERSION 3.22)

project(ADM2 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# JUCE: point JUCE_DIR at a local checkout, or let CMake download it.
#   cmake -B build -DJUCE_DIR=/path/to/JUCE
# ---------------------------------------------------------------------------
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")

if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(ADM2_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND ADM2_FORMATS AU)
endif()

juce_add_plugin(ADM2
    COMPANY_NAME                "Alien Enterprise"
    BUNDLE_ID                   "com.alienenterprise.adm2"
    PLUGIN_MANUFACTURER_CODE    Alen
    PLUGIN_CODE                 Adm2
    PRODUCT_NAME                "ADM-2"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Delay Reverb
    AU_MAIN_TYPE                kAudioUnitType_Effect
    FORMATS                     ${ADM2_FORMATS})

target_sources(ADM2 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(ADM2 PRIVATE Source)

target_compile_definitions(ADM2 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ADM2
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Tests: calibration checks against the owner's manual (no JUCE needed), the
# demo renderer, and an optional UI snapshot tool.
# ---------------------------------------------------------------------------
option(ADM2_BUILD_TESTS "Build the offline test runners" OFF)
if(ADM2_BUILD_TESTS)
    add_executable(ADM2Calibration Tests/CalibrationTest.cpp)
    target_include_directories(ADM2Calibration PRIVATE Source)

    add_executable(ADM2Demo Tests/DemoRender.cpp)
    target_include_directories(ADM2Demo PRIVATE Source)

    juce_add_console_app(ADM2Snapshot PRODUCT_NAME "ADM2Snapshot")
    target_sources(ADM2Snapshot PRIVATE Tests/SnapshotMain.cpp)
    target_include_directories(ADM2Snapshot PRIVATE Source)
    target_compile_definitions(ADM2Snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(ADM2Snapshot PRIVATE ADM2 juce::juce_audio_utils juce::juce_dsp)
endif()
