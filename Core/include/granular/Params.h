/**
 * @file Params.h
 * @brief Every parameter of the instrument: its id, key, name, group, range, default and unit, in one table that the
 *        engine, the plugin, the presets and the render tool all read.
 *
 * A value is always the plain value (seconds, grains per second, semitones), never a normalised one; the plugin
 * normalises with min, max and skew as JUCE's NormalisableRange does. Keys are what presets store: a key once
 * published never changes its meaning.
 * @author Rene Weller
 */
#pragma once

#include <cstdint>

namespace granular
{

/** @brief The parameters, in the order of the table (paramDesc). */
enum class ParamIdE : int
{
    // Corpus: which clips are cut into grains
    PALETTE,         ///< the palette: which categories of Noctuary's library form the corpus (PaletteNames)
    PALETTE_CLIPS,   ///< how many clips of the palette are loaded
    PALETTE_SEED,    ///< which clips of the palette are drawn

    // Grains: what one grain is
    DENSITY,         ///< grains per second of one voice
    LENGTH,          ///< seconds a grain lasts
    LENGTH_JITTER,   ///< how much the length varies, 0 .. 1
    SHAPE,           ///< the window's lean: -1 struck (fast rise), 0 even, 1 swelling
    FLAT,            ///< the window's plateau, 0 a Hann bell .. 1 almost square
    REVERSE,         ///< the share of grains played backwards

    // Selection: which grain of the corpus is chosen
    COHERENCE,   ///< 0 every grain chosen anew from the whole corpus (mosaic) .. 1 grains follow on in one clip (scan)
    SCAN,        ///< how fast a coherent voice moves through its clip, times real time (0 frozen, negative backwards)
    SPRAY,       ///< seconds of jitter round the place a coherent grain is read from
    HARMONY,     ///< how much a grain must fit the harmony to be chosen
    CHORD,       ///< 0 a voice's grains fit its own note .. 1 they fit the whole chord sounding
    SHIFT,       ///< semitones a grain may be transposed to fit (0: only grains that fit as they are)
    REGISTER,    ///< 0 grains keep their octave .. 1 they are moved to the voice's octave
    BRIGHT,      ///< the brightness wanted, 0 dark .. 1 bright
    NOISE,       ///< the noisiness wanted, 0 tonal .. 1 noise
    FOCUS,       ///< how much brightness and noisiness count in the choice
    VARIETY,     ///< 0 always the best grain .. 1 almost any grain (the choice's temperature)
    DETUNE,      ///< cents of random detuning per grain
    OCTAVES,     ///< the share of grains an octave above or below

    // Motion: how the grains of a voice move together
    SWARM,          ///< how far the voice's place, brightness and pitch wander, together for all its grains
    SWARM_RATE,     ///< how fast they wander, Hz
    WIDTH,          ///< how wide a voice's grains are spread across the stereo field
    SOURCE_WIDTH,   ///< how much of a clip's own stereo a grain keeps
    BURST,          ///< grains that call grains: births cluster in bursts (a Hawkes process)
    PULSE,          ///< 0 births at random (Poisson) .. 1 at an even pulse

    // Drops: single grains that are heard as events
    DROPS,         ///< drops per minute
    DROP_LENGTH,   ///< seconds a drop lasts
    DROP_LEVEL,    ///< the drops' level against the voices
    DROP_HEIGHT,   ///< semitones above the chord's root the drops sound around

    // Voice: a note's envelope
    ATTACK,     ///< seconds a voice takes to swell in
    RELEASE,    ///< seconds it takes to fade
    VELOCITY,   ///< how much the velocity changes the level

    // Conductor: Noctuary's ClusterBrain plays by itself
    AUTO,         ///< the conductor plays
    AUTO_MODE,    ///< Free or Chords
    AUTO_NOTES,   ///< notes it keeps sounding
    AUTO_RATE,    ///< seconds between its decisions
    AUTO_LOW,     ///< the lowest note it chooses
    AUTO_HIGH,    ///< the highest
    CONSONANCE,   ///< 0 anything goes .. 1 strictly consonant
    WANDER,       ///< how often the root moves

    // Tuning
    SCALE,   ///< the scale (ScaleNames)
    ROOT,    ///< its root

    // Space
    DISTANCE,        ///< how much of every grain stands far (into the hall) rather than near
    HALL_SIZE,       ///< the hall's size
    HALL_DECAY,      ///< seconds to -60 dB
    HALL_DAMP,       ///< the hall's damping of the highs
    HALL_SEND,       ///< how much of the near grains also feed the hall
    ECHO,            ///< the echo's level
    ECHO_TIME,       ///< seconds between echoes
    ECHO_FEEDBACK,   ///< how long the echoes go on
    MASTER,          ///< the output's level, dB

    // Resonance: the grains through resonators on the chord sounding (noise turns tonal and moves with the harmony)
    RESONANCE,   ///< how much of the grains is heard through the resonators
    RING,        ///< how narrow they are, how long they ring

    // Modulators (Modulation.h)
    LFO1_SHAPE,     ///< LFO 1's shape (LfoShapeNames)
    LFO1_RATE,      ///< its rate, Hz
    LFO2_SHAPE,     ///< LFO 2's shape
    LFO2_RATE,      ///< its rate
    LFO3_SHAPE,     ///< LFO 3's shape
    LFO3_RATE,      ///< its rate
    LFO4_SHAPE,     ///< LFO 4's shape
    LFO4_RATE,      ///< its rate
    ENV1_SHAPE,     ///< envelope 1's shape (EnvShapeNames)
    ENV1_RATE,      ///< its speed (1: as the shape is written)
    ENV2_SHAPE,     ///< envelope 2's shape
    ENV2_RATE,      ///< its speed
    MACRO1,         ///< macro 1
    MACRO2,         ///< macro 2
    MACRO3,         ///< macro 3
    MACRO4,         ///< macro 4
    CHAOS_PERIOD,   ///< seconds the attractors and the Kuramoto bank take for a turn
    COUPLING,       ///< how strongly the Kuramoto oscillators pull each other into step
    CHORD_FADE,     ///< seconds the Chord source fades over after a change

