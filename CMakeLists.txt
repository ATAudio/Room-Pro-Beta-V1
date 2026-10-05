cmake_minimum_required(VERSION 3.22)

# Mac build settings: runs on macOS 10.13 and later, on both Apple Silicon and Intel Macs.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(Room VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local copy if one is given (-DJUCE_DIR=...), otherwise download 8.0.4.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# The interface font (Barlow Semi Condensed, SIL Open Font License). If the font
# files are in Resources/Fonts they are built into the plugin; if not, the
# plugin uses Avenir Next Condensed, which every Mac has. See Resources/Fonts/README.md.
set(ROOM_FONT_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Fonts/BarlowSemiCondensed-SemiBold.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Fonts/BarlowSemiCondensed-Bold.ttf")
set(ROOM_HAS_FONTS TRUE)
foreach(font_file ${ROOM_FONT_FILES})
    if(NOT EXISTS "${font_file}")
        set(ROOM_HAS_FONTS FALSE)
    endif()
endforeach()

if(ROOM_HAS_FONTS)
    message(STATUS "Room: building the Barlow font into the plugin")
    juce_add_binary_data(RoomFonts SOURCES ${ROOM_FONT_FILES})
    set_target_properties(RoomFonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
else()
    message(STATUS "Room: Barlow font files not found, using Avenir Next Condensed")
endif()

if(APPLE)
    set(ROOM_FORMATS AU VST3 Standalone)
else()
    set(ROOM_FORMATS VST3 Standalone)
endif()

# One function makes both editions, so they can never drift apart.
# IMPORTANT: the plugin codes and bundle IDs below must never change once released.
function(add_room_edition target product_name plugin_code bundle_suffix is_pro version)
    juce_add_plugin(${target}
        VERSION ${version}
        COMPANY_NAME "Amberleg Technology Audio"
        COMPANY_WEBSITE "https://amberlegtechnology.com"
        BUNDLE_ID "com.amberlegtechnology.audio.${bundle_suffix}"
        PLUGIN_MANUFACTURER_CODE AmbA
        PLUGIN_CODE ${plugin_code}
        PRODUCT_NAME "${product_name}"
        FORMATS ${ROOM_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        AU_MAIN_TYPE kAudioUnitType_Effect
        VST3_CATEGORIES Fx Reverb
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Room listens to your microphone so you can play sound through the room."
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(${target} PRIVATE
        Source/RoomEngine.cpp
        Source/GenerationBuilder.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

    target_compile_definitions(${target} PUBLIC
        ROOM_PRO=${is_pro}
        ROOM_EMBEDDED_FONTS=$<BOOL:${ROOM_HAS_FONTS}>
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    if(ROOM_HAS_FONTS)
        target_link_libraries(${target} PRIVATE RoomFonts)
    endif()
endfunction()

# This repository builds Room Pro. (Room Lite is built from the same code in its own repository.)
add_room_edition(RoomPro  "Room Pro"  RmPr room.pro  1 1.0.0)

# The DSP test. Runs without JUCE: ./EngineTest
add_executable(EngineTest Tests/EngineTest.cpp Source/RoomEngine.cpp)
target_include_directories(EngineTest PRIVATE Source)
