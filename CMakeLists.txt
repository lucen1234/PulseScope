cmake_minimum_required(VERSION 3.22)

project(PulseScope VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version" FORCE)
endif()

option(PULSESCOPE_BUILD_DEMO "Build the headless demo renderer (PulseScopeDemo)" OFF)
set(PULSESCOPE_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")

# ------------------------------------------------------------------------------
# JUCE: use a local copy if present, otherwise fetch JUCE 8.0.9 automatically.
# ------------------------------------------------------------------------------
if(PULSESCOPE_JUCE_DIR AND EXISTS "${PULSESCOPE_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${PULSESCOPE_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE-8.0.9/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE-8.0.9" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ------------------------------------------------------------------------------
# Embedded UI fonts (Chakra Petch, SIL Open Font License 1.1)
# The fonts are downloaded from the google/fonts repository if they are missing.
# ------------------------------------------------------------------------------
set(PULSESCOPE_FONT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts")
set(PULSESCOPE_FONT_FILES
    "ChakraPetchRegular.ttf|ChakraPetch-Regular.ttf|98fcd638baa5c81ff0316b7538ce330ee3b23b1302726de3526d5933a8ecf986"
    "ChakraPetchMedium.ttf|ChakraPetch-Medium.ttf|d480f4f97405fac3600652e2e14fd0b14339031c0af4da11582994878f04d919"
    "ChakraPetchBold.ttf|ChakraPetch-Bold.ttf|65fbf76d95651697275e19db4d717c0e95a789ddd3476478b05292104db278a0")
file(MAKE_DIRECTORY "${PULSESCOPE_FONT_DIR}")
foreach(font_entry IN LISTS PULSESCOPE_FONT_FILES)
    string(REPLACE "|" ";" font_parts "${font_entry}")
    list(GET font_parts 0 font_local)
    list(GET font_parts 1 font_remote)
    list(GET font_parts 2 font_sha256)
    set(font_path "${PULSESCOPE_FONT_DIR}/${font_local}")
    if(NOT EXISTS "${font_path}")
        message(STATUS "Downloading font ${font_remote}")
        file(DOWNLOAD
            "https://raw.githubusercontent.com/google/fonts/main/ofl/chakrapetch/${font_remote}"
            "${font_path}"
            EXPECTED_HASH SHA256=${font_sha256}
            TLS_VERIFY ON)
    endif()
endforeach()

juce_add_binary_data(PulseScopeAssets
    SOURCES
        assets/fonts/ChakraPetchRegular.ttf
        assets/fonts/ChakraPetchMedium.ttf
        assets/fonts/ChakraPetchBold.ttf)

# ------------------------------------------------------------------------------
# VST3 effect plugin for FL Studio (and any other VST3 host)
# ------------------------------------------------------------------------------
juce_add_plugin(PulseScope
    COMPANY_NAME "PulseScope Audio"
    BUNDLE_ID "com.pulsescope.visualizer"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Pscp
    PLUGIN_CODE Psc1
    FORMATS VST3
    PRODUCT_NAME "PulseScope"
    VST3_CATEGORIES "Fx" "Analyzer")

target_sources(PulseScope
    PRIVATE
        src/AudioAnalyzer.cpp
        src/AudioAnalyzer.h
        src/PipeProcess.cpp
        src/PipeProcess.h
        src/PluginEditor.cpp
        src/PluginEditor.h
        src/PluginProcessor.cpp
        src/PluginProcessor.h
        src/UiFonts.h
        src/VideoExport.cpp
        src/VideoExport.h
        src/VideoExporter.cpp
        src/VideoExporter.h
        src/VisualEngine.cpp
        src/VisualEngine.h)

target_compile_definitions(PulseScope
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        DONT_SET_USING_JUCE_NAMESPACE=1)

target_link_libraries(PulseScope
    PRIVATE
        PulseScopeAssets
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_graphics
        juce::juce_recommended_config_flags)

# ------------------------------------------------------------------------------
# Optional headless renderer, used to verify the export pipeline and to make
# the demo video without opening a DAW.
# ------------------------------------------------------------------------------
if(PULSESCOPE_BUILD_DEMO)
    juce_add_console_app(PulseScopeDemo PRODUCT_NAME "PulseScopeDemo")

    target_sources(PulseScopeDemo
        PRIVATE
            tools/HeadlessDemo.cpp
            src/AudioAnalyzer.cpp
            src/AudioAnalyzer.h
            src/PipeProcess.cpp
            src/PipeProcess.h
            src/VideoExport.cpp
            src/VideoExport.h
            src/VisualEngine.cpp
            src/VisualEngine.h)

    target_compile_definitions(PulseScopeDemo
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_STANDALONE_APPLICATION=1
            DONT_SET_USING_JUCE_NAMESPACE=1)

    target_include_directories(PulseScopeDemo PRIVATE src)

    target_link_libraries(PulseScopeDemo
        PRIVATE
            juce::juce_audio_formats
            juce::juce_dsp
            juce::juce_graphics
            juce::juce_gui_basics
            juce::juce_events
            juce::juce_core
            juce::juce_recommended_config_flags)
endif()
