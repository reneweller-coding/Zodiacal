/**
 * @file Modulation.h
 * @brief The modulation system (after Empyrean's and Noctuary's): sources -- four LFOs, two phrase envelopes on the
 *        family's shapes, four macros, the mod wheel, pressure, the last velocity, a slow random, two strange
 *        attractors (Lorenz, Roessler), a bank of four coupled Kuramoto oscillators, the conductor's cascade and root
 *        age, the chord's change, and what the instrument hears of itself -- and a matrix of sixteen rows,
 *        source -> target x depth, each with an optional via source.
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

namespace granular
{

/** @brief Where a modulation comes from. */
enum class ModSourceE : int
{
    OFF = 0,     ///< nothing (an empty row)
    LFO1,        ///< LFO 1, -1 .. 1
    LFO2,        ///< LFO 2
    LFO3,        ///< LFO 3
    LFO4,        ///< LFO 4
    ENV1,        ///< envelope 1, 0 .. 1 (or -1 .. 1 for the bipolar shapes)
    ENV2,        ///< envelope 2
    MACRO1,      ///< macro 1, 0 .. 1
    MACRO2,      ///< macro 2
    MACRO3,      ///< macro 3
    MACRO4,      ///< macro 4
    MOD_WHEEL,   ///< the mod wheel (CC 1), 0 .. 1
    PRESSURE,    ///< channel pressure, 0 .. 1
    VELOCITY,    ///< the last note's velocity, 0 .. 1
    RANDOM,      ///< a slow random curve, -1 .. 1
    LORENZ_X,    ///< the Lorenz attractor, -1 .. 1 (its two lobes)
    LORENZ_Y,    ///< its y
    LORENZ_Z,    ///< its z
    ROSSLER_X,   ///< the Roessler attractor, -1 .. 1 (a slow spiral, a sudden climb)
    ROSSLER_Y,   ///< its y
    ROSSLER_Z,   ///< its z
    KURA1,       ///< the first of four coupled Kuramoto oscillators, -1 .. 1
    KURA2,       ///< the second
    KURA3,       ///< the third
    KURA4,       ///< the fourth
    CASCADE,     ///< the conductor's excitation (a Hawkes process), 0 .. 1
    ROOT_AGE,    ///< how long the conductor's root has stood, 0 at a change .. 1 after ten minutes
    CHORD,       ///< the chord's change: 1 when it changes, fading over Chord Fade
    NOTE,        ///< the loudest voice's note, 0 (C1) .. 1 (C8)
    GRAINS,      ///< births a second, 0 (one) .. 1 (100,000), log
    LOUDNESS,    ///< the level heard, 0 at -70 dBFS .. 1 at -10
    HEARD_BRIGHT,   ///< the brightness heard (the share above 2 kHz), 0 .. 1
    COUNT        ///< the number of sources
};

constexpr int NumModSources = static_cast<int>( ModSourceE::COUNT );   ///< entries of ModSourceNames
extern const char *const ModSourceNames[NumModSources];               ///< "Off", "LFO 1", ... for menus
extern const char *const ModSourceTokens[NumModSources];              ///< "off", "lfo1", ... for the text
constexpr int            NumLfoShapes = 7;                             ///< entries of LfoShapeNames
extern const char *const LfoShapeNames[NumLfoShapes];   ///< Sine, Triangle, Saw Up, Saw Down, Square, Random, Steps
constexpr int            NumEnvShapes = 8;              ///< entries of EnvShapeNames
extern const char *const EnvShapeNames[NumEnvShapes];   ///< the family's phrase shapes: Swell, Pulse, Bloom, ...
constexpr int            ModRows = 16;                  ///< rows of the matrix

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
    int   m_lfoShape[4] = { 0, 1, 5, 6 };                  ///< each LFO's shape
    float m_lfoRate[4] = { 0.05f, 0.08f, 0.13f, 0.21f };   ///< each LFO's rate, Hz
    int   m_envShape[2] = { 2, 0 };                        ///< each envelope's shape
    float m_envRate[2] = { 0.25f, 0.1f };                  ///< each envelope's speed (1: as the shape is written)
    float m_macro[4] = { 0.0f, 0.0f, 0.0f, 0.0f };         ///< the macros
    float m_wheel = 0.0f;                                  ///< the mod wheel
    float m_pressure = 0.0f;                               ///< channel pressure
    float m_velocity = 0.0f;                               ///< the last note's velocity
    bool  m_phraseStart = false;                           ///< a note arrived into silence: the envelopes start over
    float m_chaosPeriod = 120.0f;   ///< seconds: about a Lorenz lobe change, a Roessler turn
    float m_coupling = 0.3f;        ///< the Kuramoto bank's coupling, 0 free .. 1 in step
    float m_excitation = 0.0f;      ///< the conductor's Hawkes excitation
    float m_rootAge = 0.0f;         ///< seconds the conductor's root has stood
    bool  m_chordChanged = false;   ///< the chord changed in this block
    float m_chordFade = 8.0f;       ///< seconds the chord source fades over
    float m_note = 0.5f;            ///< the loudest voice's note, 0 .. 1
    float m_births = 0.0f;          ///< births a second
    float m_heardDb = -120.0f;      ///< the level heard, dBFS
    float m_heardBright = 0.0f;     ///< the share above 2 kHz heard, 0 .. 1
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
     * @return -1 .. 1
     */
    float lfo( int i, int shape ) const;

    double m_phase[4] = {};          ///< each LFO's phase, 0 .. 1
    float  m_walk[4] = {};           ///< each LFO's random walk (the Random shape)
    float  m_walkSmooth[4] = {};     ///< and smoothed
    float  m_stepFrom[4] = {};       ///< each LFO's Steps: the value it glides from
    float  m_stepTo[4] = {};         ///< and to
    float  m_slow = 0.0f;            ///< the Random source's walk
    float  m_slowSmooth = 0.0f;      ///< and smoothed
    double m_envTime = 0.0;          ///< seconds since the phrase began
    double m_lorenz[3] = { 0.1, 0.0, 20.0 };   ///< the Lorenz state
    double m_rossler[3] = { 1.0, 0.0, 0.0 };   ///< the Roessler state
    double m_kura[4] = { 0.0, 1.5, 3.0, 4.5 }; ///< the Kuramoto phases
    float  m_chord = 0.0f;           ///< the chord source
    float  m_heardDb = -70.0f;       ///< the level heard, smoothed
    float  m_heardBright = 0.0f;     ///< the brightness heard, smoothed
    Rng    m_rng;                    ///< the dice
    float  m_values[NumModSources] = {};   ///< every source's value
};

}   // namespace granular
