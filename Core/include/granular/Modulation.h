/**
 * @file Modulation.h
 * @brief The modulation system (after Empyrean's and Noctuary's): sources -- eight LFOs, six phrase envelopes on the
 *        family's shapes, eight macros, the mod wheel, pressure, the last velocity, a slow random and a draw per note,
 *        two strange attractors (Lorenz, Roessler), a bank of four coupled Kuramoto oscillators, a Lenia field read at
 *        four places, an echo state network (the reservoir) the music drives, the beat of the two lowest voices,
 *        Risset's pulse that slows for ever, the real night where the instrument is, the conductor's cascade and root
 *        age, the chord's change, the loudest voice's note and envelope, the drops' flash, and what the instrument hears
 *        of itself (grains, loudness, brightness, distance, centroid, flux, roughness) -- and a matrix of thirty-two
 *        rows, source -> target x depth, each with an optional via source.
 *
 * Depth is a fraction of the target's normalised range (paramToNorm in Params.h), so the same number means the same
 * on a length in seconds and on a share. The sources' settings are parameters (a host automates them); the rows are
 * a short text that travels in presets and the plugin state ("lfo1>bright:0.25;random>density:-0.3*macro1").
 * Every source moves without steps: the square's edges take 7 % of a cycle, random shapes glide.
 * The envelopes run on a phrase clock: they start over when a note arrives into silence, not on every note.
 * @author Rene Weller
 */
#pragma once

#include "granular/Dsp.h"
#include "granular/Params.h"

#include <cstdint>
#include <string>
#include <vector>

