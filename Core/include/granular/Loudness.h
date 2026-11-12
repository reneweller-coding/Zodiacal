/**
 * @file Loudness.h
 * @brief Loudness after ITU-R BS.1770 (K-weighting, gating): what the bank is levelled by and what the tests check.
 *
 * The family levels its banks by the loudest three seconds as played (Empyrean's TARGET_DB, 16.10.2026), so the
 * short-term loudness's maximum is the figure; the integrated loudness and the sample peak come along.
 * @author Rene Weller
 */
#pragma once

#include <cstddef>

namespace granular
{

/** @brief What measureLoudness() finds. */
struct LoudnessResult
{
    float m_loudest3s = -120.0f;   ///< the highest short-term (3 s) loudness, LUFS
    float m_integrated = -120.0f;  ///< the gated integrated loudness, LUFS
    float m_peakDb = -120.0f;      ///< the highest sample, dBFS
};

/**
 * @brief Measures a stereo signal.
 * @param[in] L       left
 * @param[in] R       right
 * @param[in] n       samples
 * @param[in] rate    sample rate
 * @param[in] skip    samples at the start left out (a warm-up)
 * @return the loudness
 */
LoudnessResult measureLoudness( const float *L, const float *R, size_t n, double rate, size_t skip = 0 );

}   // namespace granular