    // Floor (12.11.2026): the bass under the music
    FLOOR,           ///< how much of the floor's level FloorMatch sets (0: Ground and Sub at their own levels)
    GROUND,          ///< the ground voice's own level (long grains on the root, in the octave from C2)
    GROUND_LENGTH,   ///< its grains' length
    SUB,             ///< the sub's own level (a sine an octave under the ground)
    SUB_TONE,        ///< the sub's tone: 0 a sine .. 1 a triangle

    // Mix (12.11.2026, after Noctuary's and Empyrean's): the near plane, the far plane, the long loop, the master
    NEAR_MIX,        ///< the near plane's small reverb
    NEAR_DECAY,      ///< its decay
    EARLY,           ///< the early reflections of a room, from the near grains
    FAR_LOWCUT,      ///< under this the far plane stands dry beside the hall (20 Hz: all of it goes into the hall)
    DIFFUSE,         ///< the far plane's diffusion before the hall
    UNMASK,          ///< the hall stepping aside for the near plane, band by band
    LOOP_MIX,        ///< the long loop's level (0 off)
    LOOP_TIME,       ///< its length
    LOOP_FEEDBACK,   ///< how long it goes round
    LOOP_TONE,       ///< its tone (a low pass in the loop)
    LOOP_TO_FAR,     ///< how much of it goes on into the far plane
    BASS_MONO,       ///< under this the master is mono
    STEREO_WIDTH,    ///< the side's level
    IMAGE,           ///< the width per band toward Ultimae's and Polymorph's masters (Image.h)
    BALANCE,         ///< the tonal balance toward them (Balance.h)
    CALM,            ///< how much the grains shun the attacks in the recordings (strikes, clicks, plucks)

    COUNT   ///< the number of parameters
};

constexpr int NumParams = static_cast<int>( ParamIdE::COUNT );   ///< entries of the table

/** @brief What kind of control a parameter is. */
enum class ParamKindE
{
    FLOAT,    ///< a continuous value
    CHOICE,   ///< one of a list of names (the value is the index)
    TOGGLE    ///< off (0) or on (1)
};

/** @brief One parameter's description. */
struct ParamDesc
{
    ParamIdE           m_id;                    ///< its id
    const char        *m_key;                   ///< the key presets and the host store it under
    const char        *m_name;                  ///< as the panel names it
    const char        *m_group;                 ///< the panel's box it is in
    ParamKindE         m_kind;                  ///< float, choice or toggle
    float              m_min;                   ///< the lowest value
    float              m_max;                   ///< the highest value
    float              m_def;                   ///< its default
    float              m_skew;                  ///< JUCE's skew factor (1 linear, below 1 more room for the low end)
    const char        *m_unit;                  ///< the unit shown after the value ("" none)
    const char *const *m_choices = nullptr;     ///< a choice's names
    int                m_numChoices = 0;        ///< how many
    bool               m_integer = false;       ///< a float that only takes whole numbers
};

/**
 * @brief The description of a parameter.
 * @param[in] id  the parameter
 * @return its description
 */
const ParamDesc &paramDesc( ParamIdE id );

/**
 * @brief The parameter stored under a key.
 * @param[in] key  the key ("density", "hall_decay" ...)
 * @return its id, or ParamIdE::COUNT when no parameter has that key
 */
ParamIdE paramByKey( const char *key );

/**
 * @brief A value on the parameter's normalised axis (JUCE's skewed range): what a modulation depth is a fraction of.
 * @param[in] id  the parameter
 * @param[in] v   the plain value
 * @return 0 .. 1
 */
float paramToNorm( ParamIdE id, float v );
/**
 * @brief A plain value from the normalised axis.
 * @param[in] id  the parameter
 * @param[in] n   0 .. 1
 * @return the plain value
 */
float paramFromNorm( ParamIdE id, float n );

/**
 * @brief A value brought into a parameter's range (and rounded, for a choice, a toggle or an integer).
 * @param[in] id  the parameter
 * @param[in] v   the value
 * @return the value it can take
 */
float clampParam( ParamIdE id, float v );

/** @brief The parameter's values, one per id: what the engine plays and what presets hold. */
struct ParamValues
{
    float m_v[NumParams];   ///< the values, by id

    ParamValues();   ///< every parameter at its default
    /**
     * @brief A value.
     * @param[in] id  the parameter
     * @return its value
     */
    float operator[]( ParamIdE id ) const { return m_v[static_cast<int>( id )]; }
    /**
     * @brief A value to change.
     * @param[in] id  the parameter
     * @return a reference to its value
     */
    float &operator[]( ParamIdE id ) { return m_v[static_cast<int>( id )]; }
};

constexpr int NumScaleChoices = 13;   ///< entries of ScaleNames: eleven tables, the user slot and the timbre scale
constexpr int UserScaleIndex = 11;    ///< the Scala slot, the first choice that is not a table (Tuning.cpp checks it)
extern const char *const ScaleNames[NumScaleChoices];   ///< "12-TET", "JI Major (Ptolemy)", ... (as in Noctuary)
extern const char *const RootNames[12];                 ///< "C", "C#", ... "B"

}   // namespace granular