namespace granular
{

constexpr int NumLfos = 8;     ///< LFOs
constexpr int NumEnvs = 6;     ///< phrase envelopes
constexpr int NumMacros = 8;   ///< macros

/** @brief Where a modulation comes from. */
enum class ModSourceE : int
{
    OFF = 0,        ///< nothing (an empty row)
    LFO1,           ///< LFO 1, -1 .. 1
    LFO2,           ///< LFO 2
    LFO3,           ///< LFO 3
    LFO4,           ///< LFO 4
    LFO5,           ///< LFO 5
    LFO6,           ///< LFO 6
    LFO7,           ///< LFO 7
    LFO8,           ///< LFO 8
    ENV1,           ///< envelope 1, 0 .. 1 (or -1 .. 1 for the bipolar shapes)
    ENV2,           ///< envelope 2
    ENV3,           ///< envelope 3
    ENV4,           ///< envelope 4
    ENV5,           ///< envelope 5
    ENV6,           ///< envelope 6
    MACRO1,         ///< macro 1, 0 .. 1
    MACRO2,         ///< macro 2
    MACRO3,         ///< macro 3
    MACRO4,         ///< macro 4
    MACRO5,         ///< macro 5
    MACRO6,         ///< macro 6
    MACRO7,         ///< macro 7
    MACRO8,         ///< macro 8
    MOD_WHEEL,      ///< the mod wheel (CC 1), 0 .. 1
    PRESSURE,       ///< channel pressure, 0 .. 1
    VELOCITY,       ///< the last note's velocity, 0 .. 1
    RANDOM,         ///< a slow random curve, -1 .. 1
    RANDOM_NOTE,    ///< one draw per note, -1 .. 1, held until the next note
    LORENZ_X,       ///< the Lorenz attractor, -1 .. 1 (its two lobes)
    LORENZ_Y,       ///< its y
    LORENZ_Z,       ///< its z
    ROSSLER_X,      ///< the Roessler attractor, -1 .. 1 (a slow spiral, a sudden climb)
    ROSSLER_Y,      ///< its y
    ROSSLER_Z,      ///< its z
    KURA1,          ///< the first of four coupled Kuramoto oscillators, -1 .. 1
    KURA2,          ///< the second
    KURA3,          ///< the third
    KURA4,          ///< the fourth
    LENIA1,         ///< the Lenia field read near one corner, 0 .. 1
    LENIA2,         ///< near the second
    LENIA3,         ///< near the third
    LENIA4,         ///< near the fourth
    RESERVOIR1,     ///< the reservoir's first readout, -1 .. 1
    RESERVOIR2,     ///< its second
    RESERVOIR3,     ///< its third
    RESERVOIR4,     ///< its fourth
    BEAT,           ///< an oscillator at the rate the two lowest voices' interval beats (still when in tune), -1 .. 1
    RISSET,         ///< Risset's pulse (the rhythm that slows for ever), 0 .. 1
    NIGHT,          ///< the real night where the instrument is: 0 while the sun is up .. 1 in astronomical night
    CASCADE,        ///< the conductor's excitation (a Hawkes process), 0 .. 1
    ROOT_AGE,       ///< how long the conductor's root has stood, 0 at a change .. 1 after ten minutes
    CHORD,          ///< the chord's change: 1 when it changes, fading over Chord Fade
    NOTE,           ///< the loudest voice's note, 0 (C1) .. 1 (C8)
    VOICE_ENV,      ///< the loudest voice's envelope, 0 .. 1
    DROP,           ///< a drop's flash: 1 as it falls, fading over a second
    GRAINS,         ///< births a second, 0 (one) .. 1 (100,000), log
    LOUDNESS,       ///< the level heard, 0 at -70 dBFS .. 1 at -10
    HEARD_BRIGHT,   ///< the brightness heard (the share above 2 kHz), 0 .. 1
    DISTANCE,       ///< how far the grains heard stand: the far plane's share of their power, 0 .. 1
    CENTROID,       ///< where the energy heard stands, 0 at 20 Hz .. 1 at 20 kHz (log)
    FLUX,           ///< how much the spectrum heard changes, 0 .. 1
    ROUGHNESS,      ///< how rough the chord is (Sethares' dissonance of the voices' harmonics), 0 .. 1
    COUNT           ///< the number of sources
};

constexpr int NumModSources = static_cast<int>( ModSourceE::COUNT );   ///< entries of ModSourceNames
extern const char *const ModSourceNames[NumModSources];               ///< "Off", "LFO 1", ... for menus
extern const char *const ModSourceTokens[NumModSources];              ///< "off", "lfo1", ... for the text
constexpr int            NumLfoShapes = 7;                             ///< entries of LfoShapeNames
extern const char *const LfoShapeNames[NumLfoShapes];   ///< Sine, Triangle, Saw Up, Saw Down, Square, Random, Steps
constexpr int            NumEnvShapes = 8;              ///< entries of EnvShapeNames
extern const char *const EnvShapeNames[NumEnvShapes];   ///< the family's phrase shapes: Swell, Pulse, Bloom, ...
constexpr int            NumRissetWays = 2;             ///< entries of RissetWayNames
extern const char *const RissetWayNames[NumRissetWays];   ///< "Slower", "Quicker"
constexpr int            ModRows = 32;                    ///< rows of the matrix
constexpr int            NumSyncDivs = 19;                ///< entries of SyncDivNames and SyncBeats (Noctuary's)
extern const char *const SyncDivNames[NumSyncDivs];       ///< "Free", "64 bars", ... "1/32"
extern const double      SyncBeats[NumSyncDivs];          ///< beats a cycle of each takes, 0 for Free
constexpr int            NumLfoModes = 2;                 ///< entries of LfoModeNames
extern const char *const LfoModeNames[NumLfoModes];       ///< "Global", "Retrigger"
constexpr int            NumClockSources = 2;             ///< entries of ClockSourceNames
extern const char *const ClockSourceNames[NumClockSources];   ///< "Internal", "Host"

/** @brief One row of the matrix. */
struct ModRow
{
    ModSourceE m_source = ModSourceE::OFF;   ///< where from
    int        m_target = -1;                ///< the ParamIdE it moves, -1 none
    float      m_depth = 0.0f;               ///< -1 .. 1 of the target's normalised range
    ModSourceE m_via = ModSourceE::OFF;      ///< a second source that scales it (0 .. 1), OFF: none
};

/**
 * @brief Whether a source swings 0 .. 1 (else -1 .. 1).
 * @param[in] s  the source
 * @return true for a unipolar source
 */
bool isUnipolarSource( ModSourceE s );
/**
 * @brief Whether a parameter can be a target (a continuous one that is not a corpus setting).
 * @param[in] id  the parameter
 * @return true when the matrix may move it
 */
bool isModTarget( ParamIdE id );
/**
 * @brief The rows as text.
 * @param[in] rows  the rows
 * @param[in] n     how many
 * @return "lfo1>bright:0.25;random>density:-0.3*macro1" (empty rows left out)
 */
std::string modRowsToText( const ModRow *rows, int n );
/**
 * @brief Rows from text; the rest are emptied.
 * @param[in]  text  as modRowsToText writes it
 * @param[out] rows  receives the rows
 * @param[in]  n     how many there are
 * @return how many rows were read
 */
int modRowsFromText( const std::string &text, ModRow *rows, int n );

/** @brief What the sources read from the instrument each block. */
struct ModInputs
{
    int   m_lfoShape[NumLfos] = { 0, 1, 5, 6, 0, 1, 5, 6 };   ///< each LFO's shape
    float m_lfoRate[NumLfos] = {
        0.05f, 0.08f, 0.13f, 0.21f, 0.034f, 0.055f, 0.089f, 0.144f
    };                                                                      ///< each LFO's rate, Hz
    int   m_envShape[NumEnvs] = { 2, 0, 1, 3, 4, 5 };                       ///< each envelope's shape
    float m_envRate[NumEnvs] = { 0.25f, 0.1f, 0.2f, 0.15f, 0.1f, 0.05f };   ///< each envelope's speed (1: as written)
    float  m_lfoPhase[NumLfos] = {};                               ///< each LFO's phase offset, 0 .. 1 (plan I)
    float  m_lfoDepth[NumLfos] = { 1, 1, 1, 1, 1, 1, 1, 1 };         ///< each LFO's depth
    double m_lfoBeats[NumLfos] = {};                               ///< each LFO's cycle in beats, 0: its rate
    bool   m_lfoRetrigger[NumLfos] = {};                           ///< each LFO starts over with every note
    float  m_envDepth[NumEnvs] = { 1, 1, 1, 1, 1, 1 };              ///< each envelope's depth
    double m_envBeats[NumEnvs] = {};                               ///< each envelope's cycle in beats, 0: its speed
    double m_beats = 0.0;                                          ///< the clock: beats since it began
    float  m_bpm = 90.0f;                                          ///< its tempo
    bool   m_noteStart = false;                                    ///< a note began (the Retrigger LFOs start over)
    float m_macro[NumMacros] = {};                                          ///< the macros
    float m_wheel = 0.0f;                                                   ///< the mod wheel
    float m_pressure = 0.0f;                                                ///< channel pressure
    float m_velocity = 0.0f;                                                ///< the last note's velocity
    float m_randomNote = 0.0f;                                              ///< the last note's draw, -1 .. 1
    bool  m_phraseStart = false;    ///< a note arrived into silence: the envelopes start over
    float m_chaosPeriod = 120.0f;   ///< seconds: about a Lorenz lobe change, a Roessler turn
    float m_coupling = 0.3f;        ///< the Kuramoto bank's coupling, 0 free .. 1 in step
    float m_leniaRate = 4.0f;       ///< Lenia fields a second
    float m_leniaGrowth = 0.15f;    ///< Lenia's growth centre (mu)
    float m_resChaos = 0.95f;       ///< the reservoir's spectral radius
    float m_resMemory = 4.0f;       ///< its memory, seconds (the leak's time)
    float m_resInput = 0.7f;        ///< how hard the music drives it
    float m_rissetRate = 1.5f;      ///< Risset's middle pulse, Hz
    float m_rissetTime = 40.0f;     ///< seconds an octave of tempo takes
    bool  m_rissetQuicker = false;   ///< the pulse quickens for ever instead
    float m_night = 0.0f;            ///< the night where the instrument is, 0 .. 1 (Sun.h)
    float m_beatHz = 0.0f;           ///< the rate the two lowest voices' interval beats at
    float m_excitation = 0.0f;      ///< the conductor's Hawkes excitation
    float m_rootAge = 0.0f;         ///< seconds the conductor's root has stood
    bool  m_chordChanged = false;   ///< the chord changed in this block
    float m_chordFade = 8.0f;       ///< seconds the chord source fades over
    float m_note = 0.5f;            ///< the loudest voice's note, 0 .. 1
    float m_voiceEnv = 0.0f;        ///< the loudest voice's envelope, 0 .. 1
    bool  m_drop = false;           ///< a drop fell in this block
    float m_births = 0.0f;          ///< births a second
    float m_heardDb = -120.0f;      ///< the level heard, dBFS
    float m_heardBright = 0.0f;     ///< the share above 2 kHz heard, 0 .. 1
    float m_heardFar = 0.5f;        ///< the far plane's share of the grains' power, 0 .. 1
    float m_heardCentroid = 0.0f;   ///< the energy's centre heard, 0 .. 1
    float m_heardFlux = 0.0f;       ///< the change heard, 0 .. 1
    float m_roughness = 0.0f;       ///< the chord's roughness, 0 .. 1
};

/** @brief The sources (see the file comment). */
class Modulators
{
public:
    /**
     * @brief Starts every source afresh.
     * @param[in] seed  the dice
     */
    void reset( std::uint64_t seed );
    /**
     * @brief Moves every source by a block.
     * @param[in] dt  seconds
     * @param[in] in  what they read
     */
    void advance( float dt, const ModInputs &in );
    /**
     * @brief A source's value.
     * @param[in] s  the source
     * @return -1 .. 1 or 0 .. 1 (isUnipolarSource)
     */
    float value( ModSourceE s ) const
    {
        const int i = static_cast<int>( s );
        return i > 0 && i < NumModSources ? m_values[i] : 0.0f;
    }

private:
    /**
     * @brief One LFO's value.
     * @param[in] i      the LFO
     * @param[in] shape  its shape
     * @param[in] phase  where in its cycle, 0 .. 1 (its phase with its offset)
     * @return -1 .. 1
     */
    float lfo( int i, int shape, double phase ) const;
    /**
     * @brief One block of the Lenia field (Noctuary's: rows stepped at the rate, a dead or full field seeded again).
     * @param[in] dt    seconds
     * @param[in] rate  fields a second
     * @param[in] mu    growth centre
     */
    void stepLenia( float dt, float rate, float mu );
    /** @brief A few soft blobs on an empty torus, from the field's own dice. */
    void seedLenia();
    /**
     * @brief One block of the reservoir: every neuron leaks towards tanh of its coupled sum and its inputs.
     * @param[in] dt  seconds
     * @param[in] in  its settings
     */
    void stepReservoir( float dt, const ModInputs &in );
    /**
     * @brief One block of Risset's pulse.
     * @param[in] dt  seconds
     * @param[in] in  its settings
     */
    void stepRisset( float dt, const ModInputs &in );

