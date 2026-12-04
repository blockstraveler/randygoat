cmake_minimum_required(VERSION 3.22)

# Must be set before project(). Universal (arm64 + x86_64) builds are chosen on the
# command line with -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64".
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(RandyGoat VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RG_BUILD_PLUGIN "Build the plugin (needs JUCE)" ON)
option(RG_BUILD_TESTS  "Build the DSP tests" ON)
option(RG_COPY_PLUGIN  "Copy the built plugin into the user's plug-in folders" OFF)
set(RG_JUCE_DIR "" CACHE PATH "Path to a JUCE checkout (leave empty to download JUCE)")

if(RG_BUILD_PLUGIN)
    if(RG_JUCE_DIR)
        add_subdirectory(${RG_JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG        9.0.6
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    if(APPLE)
        set(RG_FORMATS AU VST3 Standalone)
    else()
        set(RG_FORMATS VST3 Standalone)
    endif()

    juce_add_plugin(RandyGoat
        COMPANY_NAME             "RandyGoat"
        COMPANY_WEBSITE          ""
        BUNDLE_ID                com.randygoat.ringmod
        PRODUCT_NAME             "RandyGoat Ring Mod"
        DESCRIPTION              "Analogue-modelled ring modulator"
        PLUGIN_MANUFACTURER_CODE Rgot
        PLUGIN_CODE              Rgrm
        FORMATS                  ${RG_FORMATS}
        IS_SYNTH                 FALSE
        NEEDS_MIDI_INPUT         FALSE
        NEEDS_MIDI_OUTPUT        FALSE
        IS_MIDI_EFFECT           FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES          Fx Modulation
        AU_MAIN_TYPE             kAudioUnitType_Effect
        HARDENED_RUNTIME_ENABLED TRUE
        COPY_PLUGIN_AFTER_BUILD  ${RG_COPY_PLUGIN})

    target_sources(RandyGoat PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

    target_include_directories(RandyGoat PRIVATE Source)

    target_compile_definitions(RandyGoat PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(RandyGoat
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    if(RG_BUILD_TESTS)
        # Host-style tests of the processor and editor, compiled from the same sources.
        juce_add_console_app(rg_plugin_tests PRODUCT_NAME "rg_plugin_tests")
        target_sources(rg_plugin_tests PRIVATE
            tests/plugin_tests.cpp
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp)
        target_include_directories(rg_plugin_tests PRIVATE Source)
        target_compile_definitions(rg_plugin_tests PRIVATE
            JucePlugin_Name="RandyGoat Ring Mod"
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0)
        target_link_libraries(rg_plugin_tests PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    endif()
endif()

if(RG_BUILD_TESTS)
    enable_testing()
    add_executable(rg_dsp_tests tests/dsp_tests.cpp)
    target_include_directories(rg_dsp_tests PRIVATE Source)
    add_test(NAME dsp_tests COMMAND rg_dsp_tests)
    if(RG_BUILD_PLUGIN)
        add_test(NAME plugin_tests COMMAND rg_plugin_tests)
    endif()
endif()
