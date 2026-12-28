cmake_minimum_required(VERSION 3.22)
project(GlitchFX VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Self-contained static MSVC runtime on Windows 10+ x64 (no external VCRUNTIME DLL needed)
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(GLITCHFX_BUILD_TESTS "Build standalone DSP smoke test and VST3 host-load test" ON)
set(JUCE_DIR "" CACHE PATH "Optional path to an existing JUCE checkout")

if(JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE from: ${JUCE_DIR}")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    message(STATUS "Fetching JUCE 8.0.15 via FetchContent...")
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(GLITCHFX_FORMATS VST3 AU Standalone)
else()
    set(GLITCHFX_FORMATS VST3 Standalone)
endif()

juce_add_plugin(GlitchFX
    COMPANY_NAME                "GlitchFX Audio"
    COMPANY_WEBSITE             "https://example.com"
    BUNDLE_ID                   "com.glitchfxaudio.glitchfx"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    PLUGIN_MANUFACTURER_CODE    GfxA
    PLUGIN_CODE                 GlFx
    FORMATS                     ${GLITCHFX_FORMATS}
    PRODUCT_NAME                "Glitch FX"
)

target_sources(GlitchFX
    PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
        Source/UI/GlitchLookAndFeel.h
        Source/UI/GlitchLookAndFeel.cpp
        Source/DSP/TimingClock.h
        Source/DSP/TextureEngine.h
        Source/DSP/SliceEngine.h
        Source/DSP/StutterEngine.h
        Source/DSP/GranularPitchEngine.h
        Source/DSP/GateEngine.h
        Source/DSP/GlitchDSPChain.h
)

target_include_directories(GlitchFX
    PRIVATE
        Source
)

target_compile_definitions(GlitchFX
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

if(WIN32)
    target_compile_definitions(GlitchFX PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
endif()

target_link_libraries(GlitchFX
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(GLITCHFX_BUILD_TESTS)
    add_executable(GlitchFX_DspSmokeTest Tests/DspSmokeTest.cpp)
    target_include_directories(GlitchFX_DspSmokeTest PRIVATE Source)
    if(MSVC)
        target_compile_options(GlitchFX_DspSmokeTest PRIVATE /W4)
    else()
        target_compile_options(GlitchFX_DspSmokeTest PRIVATE -Wall -Wextra -Wpedantic)
        target_link_libraries(GlitchFX_DspSmokeTest PRIVATE m)
    endif()

    juce_add_console_app(GlitchFX_Vst3HostTest
        PRODUCT_NAME "GlitchFX_Vst3HostTest"
    )
    target_sources(GlitchFX_Vst3HostTest
        PRIVATE
            Tests/Vst3HostTest.cpp
    )
    target_compile_definitions(GlitchFX_Vst3HostTest
        PRIVATE
            JUCE_PLUGINHOST_VST3=1
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )
    if(WIN32)
        target_compile_definitions(GlitchFX_Vst3HostTest PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
    endif()
    target_link_libraries(GlitchFX_Vst3HostTest
        PRIVATE
            juce::juce_audio_processors
            juce::juce_events
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()