    double m_phase[NumLfos] = {};              ///< each LFO's phase, 0 .. 1
    float  m_walk[NumLfos] = {};               ///< each LFO's random walk (the Random shape)
    float  m_walkSmooth[NumLfos] = {};         ///< and smoothed
    float  m_stepFrom[NumLfos] = {};           ///< each LFO's Steps: the value it glides from
    float  m_stepTo[NumLfos] = {};             ///< and to
    float  m_slow = 0.0f;                      ///< the Random source's walk
    float  m_slowSmooth = 0.0f;                ///< and smoothed
    double m_envTime = 0.0;                    ///< seconds since the phrase began
    double m_lorenz[3] = { 0.1, 0.0, 20.0 };   ///< the Lorenz state
    double m_rossler[3] = { 1.0, 0.0, 0.0 };   ///< the Roessler state
    double m_kura[4] = { 0.0, 1.5, 3.0, 4.5 }; ///< the Kuramoto phases
    float  m_chord = 0.0f;                     ///< the chord source
    float  m_drop = 0.0f;                      ///< the drops' flash
    float  m_heardDb = -70.0f;                 ///< the level heard, smoothed
    float  m_heardBright = 0.0f;               ///< the brightness heard, smoothed
    float  m_heard[4] = {};                    ///< distance, centroid, flux, roughness heard, each followed
    float  m_beatHz = 0.0f;                    ///< the beat rate, followed over two seconds
    float  m_beatPhase = 0.0f;                 ///< the Beat oscillator's phase, radians
    Rng    m_rng;                              ///< the dice
    float  m_values[NumModSources] = {};   ///< every source's value

