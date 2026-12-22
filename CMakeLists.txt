cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimale macOS-Version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal Binary (Apple Silicon + Intel)")
endif()

# Windows: Laufzeitbibliothek statisch einbinden, damit keine VC++-Redistributable nötig ist.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(FLVideoSync VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: lokaler Ordner "JUCE" (falls vorhanden), sonst automatisch herunterladen.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(PLUGIN_FORMATS VST3 AU)
else()
    set(PLUGIN_FORMATS VST3)
endif()

juce_add_plugin(FLVideoSync
    COMPANY_NAME "pocketdigits"
    BUNDLE_ID "io.github.pocketdigits.flvideosync"
    PLUGIN_MANUFACTURER_CODE Pkdg
    PLUGIN_CODE Fvsy
    PRODUCT_NAME "FL Video Sync"
    FORMATS ${PLUGIN_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Tools
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(FLVideoSync PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/VideoView.cpp
    Source/FrameProvider.cpp
    Source/VideoAudio.cpp
    Source/UpdateChecker.cpp)

if(APPLE)
    target_sources(FLVideoSync PRIVATE Source/VideoDecoder_mac.mm)
    target_link_libraries(FLVideoSync PRIVATE
        "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
elseif(WIN32)
    target_sources(FLVideoSync PRIVATE Source/VideoDecoder_win.cpp)
    target_link_libraries(FLVideoSync PRIVATE mfplat mfreadwrite mfuuid propsys ole32)
else()
    message(FATAL_ERROR "FL Video Sync unterstützt nur macOS und Windows.")
endif()

# Quelltexte sind UTF-8 (Umlaute in der Oberfläche)
if(MSVC)
    target_compile_options(FLVideoSync PRIVATE /utf-8)
endif()

target_compile_definitions(FLVideoSync PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(FLVideoSync
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Automatische Tests (nur macOS): cmake -DFLVS_BUILD_TESTS=ON
option(FLVS_BUILD_TESTS "Test-Programm bauen" OFF)

if(FLVS_BUILD_TESTS AND APPLE)
    juce_add_console_app(SyncTests PRODUCT_NAME "SyncTests")
    target_sources(SyncTests PRIVATE
        Tests/SyncTests.mm
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/VideoView.cpp
        Source/FrameProvider.cpp
        Source/VideoAudio.cpp
        Source/UpdateChecker.cpp
        Source/VideoDecoder_mac.mm)
    target_compile_definitions(SyncTests PRIVATE
        JucePlugin_Name="FL Video Sync"
        JucePlugin_VersionString="${PROJECT_VERSION}"
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(SyncTests PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_gui_basics
        "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo"
        juce::juce_recommended_config_flags)
endif()
