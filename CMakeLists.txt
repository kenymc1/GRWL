cmake_minimum_required(VERSION 3.22)

project(TOXN VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(TOXN_BUILD_TESTS "Build the tests" ON)
option(TOXN_BUILD_PLUGIN "Build the plugin itself" ON)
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

set(TOXN_DSP_SOURCES Source/dsp/Engine.cpp Source/dsp/Wavetable.cpp)

if(TOXN_BUILD_PLUGIN)
    set(TOXN_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND TOXN_FORMATS AU)
    endif()

    juce_add_plugin(TOXN
        PRODUCT_NAME "TOXN"
        COMPANY_NAME "McEastlandAudio"
        BUNDLE_ID com.mceastlandmedia.toxn
        PLUGIN_MANUFACTURER_CODE McEm
        PLUGIN_CODE Tox1
        FORMATS ${TOXN_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        ICON_BIG Resources/icon/TOXN-icon-1024.png
        ICON_SMALL Resources/icon/TOXN-icon-256.png
        COPY_PLUGIN_AFTER_BUILD FALSE)

    # Inter typeface (SIL Open Font License, see Resources/fonts/OFL.txt), embedded so TOXN looks the same on every computer.
    juce_add_binary_data(ToxnFonts SOURCES
        Resources/fonts/Inter-Light.otf
        Resources/fonts/Inter-Regular.otf
        Resources/fonts/Inter-Medium.otf
        Resources/fonts/Inter-Bold.otf
        Resources/fonts/Inter-ExtraBold.otf
        Resources/fonts/InterDisplay-Black.otf)

    target_sources(TOXN PRIVATE
        ${TOXN_DSP_SOURCES}
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/gui/ToxnLookAndFeel.cpp
        Source/gui/Widgets.cpp
        Source/gui/TopDisplay.cpp
        Source/gui/Panels.cpp
        Source/gui/PresetBar.cpp
        Source/gui/Keys.cpp
        Source/gui/AboutSplash.cpp
        Source/gui/DragOut.cpp)

    target_include_directories(TOXN PRIVATE Source)

    target_compile_definitions(TOXN PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(TOXN
        PRIVATE
            ToxnFonts
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

if(TOXN_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(ToxnDspTests PRODUCT_NAME "ToxnDspTests")
    target_sources(ToxnDspTests PRIVATE Tests/DspTests.cpp ${TOXN_DSP_SOURCES})
    target_include_directories(ToxnDspTests PRIVATE Source)
    target_compile_definitions(ToxnDspTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(ToxnDspTests PRIVATE juce::juce_audio_basics juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME ToxnDspTests COMMAND ToxnDspTests)

    if(TOXN_BUILD_PLUGIN)
        # Loads the built VST3 the way a DAW does (scan, instantiate, process, automate, save/restore, open editor).
        juce_add_console_app(ToxnHostTest PRODUCT_NAME "ToxnHostTest")
        target_sources(ToxnHostTest PRIVATE Tests/HostTest.cpp)
        target_include_directories(ToxnHostTest PRIVATE Source)
        target_compile_definitions(ToxnHostTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(ToxnHostTest PRIVATE juce::juce_audio_processors juce::juce_gui_basics
            juce::juce_recommended_config_flags)

        # Opens TOXN's own window and checks the About splash: the logo opens it, Esc or a click closes it. Linux only.
        if(NOT APPLE AND NOT WIN32)
            juce_add_console_app(ToxnAboutTest PRODUCT_NAME "ToxnAboutTest")
            target_sources(ToxnAboutTest PRIVATE Tests/AboutTest.cpp)
            target_include_directories(ToxnAboutTest PRIVATE Source $<TARGET_PROPERTY:TOXN,INCLUDE_DIRECTORIES>)
            target_compile_definitions(ToxnAboutTest PRIVATE $<TARGET_PROPERTY:TOXN,COMPILE_DEFINITIONS> ABOUT_PROCESSOR=ToxnAudioProcessor)
            target_link_libraries(ToxnAboutTest PRIVATE TOXN ToxnFonts juce::juce_recommended_config_flags)

            # RANDOM, SAMPLE and DRAG against the real processor and window.
            juce_add_console_app(ToxnFeatureTest PRODUCT_NAME "ToxnFeatureTest")
            target_sources(ToxnFeatureTest PRIVATE Tests/FeatureTest.cpp)
            target_include_directories(ToxnFeatureTest PRIVATE Source $<TARGET_PROPERTY:TOXN,INCLUDE_DIRECTORIES>)
            target_compile_definitions(ToxnFeatureTest PRIVATE $<TARGET_PROPERTY:TOXN,COMPILE_DEFINITIONS>)
            target_link_libraries(ToxnFeatureTest PRIVATE TOXN ToxnFonts juce::juce_recommended_config_flags)
        endif()

        # Renders a riff through the VST3 to a WAV (only when asked for: -DTOXN_BUILD_TOOLS=ON).
        if(TOXN_BUILD_TOOLS)
            juce_add_console_app(ToxnRender PRODUCT_NAME "ToxnRender")
            target_sources(ToxnRender PRIVATE tools/Render.cpp)
            target_include_directories(ToxnRender PRIVATE Source)
            target_compile_definitions(ToxnRender PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
            target_link_libraries(ToxnRender PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_basics
                juce::juce_recommended_config_flags)
        endif()

        # Opens TOXN in a window playing a bass line, to look at the screen without a DAW.
        juce_add_console_app(ToxnUiPreview PRODUCT_NAME "ToxnUiPreview")
        target_sources(ToxnUiPreview PRIVATE Tests/UiPreview.cpp)
        target_compile_definitions(ToxnUiPreview PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(ToxnUiPreview PRIVATE juce::juce_audio_processors juce::juce_gui_basics
            juce::juce_recommended_config_flags)
    endif()
endif()
