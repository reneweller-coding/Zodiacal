/**
 * @file PluginProcessor.h
 * @brief The plugin: the engine behind the host's parameters, the factory bank as the host's programs, MIDI in, and
 *        the state (every parameter and the program chosen); the preset map, its routes and the journeys
 *        (12.11.2026), walked ten times a second on the message thread: a step sets the parameters and the matrix of
 *        the sound it goes to and lets the engine glide there (Engine::beginGlide).
 * @author Rene Weller
 */
#pragma once

#include "Jam.h"
#include "granular/Engine.h"
#include "granular/Journey.h"
#include "granular/PresetMap.h"
#include "granular/Route.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

/** @brief The processor. */
class ZodiacalProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    /** @brief The map's cursor and how it plays. */
    struct MapSettings
    {
        bool  m_on = false;      ///< the cursor plays (the blend of the presets round it)
        float m_x = 0.5f;        ///< across, 0 .. 1
        float m_y = 0.5f;        ///< up, 0 .. 1
        float m_radius = 0.6f;   ///< the blend's width in the spacing of the presets there
        float m_glide = 3.0f;    ///< seconds the sound takes to follow the cursor
    };

    ZodiacalProcessor();
    ~ZodiacalProcessor() override;

    /**
     * @brief Opens the engine at the host's rate (real time unless the host renders offline).
     * @param[in] sampleRate       the rate
     * @param[in] samplesPerBlock  the largest block
     */
    void prepareToPlay( double sampleRate, int samplesPerBlock ) override;
    /** @brief Closes the engine. */
    void releaseResources() override;
    /**
     * @brief Stereo out, no input.
     * @param[in] layouts  the layout asked for
     * @return true for stereo out and no input
     */
    bool isBusesLayoutSupported( const BusesLayout &layouts ) const override;
    /**
     * @brief Passes the parameters and the notes to the engine and takes its samples.
     * @param[in,out] buffer  the output
     * @param[in,out] midi    the notes
     */
    void processBlock( juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi ) override;
    using juce::AudioProcessor::processBlock;

    /** @return the editor */
    juce::AudioProcessorEditor *createEditor() override;
    /** @return true */
    bool hasEditor() const override { return true; }
    /** @return the name */
    const juce::String getName() const override { return "Zodiacal"; }
    /** @return true: notes in */
    bool acceptsMidi() const override { return true; }
    /** @return false */
    bool producesMidi() const override { return false; }
    /** @return false */
    bool isMidiEffect() const override { return false; }
    /** @return the hall's tail */
    double getTailLengthSeconds() const override { return 30.0; }
    /** @return the factory presets */
    int getNumPrograms() override;
    /** @return the program chosen */
    int getCurrentProgram() override { return m_program; }
    /**
     * @brief Chooses a factory preset.
     * @param[in] index  the preset
     */
    void setCurrentProgram( int index ) override;
    /**
     * @brief A preset's name.
     * @param[in] index  the preset
     * @return its name
     */
    const juce::String getProgramName( int index ) override;
    /**
     * @brief Renaming is not supported.
     * @param[in] index  ignored
     * @param[in] name   ignored
     */
    void changeProgramName( int index, const juce::String &name ) override
    {
        juce::ignoreUnused( index, name );
    }
    /**
     * @brief Writes every parameter and the program.
     * @param[out] dest  receives the state
     */
    void getStateInformation( juce::MemoryBlock &dest ) override;
    /**
     * @brief Reads them back.
     * @param[in] data  the state
     * @param[in] size  its size
     */
    void setStateInformation( const void *data, int size ) override;

    /** @return the engine (the editor's pictures read it) */
    granular::Engine &engine() { return m_engine; }
    /** @return the host's parameters */
    juce::AudioProcessorValueTreeState &state() { return m_state; }
    /**
     * @brief A parameter's id as the host knows it.
     * @param[in] id  the parameter
     * @return its key
     */
    static juce::String paramId( granular::ParamIdE id );
    /** @return why the engine did not open, empty when it did */
    std::string engineError() const;
    /**
     * @brief Sets the modulation matrix (the editor's Matrix page, a preset).
     * @param[in] text  the rows as text
     */
    void setModText( const juce::String &text );
    /** @return the matrix as text */
    juce::String modText() const { return m_engine.modText(); }
    /**
     * @brief One row of the matrix (04.12.2026, for the dock, the inspector and the knobs' arcs, as Empyrean's): read
     *        from its text at most every 50 ms (the knobs ask often).
     * @param[in] i  0 .. ModRows-1
     * @return the row (an empty one out of range)
     */
    granular::ModRow modRow( int i ) const;
    /**
     * @brief Sets one row of the matrix, the others kept (an empty row closes the gap: the rows are kept in order).
     * @param[in] i  0 .. ModRows-1
     * @param[in] r  the row
     */
    void setModRow( int i, const granular::ModRow &r );
    /** @return the panel's keyboard (its notes join the host's) */
    juce::MidiKeyboardState &keys() { return m_keys; }

    /**
     * @brief Glides into a factory preset (a journey's step, the map's click on a point).
     * @param[in] index    the preset
     * @param[in] seconds  the glide
     * @param[in] keepKey  a journey's step after its first: the key it plays in by journeyKey (PLAN_MOTION M10)
     */
    void glideToPreset( int index, double seconds, bool keepKey = false );
    /**
     * @brief Morph A - B (plan I phase 6, Empyrean's): a slot takes the sound as the knobs and the matrix hold it now.
     * @param[in] slot  0 (A) or 1 (B)
     */
    void setSlotFromSound( int slot );
    /**
     * @brief A slot takes a factory preset.
     * @param[in] slot   0 or 1
     * @param[in] index  the preset
     */
    void setSlotFromPreset( int slot, int index );
    /**
     * @brief What a slot holds, in words.
     * @param[in] slot  0 or 1
     * @return its name, "empty" when it holds nothing
     */
    juce::String slotName( int slot ) const
    {
        return m_slotNames[slot & 1].isEmpty() ? juce::String( "empty" ) : m_slotNames[slot & 1];
    }
    /** @return the map's cursor and settings */
    const MapSettings &map() const { return m_map; }
    /**
     * @brief Switches the map's cursor on (its blend plays) or off.
     * @param[in] on  on
     */
    void setMapOn( bool on );
    /**
     * @brief Moves the map's cursor (the sound follows while the map is on).
     * @param[in] x  across, 0 .. 1
     * @param[in] y  up, 0 .. 1
     */
    void setMapCursor( float x, float y );
    /**
     * @brief The blend's width.
     * @param[in] radius  in the spacing of the presets there, 0.1 .. 4
     */
    void setMapRadius( float radius );
    /**
     * @brief How fast the sound follows the cursor.
     * @param[in] seconds  the glide, 0.2 .. 30
     */
    void setMapGlide( float seconds );
    /** @return the presets round the cursor at the last blend, with their weights */
    const granular::MapNeighbours &mapAround() const { return m_around; }
    /** @return the route (the panel draws it) */
    const granular::Route &route() const { return m_route; }
    /**
     * @brief Walks a built-in route from where the cursor is; the map switches on.
     * @param[in] index  0 .. numRoutePresets() - 1
     * @param[in] loop   start over after the last point
     */
    void startRoute( int index, bool loop );
    /** @brief Stops the walk; the cursor stays. */
    void stopRoute();
    /**
     * @brief The route's pace.
     * @param[in] speed  1 as written, 0.1 .. 10
     */
    void setRouteSpeed( float speed ) { m_routeSpeed = std::clamp( speed, 0.1f, 10.0f ); }
    /** @return the route's pace */
    float routeSpeed() const { return m_routeSpeed; }
    /** @return the built-in route walked, -1 none */
    int routeIndex() const { return m_routeIndex; }
    /**
     * @brief Plays a built-in journey from its first step (or @p step); the map switches off.
     * @param[in] index  0 .. numBuiltinJourneys() - 1
     * @param[in] step   the step to begin with (04.12.2026: a click in the journey's timeline goes there)
     */
    void startJourney( int index, int step = 0 );
    /** @brief Stops the journey; the sound stays where it is. */
    void stopJourney();
    /** @return the journey's player (its step, what is left of it) */
    const granular::JourneyPlayer &journey() const { return m_journey; }
    /** @return the built-in journey played, -1 none */
    int journeyIndex() const { return m_journeyIndex; }
    /**
     * @brief The presets the player never wants again (21.11.2026, the browser's ring; Empyrean ffdf8a8): the arrows
     *        (stepPreset) and every journey pass them by; the map, the menu and the browser still reach them.
     * @param[in] names  their names, as the bank spells them
     */
    void setNeverAgain( const juce::StringArray &names );
    /**
     * @brief The preset @p dir steps from the one chosen, passing the "never again" ones by (all of them marked: as
     *        before, the next in the bank).
     * @param[in] dir  +1 the next, -1 the previous
     * @return the preset's index
     */
    int stepPreset( int dir );

    /** @brief The bank's key in the settings (the browser's favourites, "never again", the recent ones). */
    static constexpr const char *BankKey = "presets";
    /** @brief The settings' and the family jam's name. */
    static constexpr const char *App = "Zodiacal";
    /**
     * @brief The family jam (21.11.2026, Jam.h, as Noctuary and Empyrean): Off, Lead or Follow, kept in the settings.
     * @param[in] r  the part
     */
    void setJamRole( frame::Settings::JamRoleE r );
    /**
     * @brief "Hear leader" (plan E3): a follower's conductors weigh the leader's notes too; kept in the settings.
     * @param[in] on  true to hear them
     */
    void setJamHear( bool on );
    /** @brief The family jam's line for the panel. @return who leads, who follows, what is heard */
    juce::String jamStatus() const { return m_jam.status(); }

    /**
     * @brief The output's peaks since the last look, per side (the mixer's meter); they reset as they are read.
     * @param[out] left   receives the left side's
     * @param[out] right  receives the right side's
     */
    void takePeaks( float &left, float &right )
    {
        left = m_peak[0].exchange( 0.0f, std::memory_order_relaxed );
        right = m_peak[1].exchange( 0.0f, std::memory_order_relaxed );
    }

    /**
     * @name The layers' mixer (18.12.2026, as in Noctuary 1296098)
     * Mute and Solo for the parts of the sound (granular::LayerE: the conductor, Brain 2, the played keys, the figures,
     * the drops, the bed, the floor, the sky), a listening aid (granular::Engine::setLayerMix). They live here, in
     * the processor, so they outlast the editor being closed and opened again, and go into the engine every block.
     * They are not parameters: no preset, project, undo step or automation lane holds them, and no dice throw them --
     * like a desk's solo button they are for listening now.
     * @{ */
    /**
     * @brief Mutes or unmutes a layer. Any thread.
     * @param[in] layer  a granular::LayerE (others are ignored)
     * @param[in] on     true: silent
     */
    void setLayerMute( int layer, bool on );
    /**
     * @brief Solos a layer or lets it go. Any thread.
     * @param[in] layer  a granular::LayerE (others are ignored)
     * @param[in] on     true: while any layer is soloed, the ones that are not fall silent
     */
    void setLayerSolo( int layer, bool on );
    /** @brief Whether a layer is muted. Any thread. @param[in] layer a granular::LayerE @return true when muted */
    bool layerMuted( int layer ) const
    {
        return layer >= 0 && layer < 32 && ( ( m_layerMute.load( std::memory_order_relaxed ) >> layer ) & 1u ) != 0u;
    }
    /** @brief Whether a layer is soloed. Any thread. @param[in] layer a granular::LayerE @return true when soloed */
    bool layerSoloed( int layer ) const
    {
        return layer >= 0 && layer < 32 && ( ( m_layerSolo.load( std::memory_order_relaxed ) >> layer ) & 1u ) != 0u;
    }
    /** @} */

    /**
     * @name The player's own presets (18.12.2026, as in Empyrean)
     * The whole sound -- every parameter in the state's XML and the matrix -- as a file "<name>.zodiacal" in
     * Documents/Zodiacal/Presets (or wherever the player saves one). Loaded, it sets what a factory preset sets (the
     * listener's own knobs, granular::keptByPresets, stay) and shows as "Yours: <name>", its file's name.
     * @{ */
    /** @brief One of the player's presets in the folder. */
    struct UserPreset
    {
        juce::String m_name;   ///< its name (its file's, without the extension)
        juce::File   m_file;   ///< its file
    };
    /** @brief The extension of a preset file. */
    static constexpr const char *PresetExtension = ".zodiacal";
    /** @brief Where the player's presets live: Documents/Zodiacal/Presets. @return the folder */
    static juce::File presetFolder();
    /** @brief The player's presets as last read from the folder, by name. @return them */
    const std::vector<UserPreset> &userPresets() const { return m_userPresets; }
    /**
     * @brief Reads the folder again.
     * @return true when the list changed
     */
    bool refreshUserPresets();
    /**
     * @brief Saves the sound now (every parameter and the matrix) as a preset file; it becomes the preset playing.
     * @param[in]  file  where (".zodiacal" is added when it has no extension)
     * @param[out] why   receives the reason when it cannot
     * @return true when written
     */
    bool saveUserPreset( const juce::File &file, juce::String &why );
    /**
     * @brief Plays a preset file: its parameters but the listener's (keptByPresets; one it does not name at its
     *        default) and its matrix, as a factory preset's are set; Morph A - B lets go, no guests.
     * @param[in]  file  the file
     * @param[out] why   receives the reason when it cannot
     * @return true when it plays
     */
    bool loadUserPreset( const juce::File &file, juce::String &why );
    /** @return the player's preset playing (its name), empty while a factory preset or a blend plays */
    juce::String currentUserPreset() const { return m_userPreset; }
    /** @return the file of the player's preset playing (none while a factory preset plays) */
    juce::File currentUserFile() const { return m_userFile; }
    /** @} */

    /**
     * @name The player's own recordings (25.12.2026)
     * Sound files, or folders of them, in the palette's place (granular::Engine::setRecordings). They belong to the
     * sound as the palette does: the project's state and a preset the player saves name them, and another preset brings
     * its own palette again -- unless they are kept for every preset, which the project remembers too.
     * @{ */
    /**
     * @brief Plays recordings.
     * @param[in] paths  files and folders; none: the palette
     * @param[in] again  read them again even if they are the ones playing
     */
    void setRecordings( const juce::StringArray &paths, bool again = false );
    /** @return the recordings asked for, none while the palette plays */
    juce::StringArray recordings() const;
    /** @brief Whether another preset leaves them playing. @param[in] on true: they stay */
    void setKeepRecordings( bool on ) { m_keepRecordings.store( on ); }
    /** @return whether another preset leaves them playing */
    bool keepRecordings() const { return m_keepRecordings.load(); }
    /** @} */

