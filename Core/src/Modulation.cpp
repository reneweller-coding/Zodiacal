/**
 * @file Modulation.cpp
 * @brief The modulation sources and the matrix's text (Modulation.h).
 * @author Rene Weller
 */
#include "granular/Modulation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace granular
{

const char *const ModSourceNames[NumModSources] = {
    "Off",      "LFO 1",    "LFO 2",    "LFO 3",      "LFO 4",      "Env 1",      "Env 2",     "Macro 1",
    "Macro 2",  "Macro 3",  "Macro 4",  "Mod Wheel",  "Pressure",   "Velocity",   "Random",    "Lorenz X",
    "Lorenz Y", "Lorenz Z", "Roessler X", "Roessler Y", "Roessler Z", "Kura 1",   "Kura 2",    "Kura 3",
    "Kura 4",   "Cascade",  "Root Age", "Chord",      "Note",       "Grains",     "Loudness",  "Heard Brightness",
};
const char *const ModSourceTokens[NumModSources] = {
    "off",      "lfo1",     "lfo2",     "lfo3",      "lfo4",      "env1",      "env2",     "macro1",
    "macro2",   "macro3",   "macro4",   "wheel",     "pressure",  "velocity",  "random",   "lorenz_x",
    "lorenz_y", "lorenz_z", "rossler_x", "rossler_y", "rossler_z", "kura1",    "kura2",    "kura3",
    "kura4",    "cascade",  "root_age", "chord",     "note",      "grains",    "loudness", "heard_bright",
};
const char *const LfoShapeNames[NumLfoShapes] = { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random", "Steps" };
const char *const EnvShapeNames[NumEnvShapes] = { "Swell",  "Pulse",   "Bloom",   "Flicker",
                                                  "Wobble", "Rise In", "Fall In", "Saw Up" };

namespace
{
constexpr float Edge = 0.07f;   ///< share of a cycle the square's and the saws' edges take

/** @brief A point of a phrase shape: its time (seconds as written), its level and the curve to it. */
struct EnvPoint
{
    float m_time;           ///< seconds as written
    float m_level;          ///< the level there
    float m_curve = 0.0f;   ///< the bend towards it: positive slow start, negative fast start
};

/** @brief A phrase shape: points, and a loop between two of them (-1: none). */
struct EnvShape
{
    EnvPoint m_p[10];            ///< the points
    int      m_count = 0;        ///< how many
    int      m_loopStart = -1;   ///< the loop's first point
    int      m_loopEnd = -1;     ///< and its last
};

/**
 * @brief A shape from its points.
 * @param[in] points     the points
 * @param[in] n          how many
 * @param[in] loopStart  the loop's first point, -1 none
 * @param[in] loopEnd    the loop's last point
 * @return the shape
 */
EnvShape shape( const EnvPoint *points, int n, int loopStart, int loopEnd )
{
    EnvShape s;
    for ( int i = 0; i < n && i < 10; ++i ) s.m_p[s.m_count++] = points[i];
    s.m_loopStart = loopStart;
    s.m_loopEnd = loopEnd;
    return s;
}

/** @brief The family's phrase shapes (Empyrean's Shapes.cpp), in the order of EnvShapeNames. */
struct Shapes
{
    EnvShape m_s[NumEnvShapes];   ///< the shapes

    Shapes()
    {
        const EnvPoint swell[] = { { 0, 0 }, { 1, 0.146f }, { 2, 0.5f }, { 3, 0.854f }, { 4, 1 },
                                   { 5, 0.854f }, { 6, 0.5f }, { 7, 0.146f }, { 8, 0 } };
        const EnvPoint pulse[] = { { 0, 0 }, { 0.25f, 1, -0.5f }, { 4, 0, -0.6f } };
        const EnvPoint bloom[] = { { 0, 0 }, { 3, 1, 0.3f }, { 6, 0.4f }, { 9, 1 }, { 13, 0, -0.5f } };
        const EnvPoint flicker[] = { { 0, 0.2f }, { 0.4f, 1 }, { 0.9f, 0.35f }, { 1.5f, 0.8f }, { 2.1f, 0.15f }, { 3, 0.2f } };
        const EnvPoint wobble[] = { { 0, 0 }, { 2, 1 }, { 6, -1 }, { 8, 0 } };
        const EnvPoint riseIn[] = { { 0, -1 }, { 12, 0, -0.4f } };
        const EnvPoint fallIn[] = { { 0, 1 }, { 12, 0, -0.4f } };
        const EnvPoint sawUp[] = { { 0, 0 }, { 4, 1 }, { 4.02f, 0 } };
        m_s[0] = shape( swell, 9, 0, 8 );
        m_s[1] = shape( pulse, 3, 0, 2 );
        m_s[2] = shape( bloom, 5, 1, 3 );
        m_s[3] = shape( flicker, 6, 0, 5 );
        m_s[4] = shape( wobble, 4, 0, 3 );
        m_s[5] = shape( riseIn, 2, -1, -1 );
        m_s[6] = shape( fallIn, 2, -1, -1 );
        m_s[7] = shape( sawUp, 3, 0, 2 );
    }
};

/** @return the shapes, made once */
const Shapes &shapes()
{
    static const Shapes s;
    return s;
}

/**
 * @brief A shape's course at a time: its start, then its loop for ever, or its last level.
 * @param[in] s    the shape
 * @param[in] tau  seconds of shape time
 * @return the level
 */
float shapeAt( const EnvShape &s, double tau )
{
    const int n = s.m_count;
    if ( n <= 0 ) return 0.0f;
    const bool loop = s.m_loopStart >= 0 && s.m_loopEnd > s.m_loopStart && s.m_loopEnd < n;
    if ( loop )
    {
        const double t0 = s.m_p[s.m_loopStart].m_time, len = s.m_p[s.m_loopEnd].m_time - t0;
        if ( len > 0.0 && tau >= t0 ) tau = t0 + std::fmod( tau - t0, len );
    }
    if ( tau <= s.m_p[0].m_time ) return s.m_p[0].m_level;
    const int last = loop ? s.m_loopEnd : n - 1;
    if ( tau >= s.m_p[last].m_time ) return s.m_p[last].m_level;
    int i = 0;
    while ( i + 1 < last && s.m_p[i + 1].m_time <= tau ) ++i;
    const double span = s.m_p[i + 1].m_time - s.m_p[i].m_time;
    float        x = span > 0.0 ? static_cast<float>( ( tau - s.m_p[i].m_time ) / span ) : 1.0f;
    const float  c = s.m_p[i + 1].m_curve;
    if ( c > 0.001f )
        x = std::pow( x, 1.0f + 5.0f * c );
    else if ( c < -0.001f )
        x = 1.0f - std::pow( 1.0f - x, 1.0f - 5.0f * c );
    return s.m_p[i].m_level + ( s.m_p[i + 1].m_level - s.m_p[i].m_level ) * x;
}

/**
 * @brief A Gaussian number.
 * @param[in,out] rng  the dice
 * @return mean 0, deviation 1
 */
float gauss( Rng &rng )
{
    const float u1 = std::max( rng.uniform(), 1e-7f ), u2 = rng.uniform();
    return std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( 6.2831853f * u2 );
}

/**
 * @brief A smooth random walk: an Ornstein-Uhlenbeck process of unit variance, then a one-pole at the same rate.
 * @param[in,out] walk    the walk
 * @param[in,out] smooth  the smoothed walk
 * @param[in]     rate    Hz
 * @param[in]     dt      seconds
 * @param[in,out] rng     the dice
 */
void drift( float &walk, float &smooth, float rate, float dt, Rng &rng )
{
    const float a = std::exp( -6.2831853f * rate * dt );
    walk = a * walk + std::sqrt( std::max( 0.0f, 1.0f - a * a ) ) * gauss( rng );
    smooth += ( 1.0f - a ) * ( walk - smooth );
}

/**
 * @brief A source by its token.
 * @param[in] token  "lfo1" ...
 * @return the source, OFF when unknown
 */
ModSourceE sourceByToken( const std::string &token )
{
    for ( int i = 0; i < NumModSources; ++i )
        if ( token == ModSourceTokens[i] ) return static_cast<ModSourceE>( i );
    return ModSourceE::OFF;
}
}   // namespace

bool isUnipolarSource( ModSourceE s )
{
    switch ( s )
    {
    case ModSourceE::ENV1:
    case ModSourceE::ENV2:
    case ModSourceE::MACRO1:
    case ModSourceE::MACRO2:
    case ModSourceE::MACRO3:
    case ModSourceE::MACRO4:
    case ModSourceE::MOD_WHEEL:
    case ModSourceE::PRESSURE:
    case ModSourceE::VELOCITY:
    case ModSourceE::CASCADE:
    case ModSourceE::ROOT_AGE:
    case ModSourceE::CHORD:
    case ModSourceE::NOTE:
    case ModSourceE::GRAINS:
    case ModSourceE::LOUDNESS:
    case ModSourceE::HEARD_BRIGHT: return true;
    default: return false;
    }
}

bool isModTarget( ParamIdE id )
{
    const int i = static_cast<int>( id );
    if ( i < 0 || i >= NumParams ) return false;
    const ParamDesc &d = paramDesc( id );
    return d.m_kind == ParamKindE::FLOAT && !d.m_integer;
}

std::string modRowsToText( const ModRow *rows, int n )
{
    std::string out;
    char        buf[160];
    for ( int i = 0; i < n; ++i )
    {
        const ModRow &r = rows[i];
        if ( r.m_source == ModSourceE::OFF || r.m_target < 0 || r.m_target >= NumParams ) continue;
        std::snprintf( buf, sizeof( buf ), "%s>%s:%.3g", ModSourceTokens[static_cast<int>( r.m_source )],
                       paramDesc( static_cast<ParamIdE>( r.m_target ) ).m_key, r.m_depth );
        if ( !out.empty() ) out += ';';
        out += buf;
        if ( r.m_via != ModSourceE::OFF )
        {
            out += '*';
            out += ModSourceTokens[static_cast<int>( r.m_via )];
        }
    }
    return out;
}

int modRowsFromText( const std::string &text, ModRow *rows, int n )
{
    for ( int i = 0; i < n; ++i ) rows[i] = ModRow{};
    int    count = 0;
    size_t at = 0;
    while ( at < text.size() && count < n )
    {
        size_t end = text.find( ';', at );
        if ( end == std::string::npos ) end = text.size();
        std::string item = text.substr( at, end - at );
        at = end + 1;
        item.erase( std::remove_if( item.begin(), item.end(), []( unsigned char c ) { return c == ' ' || c == '\t'; } ),
                    item.end() );
        const size_t gt = item.find( '>' ), colon = item.find( ':' );
        if ( gt == std::string::npos || colon == std::string::npos || colon < gt ) continue;
        const size_t     star = item.find( '*', colon );
        ModRow           r;
        r.m_source = sourceByToken( item.substr( 0, gt ) );
        const ParamIdE t = paramByKey( item.substr( gt + 1, colon - gt - 1 ).c_str() );
        r.m_target = t == ParamIdE::COUNT || !isModTarget( t ) ? -1 : static_cast<int>( t );
        r.m_depth = std::clamp( static_cast<float>( std::atof( item.c_str() + colon + 1 ) ), -1.0f, 1.0f );
        if ( star != std::string::npos ) r.m_via = sourceByToken( item.substr( star + 1 ) );
        if ( r.m_source == ModSourceE::OFF || r.m_target < 0 ) continue;
        rows[count++] = r;
    }
    return count;
}

void Modulators::reset( std::uint64_t seed )
{
    m_rng.seed( seed ^ 0x6D0D51A7E5ull );
    for ( int i = 0; i < 4; ++i )
    {
        m_phase[i] = m_rng.uniform();
        m_walk[i] = m_walkSmooth[i] = 0.0f;
        m_stepFrom[i] = m_stepTo[i] = m_rng.bipolar();
    }
    m_slow = m_slowSmooth = 0.0f;
    m_envTime = 0.0;
    m_lorenz[0] = 0.1 + 0.1 * m_rng.uniform();
    m_lorenz[1] = 0.0;
    m_lorenz[2] = 20.0;
    m_rossler[0] = 1.0 + m_rng.uniform();
    m_rossler[1] = m_rossler[2] = 0.0;
    for ( int i = 0; i < 4; ++i ) m_kura[i] = 6.2831853 * m_rng.uniform();
    m_chord = 0.0f;
    m_heardDb = -70.0f;
    m_heardBright = 0.0f;
    std::fill( std::begin( m_values ), std::end( m_values ), 0.0f );
}

float Modulators::lfo( int i, int shapeIndex ) const
{
    const double p = m_phase[i];
    switch ( shapeIndex )
    {
    case 0: return static_cast<float>( std::sin( 6.283185307179586 * p ) );
    case 1: return static_cast<float>( 1.0 - 4.0 * std::fabs( p - 0.5 ) );
    case 2: return p < 1.0 - Edge ? static_cast<float>( -1.0 + 2.0 * p / ( 1.0 - Edge ) )
                                  : static_cast<float>( 1.0 - 2.0 * ( p - ( 1.0 - Edge ) ) / Edge );
    case 3: return -lfo( i, 2 );
    case 4:
    {   // a square whose edges take 7 % of the cycle, as cosine ramps
        if ( p < 0.5 - Edge / 2 && p >= Edge / 2 ) return 1.0f;
        if ( p >= 0.5 + Edge / 2 && p < 1.0 - Edge / 2 ) return -1.0f;
        const double q = p < Edge / 2 ? p + 1.0 : p;   // the rising edge round 1.0
        const double x = q >= 1.0 - Edge / 2 ? ( q - ( 1.0 - Edge / 2 ) ) / Edge : ( q - ( 0.5 - Edge / 2 ) ) / Edge;
        const float  c = static_cast<float>( 0.5 - 0.5 * std::cos( 3.141592653589793 * x ) );
        return q >= 1.0 - Edge / 2 ? -1.0f + 2.0f * c : 1.0f - 2.0f * c;
    }
    case 5: return std::clamp( m_walkSmooth[i] * 1.6f, -1.0f, 1.0f );
    case 6:
    {   // a new step every cycle, glided over the first 7 % of it
        const float x = static_cast<float>( std::min( 1.0, p / Edge ) );
        const float c = 0.5f - 0.5f * std::cos( 3.1415927f * x );
        return m_stepFrom[i] + ( m_stepTo[i] - m_stepFrom[i] ) * c;
    }
    default: return 0.0f;
    }
}

void Modulators::advance( float dt, const ModInputs &in )
{
    // the LFOs
    for ( int i = 0; i < 4; ++i )
    {
        const double rate = std::max( 0.0f, in.m_lfoRate[i] );
        double       p = m_phase[i] + rate * dt;
        if ( p >= 1.0 )
        {
            p -= std::floor( p );
            m_stepFrom[i] = lfo( i, 6 );
            m_stepTo[i] = m_rng.bipolar();
        }
        m_phase[i] = p;
        drift( m_walk[i], m_walkSmooth[i], static_cast<float>( rate ), dt, m_rng );
        m_values[static_cast<int>( ModSourceE::LFO1 ) + i] = lfo( i, std::clamp( in.m_lfoShape[i], 0, NumLfoShapes - 1 ) );
    }
    // the phrase envelopes
    if ( in.m_phraseStart ) m_envTime = 0.0;
    m_envTime += dt;
    for ( int e = 0; e < 2; ++e )
        m_values[static_cast<int>( ModSourceE::ENV1 ) + e] =
            shapeAt( shapes().m_s[std::clamp( in.m_envShape[e], 0, NumEnvShapes - 1 )], m_envTime * in.m_envRate[e] );
    for ( int k = 0; k < 4; ++k ) m_values[static_cast<int>( ModSourceE::MACRO1 ) + k] = std::clamp( in.m_macro[k], 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::MOD_WHEEL )] = std::clamp( in.m_wheel, 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::PRESSURE )] = std::clamp( in.m_pressure, 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::VELOCITY )] = std::clamp( in.m_velocity, 0.0f, 1.0f );
    // the slow random: a minute or so per swing
    drift( m_slow, m_slowSmooth, 1.0f / 60.0f, dt, m_rng );
    m_values[static_cast<int>( ModSourceE::RANDOM )] = std::clamp( m_slowSmooth * 1.6f, -1.0f, 1.0f );

    // the attractors, at a speed that turns them about once per Chaos period
    const double period = std::max( 5.0f, in.m_chaosPeriod );
    {
        const double total = dt * 6.0 / period;
        const int    steps = std::max( 1, static_cast<int>( std::ceil( total / 0.004 ) ) );
        const double h = total / steps;
        for ( int s = 0; s < steps; ++s )
        {
            double &x = m_lorenz[0], &y = m_lorenz[1], &z = m_lorenz[2];
            const double dx = 10.0 * ( y - x ), dy = x * ( 28.0 - z ) - y, dz = x * y - 8.0 / 3.0 * z;
            x += h * dx;
            y += h * dy;
            z += h * dz;
        }
    }
    {
        const double total = dt * 6.2831853 / period * 6.0;
        const int    steps = std::max( 1, static_cast<int>( std::ceil( total / 0.01 ) ) );
        const double h = total / steps;
        for ( int s = 0; s < steps; ++s )
        {
            double &x = m_rossler[0], &y = m_rossler[1], &z = m_rossler[2];
            const double dx = -y - z, dy = x + 0.2 * y, dz = 0.2 + z * ( x - 5.7 );
            x += h * dx;
            y += h * dy;
            z += h * dz;
        }
    }
    auto clamp1 = []( double v ) { return static_cast<float>( std::clamp( v, -1.0, 1.0 ) ); };
    m_values[static_cast<int>( ModSourceE::LORENZ_X )] = clamp1( m_lorenz[0] / 20.0 );
    m_values[static_cast<int>( ModSourceE::LORENZ_Y )] = clamp1( m_lorenz[1] / 27.0 );
    m_values[static_cast<int>( ModSourceE::LORENZ_Z )] = clamp1( ( m_lorenz[2] - 25.0 ) / 20.0 );
    m_values[static_cast<int>( ModSourceE::ROSSLER_X )] = clamp1( m_rossler[0] / 11.0 );
    m_values[static_cast<int>( ModSourceE::ROSSLER_Y )] = clamp1( m_rossler[1] / 11.0 );
    m_values[static_cast<int>( ModSourceE::ROSSLER_Z )] = clamp1( m_rossler[2] / 10.0 - 1.0 );
    // the Kuramoto bank: natural periods 23, 31, 41, 53 s at a Chaos period of 120 s
    {
        static const double Periods[4] = { 23.0, 31.0, 41.0, 53.0 };
        double              w[4], next[4];
        for ( int i = 0; i < 4; ++i ) w[i] = 6.283185307179586 / ( Periods[i] * period / 120.0 );
        const double k = std::clamp( in.m_coupling, 0.0f, 1.0f ) * 1.5 * w[0];
        for ( int i = 0; i < 4; ++i )
        {
            double pull = 0.0;
            for ( int j = 0; j < 4; ++j ) pull += std::sin( m_kura[j] - m_kura[i] );
            next[i] = m_kura[i] + dt * ( w[i] + k * pull / 4.0 );
        }
        for ( int i = 0; i < 4; ++i )
        {
            m_kura[i] = std::fmod( next[i], 6.283185307179586 );
            m_values[static_cast<int>( ModSourceE::KURA1 ) + i] = static_cast<float>( std::sin( m_kura[i] ) );
        }
    }
    m_values[static_cast<int>( ModSourceE::CASCADE )] = std::clamp( in.m_excitation, 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::ROOT_AGE )] = std::clamp( in.m_rootAge / 600.0f, 0.0f, 1.0f );
    m_chord = in.m_chordChanged ? 1.0f : m_chord * std::exp( -dt / std::max( 0.5f, in.m_chordFade ) );
    m_values[static_cast<int>( ModSourceE::CHORD )] = m_chord;
    m_values[static_cast<int>( ModSourceE::NOTE )] = std::clamp( in.m_note, 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::GRAINS )] =
        std::clamp( std::log10( std::max( 1.0f, in.m_births ) ) / 5.0f, 0.0f, 1.0f );
    m_heardDb += ( 1.0f - std::exp( -dt / 0.33f ) ) * ( std::max( in.m_heardDb, -70.0f ) - m_heardDb );
    m_heardBright += ( 1.0f - std::exp( -dt / 0.5f ) ) * ( in.m_heardBright - m_heardBright );
    m_values[static_cast<int>( ModSourceE::LOUDNESS )] = std::clamp( ( m_heardDb + 70.0f ) / 60.0f, 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::HEARD_BRIGHT )] = std::clamp( m_heardBright, 0.0f, 1.0f );
}

}   // namespace granular
