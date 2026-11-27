cmake_minimum_required(VERSION 3.22)

project(TapeDeckVST VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# No WebKit/CURL — keeps the binary light and host-sandbox friendly.
add_compile_definitions(JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

# --- JUCE: use a local checkout (../JUCE) if present, otherwise FetchContent ---
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# ============================================================================
# TapeDeckVST — tape-deck plugin (same tr::TapeDeck core as the Transformator
# DAW): 4 decks, internal routing matrix, Neve 1073/1081 channel per deck,
# deck OUT faders, master compressor + brickwall limiter, MIDI-pitch mode.
# All parameters are host-automatable.
# ============================================================================
set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
else()
    list(APPEND PLUGIN_FORMATS LV2)
endif()

juce_add_plugin(TapeDeckVST
    PRODUCT_NAME "TapeDeck"
    BUNDLE_ID    "com.ketile.tapedeck"
    PLUGIN_CODE  "Tdk1"
    VERSION      0.1.0
    COMPANY_NAME "Ketile"
    PLUGIN_MANUFACTURER_CODE "Ktle"
    FORMATS      ${PLUGIN_FORMATS}
    LV2URI       "https://ketilepetil.github.io/tapedeck-vst"
    IS_SYNTH     FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(TapeDeckVST PRIVATE
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.cpp
    Source/plugin/PluginLookAndFeel.cpp
    Source/core/TapeDeck.cpp
    Source/core/ProModules.cpp
    Source/core/Effects.cpp
)

target_include_directories(TapeDeckVST PRIVATE Source)

target_compile_definitions(TapeDeckVST PRIVATE
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

target_link_libraries(TapeDeckVST PRIVATE
    juce::juce_audio_processors
    juce::juce_audio_devices
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_dsp
    juce::juce_recommended_config_flags
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(TapeDeckVST PRIVATE -Wall -Wextra)
endif()
