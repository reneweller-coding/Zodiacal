/**
 * @file Params.cpp
 * @brief The parameter table (Params.h).
 * @author Rene Weller
 */
#include "granular/Params.h"

#include "granular/Catalog.h"
#include "granular/Modulation.h"

#include "ambient/Filter.h"   // FilterModelNames (Noctuary's, Core/filter)

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace granular
{

const char *const PieceShapeNames[9] = { "Auto",  "Arch",   "Level",   "Growth", "Weathering",
                                         "Waves", "Valley", "Plateau", "Period" };
const char *const PieceHarmonyNames[6] = { "Free", "Deep", "Mystic", "Dark", "Light", "Auto" };
const char *const ScaleNames[NumScaleChoices] = {
    "12-TET",         "JI Major (Ptolemy)", "JI Minor",          "JI 7-limit",   "Pythagorean",
    "JI Pentatonic",  "Harmonic 8-16",      "Subharmonic 16-8",  "Slendro (JI)", "Bohlen-Pierce (JI)",
    "Otonality 1-11", "User (Scala)",       "Timbre (Sethares)",
};

const char *const RootNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char *const HallModeNames[NumHallModes] = { "Classic", "Scattering", "Colourless", "Rotating" };
const char *const KeyMapNames[NumKeyMaps] = { "Snap to 12 keys", "Consecutive degrees" };
const char *const TransposeNames[NumTransposes] = { "None",        "Fourth up",  "Fifth up",   "Octave up",
                                                    "Fourth down", "Fifth down", "Octave down" };
const char *const NearKindNames[NumNearKinds] = { "Off", "Phrase", "Sequence" };
const char *const NearColourNames[NumNearColours] = { "Palette", "Flute",  "Voice", "Bowed",  "Bowl",
                                                      "Bell",    "Mallet", "Piano", "Guitar", "Radio" };
const char *const RoomNames[NumRooms] = { "Chamber",     "Chamber 2", "Hall",     "Hall 2",     "Cathedral",
                                          "Cathedral 2", "Cavern",    "Cavern 2", "Plate",      "Plate 2",
                                          "Bunker",      "Aula Near", "Aula Far", "Aula Behind" };
const char *const RoomFiles[NumRooms] = { "room_chamber_00.wav",
                                          "room_chamber_04.wav",
                                          "room_hall_00.wav",
                                          "room_hall_05.wav",
                                          "room_cathedral_00.wav",
                                          "room_cathedral_05.wav",
                                          "room_cavern_00.wav",
                                          "room_cavern_04.wav",
                                          "room_plate_00.wav",
                                          "room_plate_05.wav",
                                          "room_bunker_00.wav",
                                          "real_air_aula_carolina_3m_0deg.wav",
                                          "real_air_aula_carolina_15m_90deg.wav",
                                          "real_air_aula_carolina_3m_180deg.wav" };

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
    F( P::AUTO_RATE, "auto_rate", "Rate", "Conductor", 2.f, 300.f, 2.f, 0.5f, "s" ),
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
    F( P::ECHO, "echo", "Delay", "Delay", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( P::ECHO_TIME, "echo_time", "Time L", "Delay", 0.02f, 4.f, 1.0f, 0.4f, "s" ),
    F( P::ECHO_FEEDBACK, "echo_feedback", "Feedback", "Delay", 0.f, 0.95f, 0.5f, 1.f, "" ),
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
    F( P::BASS_MONO, "bass_mono", "Bass Mono", "Master", 40.f, 300.f, 50.f, 0.5f, "Hz" ),
    F( P::STEREO_WIDTH, "stereo_width", "Width", "Master", 0.f, 2.f, 1.1f, 1.f, "" ),
    F( P::IMAGE, "image", "Image", "Master", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::BALANCE, "balance", "Balance", "Master", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::CALM, "calm", "Calm", "Selection", 0.f, 1.f, 0.6f, 1.f, "" ),

    F( P::BLUR, "blur", "Blur", "Blur", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BLUR_SMEAR, "blur_smear", "Smear", "Blur", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( P::ENS_MIX, "ens_mix", "Ensemble", "Ensemble", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::ENS_DEPTH, "ens_depth", "Depth", "Ensemble", 0.f, 1.f, 0.45f, 1.f, "" ),
    F( P::ENS_RATE, "ens_rate", "Rate", "Ensemble", 0.02f, 2.f, 0.1f, 0.4f, "Hz" ),
    F( P::ECHO_TIME_R, "echo_time_r", "Time R", "Delay", 0.02f, 4.f, 1.3f, 0.4f, "s" ),
    F( P::ECHO_CROSS, "echo_cross", "Cross", "Delay", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::ECHO_DAMP, "echo_damp", "Damping", "Delay", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( P::ECHO_TO_FAR, "echo_to_far", "To Far", "Delay", 0.f, 1.f, 0.45f, 1.f, "" ),
    F( P::ECHO_DUCK, "echo_duck", "Duck", "Delay", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::ECHO2, "echo2", "Delay 2", "Delay 2", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::ECHO2_TIME, "echo2_time", "Time L", "Delay 2", 0.02f, 4.f, 1.5f, 0.4f, "s" ),
    F( P::ECHO2_TIME_R, "echo2_time_r", "Time R", "Delay 2", 0.02f, 4.f, 2.2f, 0.4f, "s" ),
    F( P::ECHO2_FEEDBACK, "echo2_feedback", "Feedback", "Delay 2", 0.f, 0.95f, 0.5f, 1.f, "" ),
    F( P::ECHO2_DAMP, "echo2_damp", "Damping", "Delay 2", 0.f, 1.f, 0.65f, 1.f, "" ),
    F( P::ECHO2_TO_FAR, "echo2_to_far", "To Far", "Delay 2", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::HAAS, "haas", "Haas", "Near", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::HAAS_TIME, "haas_time", "Haas Time", "Near", 6.f, 28.f, 16.f, 1.f, "ms" ),
    C( P::HALL_MODE, "hall_mode", "Hall Mode", "Space", HallModeNames, NumHallModes, 2 ),
    F( P::HALL_PREDELAY, "hall_predelay", "Pre-Delay", "Space", 0.f, 500.f, 40.f, 0.5f, "ms" ),
    F( P::HALL_TAIL_CUT, "hall_tail_cut", "Tail Cut", "Space", 500.f, 16000.f, 3500.f, 0.3f, "Hz" ),
    F( P::FAR_WIDTH, "far_width", "Far Width", "Far", 0.f, 1.5f, 1.f, 1.f, "" ),
    F( P::FAR_ROTATE, "far_rotate", "Rotate", "Far", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::ENVELOP, "envelop", "Envelop", "Far", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::FAR_MID_LOWCUT, "far_mid_lowcut", "Mid Low Cut", "Far", 20.f, 600.f, 300.f, 0.5f, "Hz" ),
    F( P::FAR_COMOD, "far_comod", "Comodulate", "Far", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::ROOM, "room", "Room", "Room", 0.f, 1.f, 0.f, 1.f, "" ),
    C( P::ROOM_IMPULSE, "room_impulse", "Room Kind", "Room", RoomNames, NumRooms, 2 ),
    F( P::ROOM_PREDELAY, "room_predelay", "Pre-Delay", "Room", 0.f, 300.f, 20.f, 0.5f, "ms" ),
    F( P::ROOM_TONE, "room_tone", "Tail Cut", "Room", 500.f, 16000.f, 5000.f, 0.3f, "Hz" ),
    F( P::ROOM_TO_FAR, "room_to_far", "To Far", "Room", 0.f, 1.f, 0.15f, 1.f, "" ),
    F( P::FB_BUS, "fb_bus", "Feedback", "Feedback", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::FB_TONE, "fb_tone", "Tone", "Feedback", 200.f, 8000.f, 1300.f, 0.4f, "Hz" ),
    F( P::FB_DRIVE, "fb_drive", "Drive", "Feedback", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( P::FB_TAPE, "fb_tape", "Tape", "Feedback", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::PATINA, "patina", "Patina", "Patina", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::PATINA_WOW, "patina_wow", "Wow", "Patina", 0.f, 1.f, 0.35f, 1.f, "" ),
    F( P::PATINA_HISS, "patina_hiss", "Hiss", "Patina", 0.f, 1.f, 0.12f, 1.f, "" ),
    F( P::PATINA_AGE, "patina_age", "Age", "Patina", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::SUB_CEILING, "sub_ceiling", "Floor Ceiling", "Floor", -24.f, 0.f, -6.f, 1.f, "dBFS" ),

    C( P::LFO5_SHAPE, "lfo5_shape", "LFO 5", "LFOs", LfoShapeNames, NumLfoShapes, 0 ),
    F( P::LFO5_RATE, "lfo5_rate", "Rate 5", "LFOs", 0.001f, 5.f, 0.034f, 0.3f, "Hz" ),
    C( P::LFO6_SHAPE, "lfo6_shape", "LFO 6", "LFOs", LfoShapeNames, NumLfoShapes, 1 ),
    F( P::LFO6_RATE, "lfo6_rate", "Rate 6", "LFOs", 0.001f, 5.f, 0.055f, 0.3f, "Hz" ),
    C( P::LFO7_SHAPE, "lfo7_shape", "LFO 7", "LFOs", LfoShapeNames, NumLfoShapes, 5 ),
    F( P::LFO7_RATE, "lfo7_rate", "Rate 7", "LFOs", 0.001f, 5.f, 0.089f, 0.3f, "Hz" ),
    C( P::LFO8_SHAPE, "lfo8_shape", "LFO 8", "LFOs", LfoShapeNames, NumLfoShapes, 6 ),
    F( P::LFO8_RATE, "lfo8_rate", "Rate 8", "LFOs", 0.001f, 5.f, 0.144f, 0.3f, "Hz" ),
    C( P::ENV3_SHAPE, "env3_shape", "Env 3", "Envelopes", EnvShapeNames, NumEnvShapes, 1 ),
    F( P::ENV3_RATE, "env3_rate", "Speed 3", "Envelopes", 0.02f, 4.f, 0.2f, 0.4f, "x" ),
    C( P::ENV4_SHAPE, "env4_shape", "Env 4", "Envelopes", EnvShapeNames, NumEnvShapes, 3 ),
    F( P::ENV4_RATE, "env4_rate", "Speed 4", "Envelopes", 0.02f, 4.f, 0.15f, 0.4f, "x" ),
    C( P::ENV5_SHAPE, "env5_shape", "Env 5", "Envelopes", EnvShapeNames, NumEnvShapes, 4 ),
    F( P::ENV5_RATE, "env5_rate", "Speed 5", "Envelopes", 0.02f, 4.f, 0.1f, 0.4f, "x" ),
    C( P::ENV6_SHAPE, "env6_shape", "Env 6", "Envelopes", EnvShapeNames, NumEnvShapes, 5 ),
    F( P::ENV6_RATE, "env6_rate", "Speed 6", "Envelopes", 0.02f, 4.f, 0.05f, 0.4f, "x" ),
    F( P::MACRO5, "macro5", "Macro 5", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::MACRO6, "macro6", "Macro 6", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::MACRO7, "macro7", "Macro 7", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::MACRO8, "macro8", "Macro 8", "Macros", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LENIA_RATE, "lenia_rate", "Lenia Rate", "Fields", 0.5f, 20.f, 4.f, 0.5f, "Hz" ),
    F( P::LENIA_GROWTH, "lenia_growth", "Lenia Growth", "Fields", 0.08f, 0.3f, 0.15f, 1.f, "" ),
    F( P::RES_CHAOS, "reservoir_chaos", "Reservoir Chaos", "Fields", 0.5f, 1.5f, 0.95f, 1.f, "" ),
    F( P::RES_MEMORY, "reservoir_memory", "Memory", "Fields", 0.3f, 30.f, 4.f, 0.4f, "s" ),
    F( P::RES_INPUT, "reservoir_input", "Input", "Fields", 0.f, 2.f, 0.7f, 1.f, "" ),
    F( P::RISSET_RATE, "risset_rate", "Risset Pulse", "Fields", 0.25f, 8.f, 1.5f, 0.5f, "Hz" ),
    F( P::RISSET_TIME, "risset_time", "Octave Every", "Fields", 5.f, 240.f, 40.f, 0.5f, "s" ),
    C( P::RISSET_WAY, "risset_way", "Risset Way", "Fields", RissetWayNames, NumRissetWays, 0 ),

    F( P::BRAIN_HOLD_MIN, "brain_hold_min", "Hold Min", "Conductor", 5.f, 600.f, 6.f, 0.5f, "s" ),
    F( P::BRAIN_HOLD_MAX, "brain_hold_max", "Hold Max", "Conductor", 10.f, 1200.f, 10.f, 0.5f, "s" ),
    F( P::AUTO_LEAD, "auto_lead", "Voice Lead", "Conductor", 0.f, 12.f, 7.f, 1.f, "st" ),
    F( P::AUTO_TENSION, "auto_tension", "Tension", "Conductor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::AUTO_ROOT_MOVE, "auto_root_move", "Root Move", "Conductor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_SMOOTH, "brain_smooth", "Smooth", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_HARMONIC, "brain_harmonic", "Harmonic", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_KEY, "brain_key", "Key", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_EVEN, "brain_even", "Even", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_SPACING, "brain_spacing", "Spacing", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_CASCADE, "brain_cascade", "Cascade", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_SURPRISE, "brain_surprise", "Surprise", "Character", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::BRAIN_HOMEOSTAT, "brain_homeostat", "Homeostat", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_DEJAVU, "brain_dejavu", "Deja Vu", "Character", 0.f, 1.f, 0.f, 1.f, "" ),
    I( P::BRAIN_LOOP, "brain_loop", "Ring", "Character", 1.f, 16.f, 8.f, "" ),
    F( P::BRAIN_SPREAD, "brain_spread", "Spread", "Character", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::BRAIN_BIAS, "brain_bias", "Bias", "Character", -1.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_LAYERS, "brain_layers", "Layers", "Voicing", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_BASS_HOLD, "brain_bass_hold", "Bass Hold", "Voicing", 1.f, 4.f, 3.75f, 1.f, "x" ),
    F( P::BRAIN_TOP_SOFT, "brain_top_soft", "Top Soft", "Voicing", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_THIRDS, "brain_thirds", "Thirds", "Voicing", -1.f, 1.f, 0.f, 1.f, "" ),
    F( P::BRAIN_SEVENTH, "brain_seventh", "Seventh", "Voicing", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::BED, "bed", "Bed", "Bed", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::BED_LENGTH, "bed_length", "Bed Grains", "Bed", 0.5f, 6.f, 2.5f, 0.5f, "s" ),
    F( P::LEVELER, "leveler", "Leveler", "Master", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( P::TAME, "tame", "Tame Highs", "Master", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::CHORD_MASK, "chord_mask", "Tune", "Tuning", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::PLANE_DEPTH, "planes", "Depth", "Space", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( P::BRAIN_ROOT_EVERY, "brain_root_every", "Root Every", "Conductor", 20.f, 1200.f, 240.f, 0.5f, "s" ),
    T( P::BRAIN2_ON, "brain2_on", "Brain 2", "Conductor", 0.f ),
    I( P::BRAIN2_INTERVAL, "brain2_interval", "Interval", "Conductor", -24.f, 24.f, -12.f, "st" ),
    I( P::BRAIN2_NOTES, "brain2_notes", "Notes 2", "Conductor", 1.f, 6.f, 2.f, "" ),
    F( P::BRAIN2_RATE, "brain2_rate", "Rate 2", "Conductor", 2.f, 300.f, 15.f, 0.5f, "s" ),
    I( P::FIGURES, "figures", "Figures", "Figures", 0.f, 4.f, 0.f, "" ),
    F( P::FIGURE_EVERY, "figure_every", "Loop", "Figures", 6.f, 120.f, 22.f, 0.5f, "s" ),
    I( P::FIGURE_NOTES, "figure_notes", "Notes", "Figures", 1.f, 6.f, 3.f, "" ),
    F( P::FIGURE_PACE, "figure_pace", "Pace", "Figures", 0.15f, 6.f, 1.2f, 0.5f, "s" ),
    F( P::FIGURE_CHANGE, "figure_change", "Change", "Figures", 0.f, 1.f, 0.25f, 1.f, "" ),
    I( P::FIGURE_REGISTER, "figure_register", "Register", "Figures", -24.f, 24.f, 0.f, "st" ),
    F( P::FIGURE_LEVEL, "figure_level", "Level", "Figures", 0.f, 1.f, 0.7f, 1.f, "" ),
    F( P::FIGURE_ATTACK, "figure_attack", "Attack", "Figures", 0.005f, 5.f, 0.08f, 0.4f, "s" ),
    F( P::FIGURE_RELEASE, "figure_release", "Release", "Figures", 0.2f, 30.f, 5.f, 0.5f, "s" ),
    F( P::FIGURE_DEPTH, "figure_depth", "Depth", "Figures", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( P::FIGURE_PURE, "figure_pure", "Pure", "Figures", 0.f, 1.f, 0.7f, 1.f, "" ),
    F( P::BRAIN_FRAME, "brain_frame", "Frame", "Conductor", 0.f, 1.f, 1.f, 1.f, "" ),   // 25.11.2026
    // the near events (26.11.2026, Noctuary's Near.h on the figure voices)
    C( P::NEAR_KIND, "near_kind", "Near", "Near Events", NearKindNames, NumNearKinds, 0 ),
    C( P::NEAR_COLOUR, "near_colour", "Colour", "Near Events", NearColourNames, NumNearColours, 0 ),
    F( P::NEAR_RATE, "near_rate", "Rate", "Near Events", 20.f, 600.f, 90.f, 0.5f, "s" ),
    F( P::NEAR_LENGTH, "near_length", "Length", "Near Events", 2.f, 120.f, 12.f, 0.5f, "s" ),
    I( P::NEAR_STEPS, "near_steps", "Steps", "Near Events", 3.f, 16.f, 7.f, "" ),
    F( P::NEAR_STEP, "near_step", "Step", "Near Events", 0.1f, 2.f, 0.4f, 0.5f, "s" ),
    F( P::NEAR_APPROACH, "near_approach", "Approach", "Near Events", -0.45f, 0.45f, 0.2f, 1.f, "" ),
    F( P::NEAR_GLIDE, "near_glide", "Glide", "Near Events", 0.f, 8.f, 0.f, 0.5f, "s" ),
    F( P::NEAR_MUTATION, "near_mutation", "Mutation", "Near Events", 0.f, 1.f, 0.12f, 1.f, "" ),
    F( P::NEAR_SCATTER, "near_scatter", "Scatter", "Near Events", 0.f, 1.f, 0.3f, 1.f, "" ),
    // the cast (27.11.2026, PLAN_MOTION M1-M3)
    T( P::CAST_ON, "cast_on", "Cast", "Cast", 1.f ),
    T( P::CAST_PIECES, "cast_pieces", "Per Piece", "Cast", 1.f ),
    F( P::CAST_SPLIT, "cast_split", "Registers", "Cast", 0.f, 1.f, 0.35f, 1.f, "" ),
    F( P::CAST_LEVEL, "cast_level", "Guest Level", "Cast", -12.f, 6.f, 0.f, 1.f, "dB" ),
    F( P::NOTE_VARY, "note_vary", "Vary", "Cast", 0.f, 1.f, 0.3f, 1.f, "" ),          // PLAN_MOTION M6
    F( P::PIECE_FORM, "piece_form", "Form", "Conductor", 0.f, 1.f, 0.5f, 1.f, "" ),    // M4
    F( P::BRAIN2_ANSWER, "brain2_answer", "Answer", "Conductor", 0.f, 1.f, 0.5f, 1.f, "" ),   // M7
    F( P::BRAIN_PACE, "brain_pace", "Pace", "Conductor", 0.5f, 4.f, 1.f, 0.5f, "" ),   // 27.11.2026, the lead's Pace
    F( P::FLOOR_SPREAD, "floor_spread", "Spread", "Floor", 0.f, 1.f, 0.6f, 1.f, "" ),   // PLAN_MOTION M15
    // 02.12.2026: four sounds of space (Sky.h), Zodiacal's own
    F( P::SATURN, "saturn", "Saturn Radio", "Saturn Radio", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::SATURN_RATE, "saturn_rate", "Chirps", "Saturn Radio", 0.5f, 40.f, 8.f, 0.5f, "/s" ),
    F( P::SATURN_BAND, "saturn_band", "Band", "Saturn Radio", -2.f, 1.f, 0.f, 1.f, "oct" ),
    F( P::SATURN_STORMS, "saturn_storms", "Storms", "Saturn Radio", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::PERSEUS, "perseus", "Perseus", "Perseus", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::PERSEUS_SWELL, "perseus_swell", "Swell", "Perseus", 4.f, 60.f, 24.f, 0.5f, "s" ),
    F( P::PERSEUS_BEND, "perseus_bend", "Bend", "Perseus", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( P::KEPLER, "kepler", "Starlight", "Starlight", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::KEPLER_TRANSIT, "kepler_transit", "Transit", "Starlight", 4.f, 120.f, 40.f, 0.5f, "s" ),
    F( P::KEPLER_DEPTH, "kepler_depth", "Depth", "Starlight", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::KEPLER_FLARES, "kepler_flares", "Flares", "Starlight", 0.f, 6.f, 1.f, 0.5f, "/min" ),
    F( P::PLASMA, "plasma", "Plasma", "Plasma", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::PLASMA_WIDTH, "plasma_width", "Width", "Plasma", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( P::PLASMA_EVENTS, "plasma_events", "Shocks", "Plasma", 0.f, 4.f, 0.5f, 0.5f, "/min" ),

    // plan I (04.12.2026): Noctuary's keys and ranges, defaults that play as before
    F( P::DECAY, "decay", "Decay", "Voice", 0.01f, 60.f, 4.f, 0.3f, "s" ),
    F( P::SUSTAIN, "sustain", "Sustain", "Voice", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::VEL_ATTACK, "env_vel_attack", "Vel to Attack", "Voice", -1.f, 1.f, 0.f, 1.f, "" ),
    T( P::FILTER_ON, "filter_on", "On", "Filter", 0.f ),
    C( P::FILTER_MODEL, "filter_model", "Model", "Filter", ambient::FilterModelNames, ambient::NumFilterModels, 1 ),
    F( P::CUTOFF, "cutoff", "Cutoff", "Filter", 40.f, 18000.f, 2500.f, 0.25f, "Hz" ),
    F( P::FILTER_RESONANCE, "filter_resonance", "Resonance", "Filter", 0.f, 1.f, 0.15f, 1.f, "" ),
    F( P::FILTER_ENV, "filter_env", "Env Amount", "Filter", -1.f, 1.f, 0.3f, 1.f, "" ),
    F( P::KEY_TRACK, "keytrack", "Key Track", "Filter", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( P::FILTER_DRIFT, "filter_drift", "Drift", "Filter", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( P::FILTER_DRIVE, "filter_drive", "Drive", "Filter", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::FILTER_MORPH, "filter_morph", "Morph", "Filter", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO1_PHASE, "lfo1_phase", "Phase 1", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO1_DEPTH, "lfo1_depth", "Depth 1", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO1_SYNC, "lfo1_sync", "Sync 1", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO1_MODE, "lfo1_mode", "Mode 1", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::LFO2_PHASE, "lfo2_phase", "Phase 2", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO2_DEPTH, "lfo2_depth", "Depth 2", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO2_SYNC, "lfo2_sync", "Sync 2", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO2_MODE, "lfo2_mode", "Mode 2", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::LFO3_PHASE, "lfo3_phase", "Phase 3", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO3_DEPTH, "lfo3_depth", "Depth 3", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO3_SYNC, "lfo3_sync", "Sync 3", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO3_MODE, "lfo3_mode", "Mode 3", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::LFO4_PHASE, "lfo4_phase", "Phase 4", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO4_DEPTH, "lfo4_depth", "Depth 4", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO4_SYNC, "lfo4_sync", "Sync 4", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO4_MODE, "lfo4_mode", "Mode 4", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::LFO5_PHASE, "lfo5_phase", "Phase 5", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO5_DEPTH, "lfo5_depth", "Depth 5", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO5_SYNC, "lfo5_sync", "Sync 5", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO5_MODE, "lfo5_mode", "Mode 5", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::LFO6_PHASE, "lfo6_phase", "Phase 6", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO6_DEPTH, "lfo6_depth", "Depth 6", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO6_SYNC, "lfo6_sync", "Sync 6", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO6_MODE, "lfo6_mode", "Mode 6", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::LFO7_PHASE, "lfo7_phase", "Phase 7", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO7_DEPTH, "lfo7_depth", "Depth 7", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO7_SYNC, "lfo7_sync", "Sync 7", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO7_MODE, "lfo7_mode", "Mode 7", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::LFO8_PHASE, "lfo8_phase", "Phase 8", "LFOs", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::LFO8_DEPTH, "lfo8_depth", "Depth 8", "LFOs", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::LFO8_SYNC, "lfo8_sync", "Sync 8", "LFOs", SyncDivNames, NumSyncDivs, 0 ),
    C( P::LFO8_MODE, "lfo8_mode", "Mode 8", "LFOs", LfoModeNames, NumLfoModes, 0 ),
    F( P::ENV1_DEPTH, "env1_depth", "Depth 1", "Envelopes", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::ENV1_SYNC, "env1_sync", "Sync 1", "Envelopes", SyncDivNames, NumSyncDivs, 0 ),
    F( P::ENV2_DEPTH, "env2_depth", "Depth 2", "Envelopes", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::ENV2_SYNC, "env2_sync", "Sync 2", "Envelopes", SyncDivNames, NumSyncDivs, 0 ),
    F( P::ENV3_DEPTH, "env3_depth", "Depth 3", "Envelopes", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::ENV3_SYNC, "env3_sync", "Sync 3", "Envelopes", SyncDivNames, NumSyncDivs, 0 ),
    F( P::ENV4_DEPTH, "env4_depth", "Depth 4", "Envelopes", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::ENV4_SYNC, "env4_sync", "Sync 4", "Envelopes", SyncDivNames, NumSyncDivs, 0 ),
    F( P::ENV5_DEPTH, "env5_depth", "Depth 5", "Envelopes", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::ENV5_SYNC, "env5_sync", "Sync 5", "Envelopes", SyncDivNames, NumSyncDivs, 0 ),
    F( P::ENV6_DEPTH, "env6_depth", "Depth 6", "Envelopes", 0.f, 1.f, 1.f, 1.f, "" ),
    C( P::ENV6_SYNC, "env6_sync", "Sync 6", "Envelopes", SyncDivNames, NumSyncDivs, 0 ),
    C( P::CLOCK_SOURCE, "clock_source", "Source", "Clock", ClockSourceNames, NumClockSources, 0 ),
    F( P::TEMPO, "tempo", "Tempo", "Clock", 20.f, 300.f, 90.f, 0.6f, "bpm" ),
    F( P::REF_PITCH, "ref_pitch", "A4", "Tuning", 415.f, 466.f, static_cast<float>( ConcertA ), 1.f, "Hz" ),
    C( P::KEY_MAP, "keymap", "Keys", "Tuning", KeyMapNames, NumKeyMaps, 0 ),
    F( P::PURITY, "purity", "Purity", "Tuning", 0.f, 1.f, 1.f, 1.f, "" ),
    F( P::TIDE, "tide", "Tide", "Pitch", 0.f, 30.f, 0.f, 0.6f, "ct" ),
    F( P::TIDE_PERIOD, "tide_period", "Tide Period", "Pitch", 1.f, 60.f, 12.f, 0.5f, "min" ),
    C( P::TRANSPOSE, "transpose", "Transpose", "Pitch", TransposeNames, NumTransposes, 0 ),
    F( P::PORTAMENTO, "portamento", "Portamento", "Pitch", 0.f, 20.f, 0.f, 0.4f, "s" ),
    T( P::MPE_ON, "mpe", "MPE", "Expression", 0.f ),
    F( P::BEND_RANGE, "bend_range", "Bend Range", "Expression", 0.f, 48.f, 2.f, 0.5f, "st" ),
    F( P::PRESS_LEVEL, "press_level", "Press Level", "Expression", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::PRESS_BRIGHT, "press_bright", "Press Bright", "Expression", -1.f, 1.f, 0.f, 1.f, "" ),
    F( P::PRESS_NEAR, "press_distance", "Press Near", "Expression", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::SLIDE_CUTOFF, "slide_cutoff", "Slide Filter", "Expression", -3.f, 3.f, 0.f, 1.f, "oct" ),
    T( P::MORPH_ACTIVE, "morph_active", "Morph", "Morph", 0.f ),
    F( P::MORPH_POS, "morph_pos", "A - B", "Morph", 0.f, 1.f, 0.f, 1.f, "" ),
    F( P::MORPH_GLIDE, "morph_glide", "Glide", "Morph", 0.1f, 60.f, 4.f, 0.4f, "s" ),
    // a piece's plan (31.12.2026, Noctuary's docs/ARRANGEMENT.md)
    C( P::PIECE_SHAPE, "piece_shape", "Shape", "Conductor", PieceShapeNames, 9, 0 ),
    F( P::PIECE_RESTS, "piece_rests", "Rests", "Conductor", 0.f, 1.f, 0.5f, 1.f, "" ),
    C( P::PIECE_HARMONY, "piece_harmony", "Harmony", "Conductor", PieceHarmonyNames, 6, 5 ),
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

namespace
{

/**
 * @brief A parameter's name with its box in front ("Delay 2 Feedback"), or the name alone when it already begins with
 *        the box ("Feedback" of the Feedback box), where the box would only say it twice.
 * @param[in] p  the row
 * @return the name for a host
 */
std::string withGroup( const ParamDesc &p )
{
    const std::string box = p.m_group != nullptr ? p.m_group : "";
    const std::string name = p.m_name;
    if ( box.empty() ) return name;
    if ( name.compare( 0, box.size(), box ) == 0 && ( name.size() == box.size() || name[box.size()] == ' ' ) )
        return name;
    return box + " " + name;
}

}   // namespace

const char *hostName( ParamIdE id )
{
    static const std::vector<std::string> names = []
    {
        std::vector<std::string>             out( NumParams );
        std::unordered_map<std::string, int> uses;
        for ( const ParamDesc &p : Table ) ++uses[p.m_name];
        for ( int i = 0; i < NumParams; ++i )
            out[i] = uses[Table[i].m_name] > 1 ? withGroup( Table[i] ) : std::string( Table[i].m_name );
        const auto count = [&out]
        {
            std::unordered_map<std::string, int> shown;
            for ( const std::string &s : out ) ++shown[s];
            return shown;
        };
        // A name kept as it was can still meet one that got its box in front.
        auto shown = count();
        for ( int i = 0; i < NumParams; ++i )
            if ( shown[out[i]] > 1 && out[i] == Table[i].m_name ) out[i] = withGroup( Table[i] );
        shown = count();
        for ( int i = 0; i < NumParams; ++i )
            if ( shown[out[i]] > 1 ) out[i] += std::string( " (" ) + Table[i].m_key + ")";
        return out;
    }();
    return names[static_cast<size_t>( std::clamp( static_cast<int>( id ), 0, NumParams - 1 ) )].c_str();
}

ParamValues::ParamValues()
{
    for ( int i = 0; i < NumParams; ++i ) m_v[i] = Table[i].m_def;
}

}   // namespace granular
