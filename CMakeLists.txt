cmake_minimum_required(VERSION 3.22)

# Universal Binary (Apple Silicon + Intel) for macOS Logic Pro compatibility
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build universal macOS binaries")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment target")
endif()

project(JanRayOverdrive VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(JANRAY_BUILD_TESTS "Build standalone C++ DSP verification tests" ON)

# Fetch latest JUCE 8 release via FetchContent (or use local JUCE_DIR if supplied)
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.17-security
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# Platform-appropriate plugin formats: AU + VST3 + Standalone on macOS, VST3 + Standalone elsewhere
if(APPLE)
    set(JANRAY_PLUGIN_FORMATS AU VST3 Standalone)
else()
    set(JANRAY_PLUGIN_FORMATS VST3 Standalone)
endif()

juce_add_plugin(JanRayOverdrive
    COMPANY_NAME                "XGQ Audio"
    COMPANY_WEBSITE             "https://github.com/xgq-audio/jan-ray-overdrive"
    COMPANY_EMAIL               "support@xgqaudio.local"
    BUNDLE_ID                   "com.xgqaudio.janrayoverdrive"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    PLUGIN_MANUFACTURER_CODE    XgqA
    PLUGIN_CODE                 JRay
    FORMATS                     ${JANRAY_PLUGIN_FORMATS}
    PRODUCT_NAME                "Jan Ray Overdrive"
    AU_MAIN_TYPE                kAudioUnitType_Effect
    VST3_CATEGORIES             "Fx" "Distortion"
    MICROPHONE_PERMISSION_ENABLED FALSE
)

target_sources(JanRayOverdrive
    PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
        Source/DSP/CircuitConstants.h
        Source/DSP/AnalogStages.h
        Source/DSP/JanRayChannelDSP.h
        Source/UI/BrassPedalLookAndFeel.h
        Source/UI/BrassPedalLookAndFeel.cpp
)

target_include_directories(JanRayOverdrive
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_compile_definitions(JanRayOverdrive
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
)

target_link_libraries(JanRayOverdrive
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(JANRAY_BUILD_TESTS)
    enable_testing()
    add_executable(JanRayDSPTests
        Tests/JanRayDSPTests.cpp
        Source/DSP/CircuitConstants.h
        Source/DSP/AnalogStages.h
        Source/DSP/JanRayChannelDSP.h
    )
    target_include_directories(JanRayDSPTests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/Source
    )
    if(MSVC)
        target_compile_options(JanRayDSPTests PRIVATE /W4 /O2)
    else()
        target_compile_options(JanRayDSPTests PRIVATE -Wall -Wextra -Wpedantic -O2)
    endif()
    add_test(NAME JanRayDSPTests COMMAND JanRayDSPTests)
endif()
