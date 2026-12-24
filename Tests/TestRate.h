/**
 * @file TestRate.h
 * @brief The rate the tests run at -- the instrument's own (Constants.h) -- in the types they count and compute in.
 *
 * A test that means another rate, or several, names them itself.
 *
 * @note Shared by the family; its home is Noctuary's TestRate.h: change it there, then Tools/family/sync_shared.py.
 * @author Rene Weller
 */
#pragma once
#include "granular/Constants.h"

constexpr int   TestRate = static_cast<int>( granular::DefaultSampleRate );      ///< the rate as a count of samples
constexpr float TestRateF = static_cast<float>( granular::DefaultSampleRate );   ///< the rate in single precision, Hz
