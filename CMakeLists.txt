cmake_minimum_required(VERSION 3.22)

project(Circular VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# Pin verified stable releases
FetchContent_Declare(
    juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE
)

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.16.1
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(juce nlohmann_json Catch2)

if(MSVC)
    add_compile_options(/EHsc /utf-8)
endif()

option(CIRCULAR_ENABLE_LTO "Enable Link-Time Optimization on plugin binaries" OFF)

set(CIRCULAR_ENGINE_SOURCES
    Source/Core/ParameterInterface.cpp
    Source/DSP/WavetableBank.cpp
    Source/DSP/OscillatorEngine.cpp
    Source/DSP/EnvelopeEngine.cpp
    Source/DSP/FilterEngine.cpp
    Source/DSP/ModulationEngine.cpp
    Source/DSP/EffectsChain.cpp
    Source/Engine/VoiceManager.cpp
    Source/Engine/RoutingGraph.cpp
    Source/Engine/AudioEngine.cpp
    Source/State/PresetManager.cpp
    Source/State/FactoryLibrary.cpp
)

set(CIRCULAR_PLUGIN_SOURCES
    Source/Plugin/CircularProcessor.cpp
    Source/UI/CircularLookAndFeel.cpp
    Source/UI/Widgets.cpp
    Source/UI/MainSynthTab.cpp
    Source/UI/ModFxTab.cpp
    Source/UI/PatchbayTab.cpp
    Source/UI/PresetBrowserModal.cpp
    Source/UI/NakedViewComponent.cpp
    Source/UI/CircularEditor.cpp
)

set(CIRCULAR_TEST_SOURCES
    Tests/M0_FoundationTests.cpp
    Tests/M1_OscillatorVoiceTests.cpp
    Tests/M2_EnvelopeFilterTests.cpp
    Tests/M3_RoutingModulationTests.cpp
    Tests/M4_EffectsTests.cpp
    Tests/M5_PresetStateTests.cpp
    Tests/M6_UiSmokeTests.cpp
    Tests/M7_NakedViewTests.cpp
    Tests/M8_FactoryPresetTests.cpp
    Tests/M9_QaBenchmarkTests.cpp
)

if(MSVC)
    set_source_files_properties(
        ${CIRCULAR_ENGINE_SOURCES}
        ${CIRCULAR_PLUGIN_SOURCES}
        ${CIRCULAR_TEST_SOURCES}
        PROPERTIES COMPILE_OPTIONS "/W4;/permissive-;/WX"
    )
endif()

# Core DSP, Engine, Routing, Parameters & State (decoupled from UI editor)
add_library(CircularEngine STATIC
    ${CIRCULAR_ENGINE_SOURCES}
)

target_include_directories(CircularEngine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
)

target_compile_definitions(CircularEngine PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(CircularEngine PUBLIC
    juce::juce_core
    juce::juce_audio_basics
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_cryptography
    juce::juce_dsp
    juce::juce_recommended_config_flags
    $<$<BOOL:${CIRCULAR_ENABLE_LTO}>:juce::juce_recommended_lto_flags>
    nlohmann_json::nlohmann_json
)

function(circular_apply_compile_options target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            $<$<CONFIG:Release>:/O2 /arch:AVX2>
        )
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall -Wextra -Wpedantic
            $<$<CONFIG:Release>:-O3 -mavx2>
        )
    endif()
endfunction()

circular_apply_compile_options(CircularEngine)

# Plugin Target: VST3 + Standalone
juce_add_plugin(Circular
    COMPANY_NAME "Circular Audio"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Circ
    PLUGIN_CODE Crcl
    FORMATS VST3 Standalone
    VST3_CATEGORIES "Instrument|Synth"
    PRODUCT_NAME "Circular"
    BUNDLE_ID "com.circularaudio.circular"
)

target_sources(Circular PRIVATE
    ${CIRCULAR_PLUGIN_SOURCES}
)

target_link_libraries(Circular PUBLIC
    CircularEngine
    juce::juce_audio_utils
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    $<$<BOOL:${CIRCULAR_ENABLE_LTO}>:juce::juce_recommended_lto_flags>
)

circular_apply_compile_options(Circular)

# Headless Unit & DSP Test Suite
enable_testing()
add_executable(CircularTests
    ${CIRCULAR_TEST_SOURCES}
)

target_link_libraries(CircularTests PRIVATE
    Circular
    Catch2::Catch2WithMain
)

circular_apply_compile_options(CircularTests)

include(CTest)
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")
include(Catch)
catch_discover_tests(CircularTests)
