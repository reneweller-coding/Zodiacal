/**
 * @file Params.cpp
 * @brief The parameter table (Params.h).
 * @author Rene Weller
 */
#include "granular/Params.h"

#include "granular/Catalog.h"
#include "granular/Modulation.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace granular
{

const char *const ScaleNames[NumScaleChoices] = {
    "12-TET",         "JI Major (Ptolemy)", "JI Minor",          "JI 7-limit",   "Pythagorean",
    "JI Pentatonic",  "Harmonic 8-16",      "Subharmonic 16-8",  "Slendro (JI)", "Bohlen-Pierce (JI)",
    "Otonality 1-11", "User (Scala)",       "Timbre (Sethares)",
};

const char *const RootNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

namespace
{
const char *const ModeNames[2] = { "Free", "Chords" };   ///< the conductor's modes

/**
 * @brief A continuous parameter.
 * @param[in] id     the parameter
 * @param[in] key    its key
 * @param[in] name   its name
 * @param[in] group  its box
 * @param[in] lo     the lowest value
 * @param[in] hi     the highest
 * @param[in] def    the default
 * @param[in] skew   JUCE's skew factor
 * @param[in] unit   the unit
 * @return the description
 */
constexpr ParamDesc F( ParamIdE id, const char *key, const char *name, const char *group, float lo, float hi, float def,
                       float skew, const char *unit )
{
    return { id, key, name, group, ParamKindE::FLOAT, lo, hi, def, skew, unit };
}

/**
 * @brief A parameter that takes whole numbers.
 * @param[in] id     the parameter
 * @param[in] key    its key
 * @param[in] name   its name
 * @param[in] group  its box
 * @param[in] lo     the lowest value
 * @param[in] hi     the highest
 * @param[in] def    the default
 * @param[in] unit   the unit
 * @return the description
 */
constexpr ParamDesc I( ParamIdE id, const char *key, const char *name, const char *group, float lo, float hi, float def,
                       const char *unit )
{
    return { id, key, name, group, ParamKindE::FLOAT, lo, hi, def, 1.0f, unit, nullptr, 0, true };
}

/**
 * @brief A choice.
 * @param[in] id       the parameter
 * @param[in] key      its key
 * @param[in] name     its name
 * @param[in] group    its box
 * @param[in] choices  the names
 * @param[in] n        how many
 * @param[in] def      the default index
 * @return the description
 */
constexpr ParamDesc C( ParamIdE id, const char *key, const char *name, const char *group, const char *const *choices,
                       int n, int def )
{
    return { id,   key,  name, group, ParamKindE::CHOICE, 0.0f, static_cast<float>( n - 1 ), static_cast<float>( def ),
             1.0f, "",   choices, n };
}

/**
 * @brief A switch.
 * @param[in] id     the parameter
 * @param[in] key    its key
 * @param[in] name   its name
 * @param[in] group  its box
 * @param[in] def    the default (0 or 1)
 * @return the description
 */
constexpr ParamDesc T( ParamIdE id, const char *key, const char *name, const char *group, float def )
{
    return { id, key, name, group, ParamKindE::TOGGLE, 0.0f, 1.0f, def, 1.0f, "" };
}

using P = ParamIdE;   ///< short for the table

/** @brief The table, in the order of ParamIdE. */
constexpr ParamDesc Table[NumParams] = {
    C( P::PALETTE, "palette", "Palette", "Corpus", PaletteNames, NumPalettes, 0 ),
    I( P::PALETTE_CLIPS, "palette_clips", "Clips", "Corpus", 4.f, 256.f, 48.f, "" ),
    I( P::PALETTE_SEED, "palette_seed", "Draw", "Corpus", 0.f, 999.f, 0.f, "" ),

    F( P::DENSITY, "density", "Density", "Grains", 0.5f, 100000.f, 40.f, 0.18f, "/s" ),
    F( P::LENGTH, "length", "Length", "Grains", 0.01f, 4.f, 0.25f, 0.35f, "s" ),
    F( P::LENGTH_JITTER, "length_jitter", "Length Jitter", "Grains", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( P::SHAPE, "shape", "Shape", "Grains", -1.f, 1.f, 0.f, 1.f, "" ),
    F( P::FLAT, "flat", "Plateau", "Grains", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( P::REVERSE, "reverse", "Reverse", "Grains", 0.f, 1.f, 0.f, 1.f, "" ),

    F( P::COHERENCE, "coherence", "Coherence", "Selection", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::SCAN, "scan", "Scan", "Selection", -2.f, 2.f, 1.f, 1.f, "x" ),
    F( P::SPRAY, "spray", "Spray", "Selection", 0.f, 2.f, 0.1f, 0.4f, "s" ),
    F( P::HARMONY, "harmony", "Harmony", "Selection", 0.f, 1.f, 0.7f, 1.f, "" ),
    F( P::CHORD, "chord", "Chord", "Selection", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::SHIFT, "shift", "Shift", "Selection", 0.f, 12.f, 5.f, 1.f, "st" ),
    F( P::REGISTER, "register", "Register", "Selection", 0.f, 1.f, 0.8f, 1.f, "" ),
    F( P::BRIGHT, "bright", "Brightness", "Selection", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::NOISE, "noise", "Noise", "Selection", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( P::FOCUS, "focus", "Focus", "Selection", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::VARIETY, "variety", "Variety", "Selection", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::DETUNE, "detune", "Detune", "Selection", 0.f, 100.f, 8.f, 0.5f, "ct" ),
    F( P::OCTAVES, "octaves", "Octaves", "Selection", 0.f, 1.f, 0.15f, 1.f, "" ),

    F( P::SWARM, "swarm", "Swarm", "Motion", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( P::SWARM_RATE, "swarm_rate", "Swarm Rate", "Motion", 0.01f, 2.f, 0.15f, 0.4f, "Hz" ),
    F( P::WIDTH, "width", "Width", "Motion", 0.f, 1.f, 0.7f, 1.f, "" ),
    F( P::SOURCE_WIDTH, "source_width", "Source Width", "Motion", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::BURST, "burst", "Burst", "Motion", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::PULSE, "pulse", "Pulse", "Motion", 0.f, 1.f, 0.f, 1.f, "" ),

    F( P::DROPS, "drops", "Drops", "Drops", 0.f, 30.f, 4.f, 0.5f, "/min" ),
    F( P::DROP_LENGTH, "drop_length", "Drop Length", "Drops", 0.2f, 4.f, 1.2f, 0.5f, "s" ),
    F( P::DROP_LEVEL, "drop_level", "Drop Level", "Drops", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::DROP_HEIGHT, "drop_height", "Drop Height", "Drops", 0.f, 24.f, 12.f, 1.f, "st" ),

    F( P::ATTACK, "attack", "Attack", "Voice", 0.01f, 20.f, 3.f, 0.35f, "s" ),
    F( P::RELEASE, "release", "Release", "Voice", 0.05f, 30.f, 6.f, 0.35f, "s" ),
    F( P::VELOCITY, "velocity", "Velocity", "Voice", 0.f, 1.f, 0.5f, 1.f, "" ),

    T( P::AUTO, "auto", "Autoplay", "Conductor", 1.f ),
    C( P::AUTO_MODE, "auto_mode", "Mode", "Conductor", ModeNames, 2, 1 ),
    I( P::AUTO_NOTES, "auto_notes", "Notes", "Conductor", 1.f, 8.f, 4.f, "" ),
    F( P::AUTO_RATE, "auto_rate", "Rate", "Conductor", 2.f, 120.f, 20.f, 0.5f, "s" ),
    I( P::AUTO_LOW, "auto_low", "Lowest", "Conductor", 24.f, 96.f, 43.f, "" ),
    I( P::AUTO_HIGH, "auto_high", "Highest", "Conductor", 24.f, 96.f, 76.f, "" ),
    F( P::CONSONANCE, "consonance", "Consonance", "Conductor", 0.f, 1.f, 0.7f, 1.f, "" ),
    F( P::WANDER, "wander", "Wander", "Conductor", 0.f, 1.f, 0.3f, 1.f, "" ),

    C( P::SCALE, "scale", "Scale", "Tuning", ScaleNames, NumScaleChoices - 2, 3 ),
    C( P::ROOT, "root", "Root", "Tuning", RootNames, 12, 2 ),

    F( P::DISTANCE, "distance", "Distance", "Space", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::HALL_SIZE, "hall_size", "Hall Size", "Space", 0.5f, 3.f, 1.6f, 1.f, "" ),
    F( P::HALL_DECAY, "hall_decay", "Hall Decay", "Space", 0.5f, 30.f, 8.f, 0.4f, "s" ),
    F( P::HALL_DAMP, "hall_damp", "Hall Damp", "Space", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::HALL_SEND, "hall_send", "Hall Send", "Space", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( P::ECHO, "echo", "Echo", "Space", 0.f, 1.f, 0.15f, 1.f, "" ),
    F( P::ECHO_TIME, "echo_time", "Echo Time", "Space", 0.05f, 2.f, 0.6f, 0.5f, "s" ),
    F( P::ECHO_FEEDBACK, "echo_feedback", "Echo Feedback", "Space", 0.f, 0.95f, 0.5f, 1.f, "" ),
    F( P::MASTER, "master", "Master", "Master", -24.f, 12.f, 0.f, 1.f, "dB" ),

    F( P::RESONANCE, "resonance", "Resonance", "Resonance", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::RING, "ring", "Ring", "Resonance", 0.f, 1.f, 0.5f, 1.f, "" ),

    C( P::LFO1_SHAPE, "lfo1_shape", "LFO 1", "LFOs", LfoShapeNames, NumLfoShapes, 0 ),
    F( P::LFO1_RATE, "lfo1_rate", "Rate 1", "LFOs", 0.001f, 5.f, 0.05f, 0.3f, "Hz" ),
    C( P::LFO2_SHAPE, "lfo2_shape", "LFO 2", "LFOs", LfoShapeNames, NumLfoShapes, 1 ),
    F( P::LFO2_RATE, "lfo2_rate", "Rate 2", "LFOs", 0.001f, 5.f, 0.08f, 0.3f, "Hz" ),
    C( P::LFO3_SHAPE, "lfo3_shape", "LFO 3", "LFOs", LfoShapeNames, NumLfoShapes, 5 ),
    F( P::LFO3_RATE, "lfo3_rate", "Rate 3", "LFOs", 0.001f, 5.f, 0.13f, 0.3f, "Hz" ),
    C( P::LFO4_SHAPE, "lfo4_shape", "LFO 4", "LFOs", LfoShapeNames, NumLfoShapes, 6 ),
    F( P::LFO4_RATE, "lfo4_rate", "Rate 4", "LFOs", 0.001f, 5.f, 0.21f, 0.3f, "Hz" ),
    C( P::ENV1_SHAPE, "env1_shape", "Env 1", "Envelopes", EnvShapeNames, NumEnvShapes, 2 ),
    F( P::ENV1_RATE, "env1_rate", "Speed 1", "Envelopes", 0.02f, 4.f, 0.25f, 0.4f, "x" ),
    C( P::ENV2_SHAPE, "env2_shape", "Env 2", "Envelopes", EnvShapeNames, NumEnvShapes, 0 ),
    F( P::ENV2_RATE, "env2_rate", "Speed 2", "Envelopes", 0.02f, 4.f, 0.1f, 0.4f, "x" ),
    F( P::MACRO1, "macro1", "Macro 1", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::MACRO2, "macro2", "Macro 2", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::MACRO3, "macro3", "Macro 3", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::MACRO4, "macro4", "Macro 4", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::CHAOS_PERIOD, "chaos_period", "Chaos Period", "Chaos", 10.f, 600.f, 120.f, 0.5f, "s" ),
    F( P::COUPLING, "coupling", "Coupling", "Chaos", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( P::CHORD_FADE, "chord_fade", "Chord Fade", "Chaos", 0.5f, 30.f, 8.f, 0.5f, "s" ),

    F( P::FLOOR, "floor", "Floor", "Floor", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::GROUND, "ground", "Ground", "Floor", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::GROUND_LENGTH, "ground_length", "Ground Grains", "Floor", 0.3f, 4.f, 1.6f, 0.5f, "s" ),
    F( P::SUB, "sub", "Sub", "Floor", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( P::SUB_TONE, "sub_tone", "Sub Tone", "Floor", 0.f, 1.f, 0.15f, 1.f, "" ),

    F( P::NEAR_MIX, "near_mix", "Near Reverb", "Near", 0.f, 1.f, 0.12f, 1.f, "" ),
    F( P::NEAR_DECAY, "near_decay", "Near Decay", "Near", 0.2f, 8.f, 1.5f, 0.5f, "s" ),
    F( P::EARLY, "early", "Early", "Near", 0.f, 1.f, 0.15f, 1.f, "" ),
    F( P::FAR_LOWCUT, "far_lowcut", "Far Low Cut", "Far", 20.f, 500.f, 160.f, 0.5f, "Hz" ),
    F( P::DIFFUSE, "diffuse", "Diffusion", "Far", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::UNMASK, "unmask", "Unmask", "Far", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( P::LOOP_MIX, "loop_mix", "Loop", "Loop", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LOOP_TIME, "loop_time", "Loop Time", "Loop", 4.f, 16.f, 10.f, 1.f, "s" ),
    F( P::LOOP_FEEDBACK, "loop_feedback", "Loop Feedback", "Loop", 0.f, 0.98f, 0.85f, 1.f, "" ),
    F( P::LOOP_TONE, "loop_tone", "Loop Tone", "Loop", 300.f, 12000.f, 3500.f, 0.3f, "Hz" ),
    F( P::LOOP_TO_FAR, "loop_to_far", "Loop To Far", "Loop", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::BASS_MONO, "bass_mono", "Bass Mono", "Master", 40.f, 300.f, 120.f, 0.5f, "Hz" ),
    F( P::STEREO_WIDTH, "stereo_width", "Width", "Master", 0.f, 2.f, 1.1f, 1.f, "" ),
    F( P::IMAGE, "image", "Image", "Master", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::BALANCE, "balance", "Balance", "Master", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::CALM, "calm", "Calm", "Selection", 0.f, 1.f, 0.6f, 1.f, "" ),
};

/** @brief Fails the build when the table and the enum fall out of step. @return true when every row stands at its id */
constexpr bool tableInOrder()
{
    for ( int i = 0; i < NumParams; ++i )
        if ( static_cast<int>( Table[i].m_id ) != i ) return false;
    return true;
}
static_assert( sizeof( Table ) / sizeof( Table[0] ) == NumParams, "one row per parameter" );
static_assert( tableInOrder(), "the table follows ParamIdE" );
}   // namespace

const ParamDesc &paramDesc( ParamIdE id )
{
    return Table[std::clamp( static_cast<int>( id ), 0, NumParams - 1 )];
}

ParamIdE paramByKey( const char *key )
{
    for ( int i = 0; i < NumParams; ++i )
        if ( std::strcmp( Table[i].m_key, key ) == 0 ) return static_cast<ParamIdE>( i );
    return ParamIdE::COUNT;
}

float paramToNorm( ParamIdE id, float v )
{
    const ParamDesc &d = paramDesc( id );
    const float      x = std::clamp( ( v - d.m_min ) / ( d.m_max - d.m_min ), 0.0f, 1.0f );
    return d.m_skew == 1.0f ? x : std::pow( x, d.m_skew );
}

float paramFromNorm( ParamIdE id, float n )
{
    const ParamDesc &d = paramDesc( id );
    n = std::clamp( n, 0.0f, 1.0f );
    if ( d.m_skew != 1.0f && n > 0.0f ) n = std::pow( n, 1.0f / d.m_skew );
    return d.m_min + ( d.m_max - d.m_min ) * n;
}

float clampParam( ParamIdE id, float v )
{
    const ParamDesc &d = paramDesc( id );
    if ( !std::isfinite( v ) ) v = d.m_def;
    v = std::clamp( v, d.m_min, d.m_max );
    if ( d.m_kind != ParamKindE::FLOAT || d.m_integer ) v = std::round( v );
    return v;
}

ParamValues::ParamValues()
{
    for ( int i = 0; i < NumParams; ++i ) m_v[i] = Table[i].m_def;
}

}   // namespace granular
