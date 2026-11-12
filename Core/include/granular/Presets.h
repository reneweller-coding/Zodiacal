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
