cmake_minimum_required (VERSION 3.22)

set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")      # no runtime to install alongside the plugin
project (TerrawireAudio VERSION 1.4.1 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

set (JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "JUCE 8 source tree")
add_subdirectory ("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
juce_set_vst2_sdk_path ("${CMAKE_CURRENT_SOURCE_DIR}/vst2")

# ---- Sound: plain C++, no framework ----------------------------------------------------------------------------------
add_library (engine STATIC
    engine/Glitch.cpp
    engine/PitchShifter.cpp
    engine/PitchTracker.cpp
    engine/Reverb.cpp
    engine/Robot.cpp
    engine/VoiceEngine.cpp)
target_include_directories (engine PUBLIC engine)
if (MSVC)
    target_compile_options (engine PRIVATE /O2 /fp:fast /W4)
else()
    target_compile_options (engine PRIVATE -O3 -ffast-math -Wall)
endif()

# ---- The plugin ------------------------------------------------------------------------------------------------------
juce_add_binary_data (artwork HEADER_NAME BinaryData.h NAMESPACE BinaryData SOURCES
    assets/NationalPark-Bold.ttf
    assets/panel.jpg)

set (plugin_sources
    plugin/Analyzer.cpp
    plugin/DotText.cpp
    plugin/Knob.cpp
    plugin/Look.cpp
    plugin/PluginEditor.cpp
    plugin/PluginProcessor.cpp
    plugin/Selector.cpp)

set (juce_options
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

juce_add_plugin (Terrawire
    PRODUCT_NAME "TERRAWIRE AUDIO"
    DESCRIPTION "The only voice plugin you will ever need"
    COMPANY_NAME "Terrawire Audio"
    BUNDLE_ID com.terrawire.audio
    PLUGIN_MANUFACTURER_CODE Terw
    PLUGIN_CODE Twv1
    FORMATS VST VST3
    VST2_CATEGORY kPlugCategEffect
    VST3_CATEGORIES Fx "Pitch Shift"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources (Terrawire PRIVATE ${plugin_sources})
target_compile_definitions (Terrawire PUBLIC ${juce_options})
target_link_libraries (Terrawire
    PRIVATE engine artwork juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# ---- The Windows app -------------------------------------------------------------------------------------------------
if (WIN32)
    juce_add_binary_data (deck_artwork HEADER_NAME DeckData.h NAMESPACE DeckData SOURCES assets/deck.jpg)

    # Tells voice from noise: see third_party/rnnoise
    set (rnnoise third_party/rnnoise/src)
    add_library (rnnoise STATIC
        ${rnnoise}/celt_lpc.c ${rnnoise}/denoise.c ${rnnoise}/kiss_fft.c ${rnnoise}/nnet.c ${rnnoise}/nnet_default.c
        ${rnnoise}/parse_lpcnet_weights.c ${rnnoise}/pitch.c ${rnnoise}/rnn.c ${rnnoise}/rnnoise_data.c ${rnnoise}/rnnoise_tables.c)
    target_include_directories (rnnoise PUBLIC third_party/rnnoise/include ${rnnoise})
    target_compile_definitions (rnnoise PRIVATE _CRT_SECURE_NO_WARNINGS)
    if (MSVC)
        target_compile_options (rnnoise PRIVATE /O2 /fp:fast /W0 /D__SSE2__)     # every 64-bit PC has SSE2, but this compiler does not say so
    endif()

    # Everything but the app's entry point, so that the tests can use it too
    add_library (app_parts STATIC ${plugin_sources}
        app/ClockBridge.cpp
        app/Deck.cpp
        app/FeedbackFilter.cpp
        app/Level.cpp
        app/Microphone.cpp
        app/NoiseFilter.cpp
        app/Room.cpp
        app/Studio.cpp
        app/Takes.cpp)
    target_include_directories (app_parts PUBLIC app plugin INTERFACE $<TARGET_PROPERTY:app_parts,INCLUDE_DIRECTORIES>)
    target_compile_definitions (app_parts
        PUBLIC ${juce_options} JUCE_ASIO=1 JUCE_DIRECTSOUND=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_STANDALONE_APPLICATION=1
            JucePlugin_Name="TERRAWIRE AUDIO" _CRT_SECURE_NO_WARNINGS
        INTERFACE $<TARGET_PROPERTY:app_parts,COMPILE_DEFINITIONS>)
    target_link_libraries (app_parts
        PRIVATE juce::juce_audio_utils rnnoise
        PUBLIC engine artwork deck_artwork juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    juce_add_gui_app (TerrawireApp
        PRODUCT_NAME "TERRAWIRE AUDIO"
        DESCRIPTION "The only voice plugin you will ever need"
        COMPANY_NAME "Terrawire Audio"
        BUNDLE_ID com.terrawire.audio.app
        ICON_BIG assets/icon.png)
    target_sources (TerrawireApp PRIVATE app/Main.cpp)
    target_compile_definitions (TerrawireApp PRIVATE
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:TerrawireApp,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:TerrawireApp,JUCE_VERSION>")
    target_link_libraries (TerrawireApp PRIVATE app_parts)

    # Runs the app's sound on real devices and reports how it went
    add_executable (devices tests/devices.cpp)
    target_link_libraries (devices PRIVATE app_parts)

    # Opens the app's window off screen, plays a WAV through it and saves a picture
    add_executable (app_shot tests/app_shot.cpp)
    target_link_libraries (app_shot PRIVATE app_parts)

    add_executable (app_test tests/app_test.cpp)
    target_link_libraries (app_test PRIVATE app_parts)
endif()

# ---- Tests -----------------------------------------------------------------------------------------------------------
add_executable (engine_test tests/engine_test.cpp)
target_link_libraries (engine_test PRIVATE engine)

add_executable (render tests/render.cpp)
target_compile_definitions (render PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries (render PRIVATE engine)

# Loads the finished plugin, VST2 or VST3, the way a DAW does
juce_add_console_app (host_test PRODUCT_NAME "host_test")
target_sources (host_test PRIVATE tests/host_test.cpp)
target_compile_definitions (host_test PRIVATE ${juce_options} JUCE_PLUGINHOST_VST=1 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 _CRT_SECURE_NO_WARNINGS)
target_link_libraries (host_test PRIVATE juce_vst2_sdk juce::juce_audio_processors juce::juce_gui_basics
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Opens the plugin's window with sound running through it and saves a picture
juce_add_console_app (window_shot PRODUCT_NAME "window_shot")
target_sources (window_shot PRIVATE tests/window_shot.cpp ${plugin_sources})
target_include_directories (window_shot PRIVATE plugin)
target_compile_definitions (window_shot PRIVATE ${juce_options} JucePlugin_Name="TERRAWIRE AUDIO" JUCE_MODAL_LOOPS_PERMITTED=1 _CRT_SECURE_NO_WARNINGS)
target_link_libraries (window_shot PRIVATE engine artwork juce::juce_audio_utils
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
