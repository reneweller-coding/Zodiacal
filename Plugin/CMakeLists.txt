# The instrument as a VST3 and a standalone, on the family's frame (Frame.h, copied unchanged from Empyrean's
# Plugin/, which has it from Totality's). After Empyrean's Plugin/CMakeLists.txt.
juce_add_plugin(Zodiacal
    COMPANY_NAME                "Rene Weller"
    BUNDLE_ID                   "com.reneweller.zodiacal"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    PLUGIN_MANUFACTURER_CODE    Rnwl
    PLUGIN_CODE                 Zodi
    FORMATS                     VST3 Standalone
    VST3_CATEGORIES             Instrument Synth
    VERSION                     ${PROJECT_VERSION}
    PRODUCT_NAME                "Zodiacal"
    ICON_BIG                    "${CMAKE_SOURCE_DIR}/Deploy/zodiacal.png")
# The program's icon is Deploy/zodiacal.ico (Deploy/make_art.py draws each size), laid over JUCE's own.
get_target_property(_zodiacal_code Zodiacal JUCE_GENERATED_SOURCES_DIRECTORY)
configure_file("${CMAKE_SOURCE_DIR}/Deploy/zodiacal.ico" "${_zodiacal_code}/icon.ico" COPYONLY)
target_sources(Zodiacal PRIVATE PluginProcessor.cpp PluginEditor.cpp EditorGuide.cpp GrainView.cpp MapView.cpp CastView.cpp KnobMod.cpp ModDock.cpp OwnSounds.cpp Theme.cpp Frame.cpp Jam.cpp NightDesk.cpp ScoreCues.cpp AudioStart.cpp Tape.cpp Relaunch.cpp)
juce_add_binary_data(ZodiacalData
    HEADER_NAME ZodiacalData.h
    NAMESPACE ZodiacalData
    SOURCES Resources/backdrop.jpg Resources/chapters.txt)
target_compile_definitions(Zodiacal PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    _CRT_SECURE_NO_WARNINGS)
# ASIO in the standalone's audio dialog, as in Empyrean (the SDK beside the repositories, else JUCE's copy).
if(WIN32)
    set(GRANULAR_ASIO_SDK "${CMAKE_SOURCE_DIR}/../_Sources/ASIO-SDK/ASIOSDK/common" CACHE PATH "the ASIO SDK's common folder")
    target_compile_definitions(Zodiacal PUBLIC JUCE_ASIO=1)
    if(EXISTS "${GRANULAR_ASIO_SDK}/iasiodrv.h")
        target_compile_definitions(Zodiacal PUBLIC JUCE_ASIO_USE_EXTERNAL_SDK=1)
        target_include_directories(Zodiacal PRIVATE "${GRANULAR_ASIO_SDK}")
    endif()
endif()
target_link_libraries(Zodiacal
    PRIVATE
        GranularCore
        ZodiacalData
        juce::juce_audio_utils
        juce::juce_osc
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

family_bin(Zodiacal_Standalone)
family_bin(Zodiacal_VST3 VST3)
