/**
 * @file Leveler.h
 * @brief The grains' leveler (13.11.2026; its knee and its five minutes, Phase 7.3): their level over two seconds
 *        ridden toward its own long average, so that a recording read from its strike into its decay does not swing the
 *        voices by 20 dB -- while the form, a swell of a few decibels over minutes, passes.
 *
 * Two followers of the grains' level in dB: a short one (2 s) and a long one whose window grows with what has been
 * heard, up to five minutes (begun at a fade-in's first quiet blocks, a fixed window ducked the music that followed for
 * minutes). Where the short one stands beyond the long one by more than the knee (3 dB), the excess is pressed by
 * 1 + 4 x amount to one, at most 10 dB either way; within the knee nothing moves. Silence -- 30 dB under the long one
 * -- is not lifted. Until Phase 7.3 the window was 90 s and there was no knee: a swell of 4 dB over two minutes came
 * out at 1.5 to 2 dB, and the long renders' loudness range stood under Robert Rich's.
 * @author Rene Weller
 */
#pragma once

#include <algorithm>
#include <cmath>

namespace granular
{

/** @brief The grains' level ridden toward its long average, beyond a knee. */
class GrainLeveler
{
public:
    static constexpr float ShortTau = 2.0f;    ///< the short follower, seconds
    static constexpr float LongTau = 300.0f;   ///< the long one's window at most (90 s until Phase 7.3)
    static constexpr float KneeDb = 3.0f;      ///< a deviation within this passes untouched (Phase 7.3)
    static constexpr float MaxDb = 10.0f;      ///< the most it rides up or down

    /** @brief Forgets everything: the next level heard starts both followers. */
    void reset()
    {
        m_short = m_long = m_heard = 0.0f;
        m_started = false;
    }

    /**
     * @brief One block heard; the gain the block should take.
     * @param[in] db      the grains' level in the block, dB (under -90: silence, not heard)
     * @param[in] blockS  the block's length, seconds
     * @param[in] amount  0 (off) .. 1
     * @return the gain in dB, -MaxDb .. MaxDb
     */
    float process( float db, float blockS, float amount )
    {
        if ( db > -90.0f )
        {
            if ( !m_started ) m_short = m_long = db;
            m_started = true;
            m_heard += blockS;
            m_short += ( 1.0f - std::exp( -blockS / ShortTau ) ) * ( db - m_short );
            const float tau = std::clamp( m_heard, ShortTau, LongTau );
            m_long += ( 1.0f - std::exp( -blockS / tau ) ) * ( db - m_long );
        }
        if ( !m_started || amount <= 0.0f ) return 0.0f;
        const float dev = m_short - m_long;
        const float over = std::copysign( std::max( std::fabs( dev ) - KneeDb, 0.0f ), dev );
        float       want = std::clamp( -over * ( 1.0f - 1.0f / ( 1.0f + 4.0f * amount ) ), -MaxDb, MaxDb );
        if ( m_short < m_long - 30.0f ) want = std::min( want, 0.0f );
        return want;
    }

private:
    float m_short = 0.0f;      ///< the level over two seconds, dB
    float m_long = 0.0f;       ///< over up to five minutes, dB
    float m_heard = 0.0f;      ///< seconds heard (the long window grows to it)
    bool  m_started = false;   ///< something was heard
};

}   // namespace granular
