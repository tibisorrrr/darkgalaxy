cmake_minimum_required(VERSION 3.22)
project(Galaxy VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(Galaxy
    COMPANY_NAME "Galaxy Audio"
    BUNDLE_ID "com.galaxyaudio.galaxy"
    PLUGIN_MANUFACTURER_CODE GxyA
    PLUGIN_CODE GxL1
    PRODUCT_NAME "Galaxy"
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Galaxy PRIVATE Source/Plugin.cpp Source/Plugin.h Source/Engine.h
    Source/GalaxyAudio.h Source/GalaxyExport.h Source/GalaxyEditor.cpp Source/GalaxyEditor.h)
target_compile_definitions(Galaxy PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Galaxy PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags)
if(WIN32)
    target_compile_definitions(Galaxy PRIVATE NOMINMAX)
    target_link_libraries(Galaxy PRIVATE mfplat mfreadwrite mf mfuuid ole32)
endif()
enable_testing()
add_executable(engine_tests Tests/EngineTests.cpp)
target_include_directories(engine_tests PRIVATE Source)
add_test(NAME engine_tests COMMAND engine_tests)
add_executable(audio_tests Tests/AudioTests.cpp)
target_include_directories(audio_tests PRIVATE Source)
add_test(NAME audio_tests COMMAND audio_tests)
