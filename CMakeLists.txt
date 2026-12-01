cmake_minimum_required(VERSION 3.22)

project(MIX_AURA VERSION 1.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # runtime estático: o .vst3 não depende de DLLs do Visual C++

# ---------------------------------------------------------------------------
# JUCE: usa a pasta ./JUCE se existir (submódulo/cópia local); senão baixa a 8.0.4 automaticamente
# ---------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(MixAura
    PRODUCT_NAME "MIX AURA"
    COMPANY_NAME "MIX AURA"
    COMPANY_WEBSITE "https://mixaura.app"
    BUNDLE_ID "com.mixaura.dragon"
    PLUGIN_MANUFACTURER_CODE Mxau          # 4 caracteres, 1ª maiúscula — identificador do fabricante
    PLUGIN_CODE MxAd                       # identificador único do plugin
    DESCRIPTION "MIX AURA - Professional Vocal Processing (Dragao)"
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Dynamics EQ Reverb
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST FALSE)

juce_add_binary_data(MixAuraAssets SOURCES
    Resources/dragon.jpg
    Resources/Cinzel-Bold.ttf
    Resources/Manrope-SemiBold.ttf
    Resources/Manrope-ExtraBold.ttf
    Resources/JetBrainsMono.ttf)

target_sources(MixAura PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/params/Params.cpp
    Source/params/Presets.cpp
    Source/params/Magic.cpp
    Source/params/Assistant.cpp
    Source/dsp/MixAuraEngine.cpp
    Source/gui/Theme.cpp
    Source/gui/Knob.cpp
    Source/gui/DragonHero.cpp
    Source/gui/EqView.cpp
    Source/gui/Panels.cpp)

target_include_directories(MixAura PRIVATE Source)

target_compile_definitions(MixAura PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

if(MSVC)
    target_compile_options(MixAura PRIVATE /utf-8 /W3)
endif()

target_link_libraries(MixAura
    PRIVATE
        MixAuraAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Testes offline do motor (opcional): cmake -DMIXAURA_BUILD_TESTS=ON
# ---------------------------------------------------------------------------
option(MIXAURA_BUILD_TESTS "Compilar testes offline do motor" OFF)
if(MIXAURA_BUILD_TESTS)
    juce_add_console_app(MixAuraTests PRODUCT_NAME "MixAuraTests")
    target_sources(MixAuraTests PRIVATE tests/EngineTest.cpp
        Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/params/Params.cpp Source/params/Presets.cpp
        Source/params/Magic.cpp Source/params/Assistant.cpp Source/dsp/MixAuraEngine.cpp Source/gui/Theme.cpp
        Source/gui/Knob.cpp Source/gui/DragonHero.cpp Source/gui/EqView.cpp Source/gui/Panels.cpp)
    target_include_directories(MixAuraTests PRIVATE Source)
    target_compile_definitions(MixAuraTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="MIX AURA")
    target_link_libraries(MixAuraTests PRIVATE MixAuraAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

    juce_add_console_app(MixAuraSnapshot PRODUCT_NAME "MixAuraSnapshot")
    get_target_property(_mx_src MixAuraTests SOURCES)
    list(REMOVE_ITEM _mx_src tests/EngineTest.cpp)
    target_sources(MixAuraSnapshot PRIVATE tests/Snapshot.cpp ${_mx_src})
    target_include_directories(MixAuraSnapshot PRIVATE Source)
    target_compile_definitions(MixAuraSnapshot PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="MIX AURA")
    target_link_libraries(MixAuraSnapshot PRIVATE MixAuraAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
