cmake_minimum_required(VERSION 3.22)

# Domyślnie budujemy pod TWOJEGO Maca (Intel albo Apple Silicon) i jego system,
# więc działa ze starszym macOS i samymi Command Line Tools (bez pełnego Xcode).
# Uniwersalny binarek robi workflow na GitHubie (-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64").

project(ClubLightShow VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(PLUGIN_FORMATS VST3 AU)
else()
    set(PLUGIN_FORMATS VST3)
endif()

juce_add_plugin(ClubLightShow
    COMPANY_NAME "ClubLab"
    PRODUCT_NAME "Club Light Show"
    PLUGIN_MANUFACTURER_CODE Clbl
    PLUGIN_CODE Clsh
    FORMATS ${PLUGIN_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD TRUE)

juce_generate_juce_header(ClubLightShow)

target_sources(ClubLightShow PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h)

target_compile_definitions(ClubLightShow PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(ClubLightShow
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