    static constexpr int LeniaSize = 32;                            ///< the Lenia torus' side, cells
    static constexpr int LeniaRadius = 5;                           ///< its ring kernel's radius, cells
    float                m_lenia[LeniaSize * LeniaSize] = {};       ///< the field
    float                m_leniaNext[LeniaSize * LeniaSize] = {};   ///< the next field, built a few rows a block
    float m_leniaKernel[( 2 * LeniaRadius + 1 ) * ( 2 * LeniaRadius + 1 )] = {};   ///< the normalised ring kernel
    int   m_leniaRow = 0;                                                          ///< the next row to step
    float m_leniaRowAcc = 0.0f;    ///< rows owed, carried between blocks
    float m_leniaTarget[4] = {};   ///< the four readings' new means
    float m_leniaOut[4] = {};      ///< the four readings, glided
    Rng   m_leniaRng;              ///< the field's own dice (seeding)

    static constexpr int ResN = 256;             ///< the reservoir's neurons (Empyrean's has 2,048 on the GPU)
    static constexpr int ResInputs = 8;          ///< what it is fed
    std::vector<float>   m_resW;                 ///< the coupling, N x N, uniform in +-sqrt(3/N) (on the heap: 256 kB)
    std::vector<float>   m_resIn;                ///< the inputs' weights, N x ResInputs
    std::vector<float>   m_resOut;               ///< the readouts' weights, 4 x N
    float                m_resBias[ResN] = {};   ///< each neuron's bias
    float                m_resX[2][ResN] = {};   ///< the state, two buffers
    int                  m_resCur = 0;           ///< which buffer holds the state
    float                m_resMean[ResInputs] = {};   ///< the inputs' running means
    float                m_resVar[ResInputs] = {};    ///< and variances
    bool                 m_resStarted = false;        ///< the running statistics have their first values

    double m_rissetPhase = 0.0;   ///< the slowest layer's phase, 0 .. 2^5
    float  m_rissetU = 0.0f;      ///< where in the octave the layers stand, 0 .. 1
};

}   // namespace granular
