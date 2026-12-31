/**
 * @file Presets.h
 * @brief The factory bank (Presets.inc, written by Tools/presets/make_presets.py) and the text form a preset's
 *        values are kept in ("density=120;length=0.3;...": keys of Params.h, anything not named at its default).
 * @author Rene Weller
 */
#pragma once

#include "granular/Params.h"

#include <string>

namespace granular
{

/** @brief A factory preset. */
struct FactoryPreset
{
    const char *m_name;     ///< its name
    const char *m_group;    ///< its group
    const char *m_values;   ///< its values as text
    const char *m_mod;      ///< its modulation matrix as text (Modulation.h)
};

/** @return how many factory presets there are */
int numPresets();
/**
 * @brief A factory preset.
 * @param[in] i  0 .. numPresets() - 1
 * @return the preset
 */
const FactoryPreset &factoryPreset( int i );
/**
 * @brief A factory preset's values.
 * @param[in]  i    0 .. numPresets() - 1
 * @param[out] out  receives the values (every parameter: the ones not named at their defaults)
 * @return false for an index out of range
 */
bool presetValues( int i, ParamValues &out );
/**
 * @brief The factory preset of a name (case does not matter).
 * @param[in] name  the name
 * @return its index, -1 when there is none
 */
int findPreset( const std::string &name );
/**
 * @brief Whether a parameter is kept for presets, projects and hosts only and has no knob on the panel (25.12.2026):
 *        Length Jitter, Shape, Plateau, Burst and Pulse shape single grains, and the voices play unbroken strands.
 * @param[in] id  the parameter
 * @return true when the panel, the search and the manual leave it out
 */
inline bool offPanel( ParamIdE id )
{
    return id == ParamIdE::LENGTH_JITTER || id == ParamIdE::SHAPE || id == ParamIdE::FLAT || id == ParamIdE::BURST ||
           id == ParamIdE::PULSE;
}
/**
 * @brief Whether a parameter belongs to the listener rather than to the sound (Empyrean's keptByPresets): a preset
 *        change, a journey's step and the map leave it as it is. The cast and the conductors' Vary, Form, Answer
 *        and Pace (27.11.2026): no preset names them, so every preset would set them back to their defaults and a
 *        listener who switched the cast off would have it back at the next step.
 * @param[in] id  the parameter
 * @return true when a preset does not set it
 */
inline bool keptByPresets( ParamIdE id )
{
    return id == ParamIdE::CAST_ON || id == ParamIdE::CAST_PIECES || id == ParamIdE::CAST_SPLIT ||
           id == ParamIdE::CAST_LEVEL || id == ParamIdE::NOTE_VARY || id == ParamIdE::PIECE_FORM ||
           id == ParamIdE::BRAIN2_ANSWER || id == ParamIdE::BRAIN_PACE || id == ParamIdE::PIECE_SHAPE ||
           id == ParamIdE::PIECE_RESTS || id == ParamIdE::PIECE_HARMONY ||
           id == ParamIdE::FLOOR_SPREAD ||   // the floor of more than one tone is the listener's too
           id == ParamIdE::CLOCK_SOURCE ||   // whether it follows the host is the player's setup (plan I)
           id == ParamIdE::MPE_ON || id == ParamIdE::BEND_RANGE ||   // and so are the controller's
           id == ParamIdE::MORPH_ACTIVE || id == ParamIdE::MORPH_POS || id == ParamIdE::MORPH_GLIDE;   // the morph's
}

/**
 * @brief Reads values from their text form onto the defaults.
 * @param[in]  text  "key=value;key=value"
 * @param[out] out   receives the values
 * @return how many keys were known
 */
int parseValues( const std::string &text, ParamValues &out );
/**
 * @brief Writes values in their text form (every parameter).
 * @param[in] v  the values
 * @return the text
 */
std::string formatValues( const ParamValues &v );

}   // namespace granular
