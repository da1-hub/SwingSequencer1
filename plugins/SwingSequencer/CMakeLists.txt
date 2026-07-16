# SwingSequencer — MIDI Grid Sequencer with Asymmetric Swing
# WebView UI (HTML5 Canvas), pure MIDI output, no audio I/O
# Formats: VST3 (Windows + macOS), AU (macOS only)

# ============================================
# PLATFORM-SPECIFIC CONFIGURATION
# ============================================
set(NEEDS_WEBVIEW2 FALSE)
set(NEEDS_WEB_BROWSER FALSE)
set(SS_FORMATS "")

if(WIN32)
    set(SS_FORMATS VST3 Standalone)
    set(NEEDS_WEBVIEW2 TRUE)
elseif(APPLE)
    set(SS_FORMATS VST3 AU Standalone)
elseif(UNIX)
    set(SS_FORMATS VST3 Standalone)
    set(NEEDS_WEB_BROWSER TRUE)
else()
    message(FATAL_ERROR "Unsupported platform")
endif()

message(STATUS "SwingSequencer: Building formats: ${SS_FORMATS}")

# ============================================
# BINARY DATA (WebView UI)
# ============================================
juce_add_binary_data(SwingSequencer_WebUI
    SOURCES
        Design/index.html
)

# ============================================
# PLUGIN DEFINITION
# ============================================
juce_add_plugin(SwingSequencer
    COMPANY_NAME            "Duke Bliss Studios"
    BUNDLE_ID               "com.DukeBlissStudios.SwingSequencer"
    PLUGIN_MANUFACTURER_CODE Usr1
    PLUGIN_CODE             Swng
    FORMATS                 ${SS_FORMATS}
    PRODUCT_NAME            "SAS ONE"
    IS_SYNTH                TRUE
    IS_MIDI_EFFECT          FALSE
    NEEDS_MIDI_INPUT        TRUE
    NEEDS_MIDI_OUTPUT       TRUE
    NEEDS_WEBVIEW2          ${NEEDS_WEBVIEW2}
    NEEDS_WEB_BROWSER       ${NEEDS_WEB_BROWSER}
    VST3_CATEGORIES         Instrument Synth
)

# ============================================
# SOURCE FILES
# ============================================
target_sources(SwingSequencer
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
)

# ============================================
# JUCE HEADER GENERATION
# ============================================
juce_generate_juce_header(SwingSequencer)

# ============================================
# LINK LIBRARIES
# ============================================
target_link_libraries(SwingSequencer
    PRIVATE
        SwingSequencer_WebUI
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_plugin_client
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ============================================
# COMPILE DEFINITIONS
# ============================================
target_compile_definitions(SwingSequencer
    PUBLIC
        JUCE_WEB_BROWSER=1
        JUCE_VST3_CAN_REPLACE_VST2=0
        _USE_MATH_DEFINES=1
)

if(WIN32)
    target_compile_definitions(SwingSequencer
        PUBLIC
            JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    )
endif()

if(APPLE OR (UNIX AND NOT APPLE))
    target_compile_definitions(SwingSequencer
        PUBLIC
            JUCE_USE_CURL=0
    )
endif()
