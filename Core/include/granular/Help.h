/**
 * @file Help.h
 * @brief What every parameter does, in a sentence or two (25.12.2026).
 *
 * Zodiacal was the one instrument of the family that did not explain itself: its tooltips said the knob's name again.
 * The sentences live in the core, as Noctuary's do (ambient/Help.h), so the panel's tooltips and its line at the
 * bottom, the search, the help and the printed manual (zodi_render --dump-params) all tell the same story.
 *
 * The texts are a table in Help.cpp, keyed by the parameter's key (Params.h): the eight LFOs, the six envelopes and the
 * eight macros share a text each, "lfo3_rate" being looked up as "lfoN_rate" and its N written as 3. The selftest walks
 * the parameter table and fails where a parameter has no sentence, or only its name.
 * @author Rene Weller
 */
#pragma once
#include "granular/Params.h"

namespace granular
{

/**
 * @brief What a parameter does to the sound and when one would turn it.
 * @param[in] id  the parameter
 * @return a sentence or two; "" for a parameter without one, never null. Safe from any thread but the audio's: the
 *         first call writes the texts out
 */
const char *paramHelp( ParamIdE id );

}   // namespace granular