private:
    /** @brief Another preset plays: the palette again, unless the recordings are kept. */
    void leaveRecordings()
    {
        if ( !m_keepRecordings.load() ) setRecordings( {} );
    }
    /** @return the host's parameters, from the table, each under its key and granular::hostName() */
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    /** @brief The walk, the map's blend and the journey, ten times a second. */
    void timerCallback() override;
    /**
     * @brief Sets a sound's parameters and matrix and lets the engine glide there.
     * @param[in] s        the sound
     * @param[in] seconds  the glide
     */
    void applySound( const granular::MorphState &s, double seconds );
    /**
     * @brief Hands the engine the cast's pool for a preset (27.11.2026, PLAN_MOTION M8): in a journey its other steps,
     *        the nearest first; else the preset's 3rd, 8th and 16th neighbour on the map; none for -1. Presets marked
     *        "never again" are left out.
     * @param[in] home     the factory preset that plays, -1 none (a user preset)
     * @param[in] journey  it is a journey's step
     */
    void updateCast( int home, bool journey );

    juce::AudioProcessorValueTreeState                       m_state;    ///< the host's parameters
    mutable std::array<granular::ModRow, granular::ModRows>  m_rowsSeen{};   ///< modRow(): the matrix as last read
    mutable double                                           m_rowsAt = -1.0e9;   ///< modRow(): when it was read (ms)
    granular::Engine                                         m_engine;   ///< the instrument
    std::array<std::atomic<float> *, granular::NumParams>   m_raw{};    ///< the parameters' plain values
    int                                                      m_program = 0;   ///< the preset chosen
    mutable std::mutex                                       m_errorLock;     ///< guards m_error
    std::string                                              m_error;         ///< why the engine did not open
    juce::MidiKeyboardState                                  m_keys;          ///< the panel's keyboard
    MapSettings                                              m_map;           ///< the map's cursor
    bool                    m_mapMoved = false;                               ///< the cursor moved since the last blend
    double                  m_lastBlend = 0.0;                                ///< when the last blend went out (ms)
    granular::MapBlender    m_blender;                                        ///< the presets as sounds
    granular::MapNeighbours m_around;                                         ///< the last blend's neighbours
    granular::Route         m_route;                                          ///< the route walked
    juce::String            m_slotNames[2];                                   ///< Morph A - B's slots, in words
    granular::ParamValues   m_slotValues[2];                                  ///< their parameters (for the state)
    std::string             m_slotMods[2];                                    ///< their matrices
    bool                    m_slotHeld[2] = {};                               ///< a slot holds a sound
    /** @brief A preset or the map takes the sound: Morph A - B lets go (as Empyrean's). */
    void morphOff();
    float                   m_routeSpeed = 1.0f;                              ///< its pace
    int                     m_routeIndex = -1;                                ///< the built-in route, -1 none
    granular::JourneyPlayer m_journey;                                        ///< the journey played
    int                     m_journeyIndex = -1;                              ///< the built-in journey, -1 none
    std::vector<std::string> m_journeySteps;   ///< its steps' presets (the cast's pool)
    int                      m_journeyHops = 0;   ///< steps it has played since it started (the first keeps its key)
    std::vector<bool>       m_never;   ///< per factory preset: never again (setNeverAgain)
    double                  m_lastTick = 0.0;                                 ///< the timer's last tick (ms)
    frame::JamBus           m_jam{ App };            ///< the family jam's bus (Jam.h)
    int                     m_jamPostedRoot = -1;    ///< audio thread, leading: the root posted last
    int                     m_jamPostedScale = -1;   ///< audio thread, leading: the scale posted last
    /** @var std::atomic\<unsigned\> m_layerMute
     *  @brief The layers' mixer: the muted layers as bits (setLayerMute); m_layerSolo the soloed ones. */
    std::atomic<unsigned>   m_layerMute{ 0u }, m_layerSolo{ 0u };   ///< m_layerSolo: the soloed layers as bits
    std::array<std::atomic<float>, 2> m_peak{};   ///< the output's peaks since the last look (takePeaks)
    std::atomic<bool>       m_keepRecordings{ false };   ///< the player's recordings stay when the preset changes
    std::vector<UserPreset> m_userPresets;   ///< the player's presets in the folder (refreshUserPresets)
    juce::String            m_userPreset;    ///< the player's preset playing, empty none
    juce::File              m_userFile;      ///< its file

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR( ZodiacalProcessor )
};
