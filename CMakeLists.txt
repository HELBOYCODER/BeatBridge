cmake_minimum_required(VERSION 3.22)

project(BeatBridge VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

option(BEATBRIDGE_BUILD_PLUGIN "Build the VST3 / AU / Standalone plugin with JUCE" ON)
option(BEATBRIDGE_BUILD_TESTS "Build the JUCE-free core tests" ON)
option(BEATBRIDGE_BUILD_JUCE_TESTS "Build the end-to-end tests (needs ffmpeg)" OFF)
option(BEATBRIDGE_BUILD_SHOTS "Build the screenshot tool that renders the real panel" OFF)

# ---------------------------------------------------------------------------
# Core (JUCE-free) tests: DSP, metadata, ffmpeg arguments.
# ---------------------------------------------------------------------------
if (BEATBRIDGE_BUILD_TESTS)
    enable_testing()

    add_executable(dsp-tests
        tests/TestMain.cpp
        Source/dsp/Analysis.cpp
        Source/meta/MetadataGenerator.cpp
        Source/render/FfmpegArgs.cpp)

    target_include_directories(dsp-tests PRIVATE Source)
    target_compile_features(dsp-tests PRIVATE cxx_std_17)

    if (MSVC)
        target_compile_options(dsp-tests PRIVATE /W3)
    else()
        target_compile_options(dsp-tests PRIVATE -Wall -Wextra)
    endif()

    add_test(NAME dsp-tests COMMAND dsp-tests)
endif()

if (NOT BEATBRIDGE_BUILD_PLUGIN)
    return()
endif()

# ---------------------------------------------------------------------------
# JUCE
# ---------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(JUCE
    URL https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.15.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

FetchContent_MakeAvailable(JUCE)

# Inter is bundled so the panel looks the same on every machine (SIL OFL).
juce_add_binary_data(BeatBridgeBinaryData
    SOURCES
        Resources/fonts/Inter-Regular.ttf
        Resources/fonts/Inter-Medium.ttf
        Resources/fonts/Inter-SemiBold.ttf
        Resources/fonts/Inter-Bold.ttf)

set(BEATBRIDGE_FORMATS VST3 Standalone)

if (APPLE)
    list(APPEND BEATBRIDGE_FORMATS AU)
endif()

juce_add_plugin(BeatBridge
    COMPANY_NAME "HELBOY"
    BUNDLE_ID "com.helboy.beatbridge"
    PLUGIN_MANUFACTURER_CODE Helb
    PLUGIN_CODE Bbbr
    PRODUCT_NAME "BeatBridge"
    DESCRIPTION "Master-bus capture, Type Beat video and YouTube upload — free and open source."
    FORMATS ${BEATBRIDGE_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Tools" "Mastering"
    AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED FALSE)

set(BEATBRIDGE_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/capture/WavCapture.cpp
    Source/dsp/Analysis.cpp
    Source/meta/MetadataGenerator.cpp
    Source/render/CoverArt.cpp
    Source/render/Ffmpeg.cpp
    Source/render/FfmpegArgs.cpp
    Source/platform/Credentials.cpp
    Source/youtube/YouTubeClient.cpp
    Source/ui/Widgets.cpp)

target_sources(BeatBridge PRIVATE ${BEATBRIDGE_SOURCES})

target_include_directories(BeatBridge PRIVATE Source)

target_compile_definitions(BeatBridge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_SILENCE_XCODE_15_LINKER_WARNING=1)

target_link_libraries(BeatBridge
    PRIVATE
        BeatBridgeBinaryData
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if (WIN32)
    # Windows Credential Manager for the OAuth refresh token.
    target_link_libraries(BeatBridge PRIVATE advapi32)
endif()

if (APPLE)
    target_link_libraries(BeatBridge PRIVATE "-framework Security" "-framework Foundation")
endif()

# ---------------------------------------------------------------------------
# End-to-end tests: real processor, real capture, real ffmpeg render.
# ---------------------------------------------------------------------------
if (BEATBRIDGE_BUILD_JUCE_TESTS)
    juce_add_console_app(BeatBridgeTests PRODUCT_NAME "BeatBridgeTests")

    target_sources(BeatBridgeTests PRIVATE tests/JuceTests.cpp ${BEATBRIDGE_SOURCES})
    target_include_directories(BeatBridgeTests PRIVATE Source)

    target_compile_definitions(BeatBridgeTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_STRICT_REFCOUNTEDPOINTER=1)

    target_link_libraries(BeatBridgeTests PRIVATE
        BeatBridgeBinaryData
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_cryptography)

    if (WIN32)
        target_link_libraries(BeatBridgeTests PRIVATE advapi32)
    endif()

    add_test(NAME juce-tests COMMAND BeatBridgeTests)
endif()

# ---------------------------------------------------------------------------
# Screenshot tool: renders the real editor component to PNG (headless).
# ---------------------------------------------------------------------------
if (BEATBRIDGE_BUILD_SHOTS)
    juce_add_console_app(BeatBridgeShots PRODUCT_NAME "BeatBridgeShots")

    target_sources(BeatBridgeShots PRIVATE tools/ShotsMain.cpp ${BEATBRIDGE_SOURCES})
    target_include_directories(BeatBridgeShots PRIVATE Source)

    target_compile_definitions(BeatBridgeShots PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_STRICT_REFCOUNTEDPOINTER=1)

    target_link_libraries(BeatBridgeShots PRIVATE
        BeatBridgeBinaryData
        juce::juce_audio_utils
        juce::juce_gui_extra
        juce::juce_cryptography)

    if (WIN32)
        target_link_libraries(BeatBridgeShots PRIVATE advapi32)
    endif()
endif()
