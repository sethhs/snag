cmake_minimum_required(VERSION 3.22)
project(Snag VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt)
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.12 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Snag
    COMPANY_NAME "Snag"
    PLUGIN_MANUFACTURER_CODE Snag
    PLUGIN_CODE Sng1
    FORMATS VST3
    PRODUCT_NAME "Snag"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE)
target_sources(Snag PRIVATE source/plugin.cpp)
target_compile_definitions(Snag PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(Snag PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

juce_add_console_app(snag_test)
target_sources(snag_test PRIVATE source/test.cpp)
target_compile_definitions(snag_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(snag_test PRIVATE juce::juce_audio_formats juce::juce_dsp)

juce_add_console_app(snag_snapshot)
target_sources(snag_snapshot PRIVATE source/snapshot.cpp)
target_compile_definitions(snag_snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(snag_snapshot PRIVATE juce::juce_audio_utils juce::juce_dsp)
