cmake_minimum_required(VERSION 3.22)

project(GRWL VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(GRWL_BUILD_TESTS "Build the tests" ON)
option(GRWL_BUILD_PLUGIN "Build the plugin itself" ON)
set(JUCE_SOURCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout. Leave empty to download JUCE 8 automatically.")

if(JUCE_SOURCE_DIR)
    add_subdirectory(${JUCE_SOURCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(GRWL_DSP_SOURCES Source/dsp/Engine.cpp)

if(GRWL_BUILD_PLUGIN)
    set(GRWL_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND GRWL_FORMATS AU)
    endif()

    juce_add_plugin(GRWL
        PRODUCT_NAME "GRWL"
        COMPANY_NAME "McEastland Media Group"
        BUNDLE_ID com.mceastlandmedia.grwl
        PLUGIN_MANUFACTURER_CODE McEm
        PLUGIN_CODE Grw1
        FORMATS ${GRWL_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        COPY_PLUGIN_AFTER_BUILD FALSE)

    # Inter typeface (SIL Open Font License, see Resources/fonts/OFL.txt), embedded so GRWL looks the same on every computer.
    juce_add_binary_data(GrwlFonts SOURCES
        Resources/fonts/Inter-Regular.otf
        Resources/fonts/Inter-Medium.otf
        Resources/fonts/Inter-Bold.otf
        Resources/fonts/Inter-ExtraBold.otf
        Resources/fonts/InterDisplay-Black.otf)

    target_sources(GRWL PRIVATE
        ${GRWL_DSP_SOURCES}
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/gui/GrwlLookAndFeel.cpp
        Source/gui/Widgets.cpp
        Source/gui/TopDisplay.cpp
        Source/gui/Panels.cpp
        Source/gui/PresetBar.cpp
        Source/gui/Keys.cpp)

    target_include_directories(GRWL PRIVATE Source)

    target_compile_definitions(GRWL PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(GRWL
        PRIVATE
            GrwlFonts
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

if(GRWL_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(GrwlDspTests PRODUCT_NAME "GrwlDspTests")
    target_sources(GrwlDspTests PRIVATE Tests/DspTests.cpp ${GRWL_DSP_SOURCES})
    target_include_directories(GrwlDspTests PRIVATE Source)
    target_compile_definitions(GrwlDspTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(GrwlDspTests PRIVATE juce::juce_audio_basics juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME GrwlDspTests COMMAND GrwlDspTests)

    if(GRWL_BUILD_PLUGIN)
        # Loads the built VST3 the way a DAW does (scan, instantiate, process, automate, save/restore, open editor).
        juce_add_console_app(GrwlHostTest PRODUCT_NAME "GrwlHostTest")
        target_sources(GrwlHostTest PRIVATE Tests/HostTest.cpp)
        target_compile_definitions(GrwlHostTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(GrwlHostTest PRIVATE juce::juce_audio_processors juce::juce_gui_basics
            juce::juce_recommended_config_flags)

        # Opens GRWL in a window playing a bass line, to look at the screen without a DAW.
        juce_add_console_app(GrwlUiPreview PRODUCT_NAME "GrwlUiPreview")
        target_sources(GrwlUiPreview PRIVATE Tests/UiPreview.cpp)
        target_compile_definitions(GrwlUiPreview PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(GrwlUiPreview PRIVATE juce::juce_audio_processors juce::juce_gui_basics
            juce::juce_recommended_config_flags)
    endif()
endif()
