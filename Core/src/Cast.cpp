/**
 * @file Cast.cpp
 * @brief The cast: the guests' parameters, the pools, and who plays which note (Cast.h).
 * @author Rene Weller
 */
#include "granular/Cast.h"

#include "granular/PresetMap.h"
#include "granular/Presets.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace granular
{

bool isGuestParam( ParamIdE id )
{
    switch ( id )
    {
    case ParamIdE::DENSITY:
    case ParamIdE::LENGTH:
    case ParamIdE::LENGTH_JITTER:
    case ParamIdE::SHAPE:
    case ParamIdE::FLAT:
    case ParamIdE::REVERSE:
    case ParamIdE::COHERENCE:
    case ParamIdE::SCAN:
    case ParamIdE::SPRAY:
    case ParamIdE::HARMONY:
    case ParamIdE::CHORD:
    case ParamIdE::SHIFT:
    case ParamIdE::REGISTER:
    case ParamIdE::BRIGHT:
    case ParamIdE::NOISE:
    case ParamIdE::FOCUS:
    case ParamIdE::VARIETY:
    case ParamIdE::DETUNE:
    case ParamIdE::OCTAVES:
    case ParamIdE::SWARM:
    case ParamIdE::SWARM_RATE:
    case ParamIdE::WIDTH:
    case ParamIdE::SOURCE_WIDTH:
    case ParamIdE::BURST:
    case ParamIdE::PULSE:
    case ParamIdE::CALM: return true;
    default: return false;
    }
}

int mapCastPool( int preset, int *out )
{
    const int n = std::min( presetMapSize(), numPresets() );
    if ( preset < 0 || preset >= n ) return 0;
    float x0 = 0.0f, y0 = 0.0f;
    presetMapPosition( preset, x0, y0 );
    std::vector<std::pair<float, int>> d;
    d.reserve( static_cast<size_t>( n ) );
    for ( int i = 0; i < n; ++i )
    {
        if ( i == preset ) continue;
        float x = 0.0f, y = 0.0f;
        presetMapPosition( i, x, y );
        d.emplace_back( ( x - x0 ) * ( x - x0 ) + ( y - y0 ) * ( y - y0 ), i );
    }
    std::sort( d.begin(), d.end() );
    int got = 0;
    for ( const int rank : { 3, 8, 16 } )
        if ( rank - 1 < static_cast<int>( d.size() ) ) out[got++] = d[static_cast<size_t>( rank - 1 )].second;
    return got;
}

int journeyCastPool( const std::vector<std::string> &steps, int step, int *out )
{
    const int n = static_cast<int>( steps.size() );
    if ( n < 2 || step < 0 || step >= n ) return 0;
    const int home = findPreset( steps[static_cast<size_t>( step )] );
    int       got = 0;
    // the next, the one before, the one after next, the one before that, ...
    for ( int k = 1; k < n && got < MaxGuests; ++k )
        for ( const int dir : { 1, -1 } )
        {
            if ( got >= MaxGuests || ( dir < 0 && 2 * k > n ) ) continue;
            const int i = findPreset( steps[static_cast<size_t>( ( ( step + dir * k ) % n + n ) % n )] );
            if ( i < 0 || i == home || std::find( out, out + got, i ) != out + got ) continue;
            out[got++] = i;
        }
    return got;
}

std::vector<CastGuest> castGuests( int home, const int *presets, int n )
{
    std::vector<CastGuest> out;
    static_cast<void>( home );   // its level is the guests' reference, and they play at it (below)
    for ( int k = 0; k < n && static_cast<int>( out.size() ) < MaxGuests; ++k )
    {
        CastGuest g;
        if ( !presetValues( presets[k], g.m_values ) ) continue;
        g.m_name = factoryPreset( presets[k] ).m_name;
        // The bank's Master levels a whole preset -- its hall, its echoes, its floor -- not its grains, which the corpus
        // already brings to one level per unit. Measured 27.11.2026 (Cloud Bowl, each guest alone inside the home,
        // 60 s after 20): with the Masters' difference the guests stood 2.1 .. 3.3 LU over home, without it 2.1 .. -0.2
        // LU. So a guest's notes play at home's level; Guest Level moves them all.
        g.m_levelDb = 0.0f;
        out.push_back( std::move( g ) );
    }
    return out;
}

void CastDirector::reset( std::uint64_t seed )
{
    m_rng.seed( seed );
    m_a = m_b = 0;
    m_piece = -1;
    m_changes = 0;
    m_aWaits = false;
}

/**
 * @brief A guest that can play, other than two sounds, drawn evenly.
 * @param[in] ready  bit k: guest place k can play
 * @param[in] notA   a sound it must not be
 * @param[in] notB   another
 * @return the guest's place, 0 when none is left
 */
int CastDirector::pick( unsigned ready, int notA, int notB )
{
    int can[MaxGuests], n = 0;
    for ( int k = 1; k <= MaxGuests; ++k )
        if ( ( ready >> k & 1u ) && k != notA && k != notB ) can[n++] = k;
    return n == 0 ? 0 : can[m_rng.below( n )];
}

void CastDirector::step( int pieces, bool perPiece, unsigned ready, float phase, int sections )
{
    if ( m_a > 0 && !( ready >> m_a & 1u ) ) m_a = 0;   // a guest whose place was given away
    if ( m_b > 0 && !( ready >> m_b & 1u ) ) m_b = 0;
    if ( ready == 0 )
    {
        m_piece = pieces;
        return;
    }
    if ( !perPiece )
    {   // the opening's cast: home and the first guest
        m_a = 0;
        int first = 0;
        for ( int k = MaxGuests; k >= 1; --k )
            if ( ready >> k & 1u ) first = k;
        m_b = first;
        m_piece = pieces;
        return;
    }
    if ( pieces == m_piece && m_aWaits && phase >= m_aAt )
    {   // A changes sides in the piece's middle, not where it begins (27.11.2026): the two sounds never end together
        m_aWaits = false;
        if ( m_a == 0 )
        {
            const int a = pick( ready, m_b, 0 );
            if ( a > 0 ) m_a = a;
        }
        else
            m_a = 0;
    }
    if ( m_piece > 0 && pieces != m_piece && m_b > 0 )
    {   // a new piece (not the first: the frame counts it from 0 to 1 at its start): B another guest; A stays one time
        // in two, else it changes sides somewhere between 30 and 70 % of the piece (above)
        const int b = pick( ready, m_a, m_b );
        if ( b > 0 ) m_b = b;
        m_aWaits = m_rng.uniform() < 0.5f;
        m_aAt = 0.3f + 0.4f * m_rng.uniform();
        ++m_changes;
    }
    else if ( pieces == m_piece && sections != m_section && m_b > 0 )
    {   // a new section of the piece (M34, 30.11.2026): B another guest, A as it is
        const int b = pick( ready, m_a, m_b );
        if ( b > 0 ) m_b = b;
        ++m_changes;
    }
    m_section = sections;
    m_piece = pieces;
    if ( m_b == 0 )
    {   // the opening, or the pool arrived: B the first guest that is not A
        for ( int k = 1; k <= MaxGuests && m_b == 0; ++k )
            if ( ( ready >> k & 1u ) && k != m_a ) m_b = k;
    }
}

int CastDirector::choose( bool second, bool brain2On, int note, float split, float share, unsigned ready )
{
    if ( ready == 0 ) return 0;
    int s = 0;
    if ( m_rng.uniform() < share )
    {   // by register: under the split A, over it B; within two semitones of it a coin
        const float d = static_cast<float>( note ) - split;
        s = std::fabs( d ) <= 2.0f ? ( m_rng.uniform() < 0.5f ? m_a : m_b ) : d < 0.0f ? m_a : m_b;
    }
    else if ( !brain2On )
        s = m_rng.uniform() < 0.5f ? m_a : m_b;   // one conductor: a coin per note
    else
        s = second ? m_b : m_a;
    return s > 0 && ( ready >> s & 1u ) ? s : 0;
}

}   // namespace granular
