/**
 * @file Loudness.cpp
 * @brief BS.1770 loudness (Loudness.h).
 * @author Rene Weller
 */
#include "granular/Loudness.h"
#include "granular/Constants.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace granular
{
namespace
{
/** @brief A biquad, direct form I. */
struct Biquad
{
    double b0 = 1;   ///< feed-forward 0
    double b1 = 0;   ///< feed-forward 1
    double b2 = 0;   ///< feed-forward 2
    double a1 = 0;   ///< feedback 1 (a0 = 1)
    double a2 = 0;   ///< feedback 2
    double x1 = 0;   ///< the last input
    double x2 = 0;   ///< the one before
    double y1 = 0;   ///< the last output
    double y2 = 0;   ///< the one before

    /**
     * @brief One sample.
     * @param[in] x  in
     * @return out
     */
    double run( double x )
    {
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

/**
 * @brief The K-weighting's two stages at a rate (the coefficients of BS.1770 re-derived for any rate, as libebur128).
 * @param[in]  rate   sample rate
 * @param[out] shelf  the high shelf
 * @param[out] hp     the high pass
 */
void kWeighting( double rate, Biquad &shelf, Biquad &hp )
{
    const double pi = PiD;
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;   // constant: BS.1770's own
        const double K = std::tan( pi * f0 / rate ), Vh = std::pow( 10.0, G / 20.0 ), Vb = std::pow( Vh, 0.4996667741545416 );
        const double a0 = 1.0 + K / Q + K * K;
        shelf.b0 = ( Vh + Vb * K / Q + K * K ) / a0;
        shelf.b1 = 2.0 * ( K * K - Vh ) / a0;
        shelf.b2 = ( Vh - Vb * K / Q + K * K ) / a0;
        shelf.a1 = 2.0 * ( K * K - 1.0 ) / a0;
        shelf.a2 = ( 1.0 - K / Q + K * K ) / a0;
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan( pi * f0 / rate );
        const double a0 = 1.0 + K / Q + K * K;
        hp.b0 = 1.0;
        hp.b1 = -2.0;
        hp.b2 = 1.0;
        hp.a1 = 2.0 * ( K * K - 1.0 ) / a0;
        hp.a2 = ( 1.0 - K / Q + K * K ) / a0;
    }
}
}   // namespace

LoudnessResult measureLoudness( const float *L, const float *R, size_t n, double rate, size_t skip )
{
    LoudnessResult res;
    if ( n <= skip ) return res;
    Biquad s[2], h[2];
    kWeighting( rate, s[0], h[0] );
    kWeighting( rate, s[1], h[1] );
    // the weighted power in 100 ms steps
    const size_t        step = static_cast<size_t>( rate / 10.0 );
    std::vector<double> blocks;
    double              acc = 0.0, peak = 0.0;
    size_t              inBlock = 0;
    for ( size_t i = 0; i < n; ++i )
    {
        const double l = h[0].run( s[0].run( L[i] ) ), r = h[1].run( s[1].run( R[i] ) );
        if ( i < skip ) continue;
        peak = std::max( { peak, std::fabs( static_cast<double>( L[i] ) ), std::fabs( static_cast<double>( R[i] ) ) } );
        acc += l * l + r * r;
        if ( ++inBlock == step )
        {
            blocks.push_back( acc / static_cast<double>( step ) );
            acc = 0.0;
            inBlock = 0;
        }
    }
    auto lufs = []( double p ) { return p > 0.0 ? -0.691 + 10.0 * std::log10( p ) : -120.0; };
    res.m_peakDb = peak > 0.0 ? static_cast<float>( 20.0 * std::log10( peak ) ) : -120.0f;
    // short-term: 3 s (30 steps); the loudest
    double best = -120.0;
    for ( size_t i = 0; i + 30 <= blocks.size(); ++i )
    {
        double p = 0.0;
        for ( size_t k = 0; k < 30; ++k ) p += blocks[i + k];
        best = std::max( best, lufs( p / 30.0 ) );
    }
    if ( blocks.size() < 30 && !blocks.empty() )
    {
        double p = 0.0;
        for ( double b : blocks ) p += b;
        best = lufs( p / static_cast<double>( blocks.size() ) );
    }
    res.m_loudest3s = static_cast<float>( best );
    // integrated: 400 ms blocks (4 steps, 75 % overlap), the absolute gate at -70, the relative at -10 LU
    std::vector<double> gated;
    for ( size_t i = 0; i + 4 <= blocks.size(); ++i )
    {
        const double p = ( blocks[i] + blocks[i + 1] + blocks[i + 2] + blocks[i + 3] ) / 4.0;
        if ( lufs( p ) > -70.0 ) gated.push_back( p );
    }
    if ( !gated.empty() )
    {
        double mean = 0.0;
        for ( double p : gated ) mean += p;
        mean /= static_cast<double>( gated.size() );
        const double rel = lufs( mean ) - 10.0;
        double       sum = 0.0;
        size_t       count = 0;
        for ( double p : gated )
            if ( lufs( p ) > rel )
            {
                sum += p;
                ++count;
            }
        if ( count > 0 ) res.m_integrated = static_cast<float>( lufs( sum / static_cast<double>( count ) ) );
    }
    return res;
}

}   // namespace granular
