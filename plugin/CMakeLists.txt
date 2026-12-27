# The Sitting Room plugin wrapper: what Logic sees (AU, and VST3), the controls and the panel.
# The sound itself lives in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change (Logic finds saved projects'
# plugins by them). Plugin code Sitr is used by no other particledots plugin (checked against every public repo, 2026-12-27).
# PRODUCT_NAME is the file name (SittingRoom.component / .vst3); PLUGIN_NAME is the name Logic shows.

juce_add_plugin(SittingRoom
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.sittingroom
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Sitr
    FORMATS                     AU VST3
    PRODUCT_NAME                "SittingRoom"
    PLUGIN_NAME                 "Sitting Room"
    DESCRIPTION                 "Nine delay chips in a row, one of them fed back to the front (inspired by the Nonlinearcircuits I was Sitting in a Room; not affiliated)"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Delay
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(SittingRoom PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(SittingRoom PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(SittingRoom
    PRIVATE
        sittingroom_engine
        SittingRoomFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
