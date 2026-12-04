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
    "Off",         "LFO 1",
    "LFO 2",       "LFO 3",
    "LFO 4",       "LFO 5",
    "LFO 6",       "LFO 7",
    "LFO 8",       "Env 1",
    "Env 2",       "Env 3",
    "Env 4",       "Env 5",
    "Env 6",       "Macro 1",
    "Macro 2",     "Macro 3",
    "Macro 4",     "Macro 5",
    "Macro 6",     "Macro 7",
    "Macro 8",     "Mod Wheel",
    "Pressure",    "Velocity",
    "Random",      "Random per Note",
    "Lorenz X",    "Lorenz Y",
    "Lorenz Z",    "Roessler X",
    "Roessler Y",  "Roessler Z",
    "Kura 1",      "Kura 2",
    "Kura 3",      "Kura 4",
    "Lenia 1",     "Lenia 2",
    "Lenia 3",     "Lenia 4",
    "Reservoir 1", "Reservoir 2",
    "Reservoir 3", "Reservoir 4",
    "Beat",        "Risset",
    "Night",       "Cascade",
    "Root Age",    "Chord",
    "Note",        "Voice Env",
    "Drop",        "Grains",
    "Loudness",    "Heard Brightness",
    "Distance",    "Centroid",
    "Flux",        "Roughness",
};
const char *const ModSourceTokens[NumModSources] = {
    "off",       "lfo1",         "lfo2",       "lfo3",        "lfo4",       "lfo5",       "lfo6",     "lfo7",
    "lfo8",      "env1",         "env2",       "env3",        "env4",       "env5",       "env6",     "macro1",
    "macro2",    "macro3",       "macro4",     "macro5",      "macro6",     "macro7",     "macro8",   "wheel",
    "pressure",  "velocity",     "random",     "random_note", "lorenz_x",   "lorenz_y",   "lorenz_z", "rossler_x",
    "rossler_y", "rossler_z",    "kura1",      "kura2",       "kura3",      "kura4",      "lenia1",   "lenia2",
    "lenia3",    "lenia4",       "reservoir1", "reservoir2",  "reservoir3", "reservoir4", "beat",     "risset",
    "night",     "cascade",      "root_age",   "chord",       "note",       "voice_env",  "drop",     "grains",
    "loudness",  "heard_bright", "distance",   "centroid",    "flux",       "roughness",
};
const char *const LfoShapeNames[NumLfoShapes] = { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random", "Steps" };
const char *const EnvShapeNames[NumEnvShapes] = { "Swell",  "Pulse",   "Bloom",   "Flicker",
                                                  "Wobble", "Rise In", "Fall In", "Saw Up" };
const char *const RissetWayNames[NumRissetWays] = { "Slower", "Quicker" };
// plan I phase 3 (04.12.2026): Noctuary's divisions (Clock.cpp), its LFO modes but Per Voice (Zodiacal's sources are
// the instrument's), its clock but MIDI
const char *const SyncDivNames[NumSyncDivs] = {
    "Free", "64 bars", "32 bars", "16 bars", "8 bars", "4 bars", "2 bars", "1 bar",  "1/2",  "1/2 T",
    "1/4",  "1/4 D",   "1/4 T",   "1/8",     "1/8 D",  "1/8 T",  "1/16",   "1/16 T", "1/32",
};
const double SyncBeats[NumSyncDivs] = {
    0.0, 256.0, 128.0,     64.0, 32.0, 16.0,      8.0,  4.0,       2.0,   4.0 / 3.0,
    1.0, 1.5,   2.0 / 3.0, 0.5,  0.75, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125,
};
const char *const LfoModeNames[NumLfoModes] = { "Global", "Retrigger" };
const char *const ClockSourceNames[NumClockSources] = { "Internal", "Host" };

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
        const EnvPoint sawUp[] = { { 0, 0 }, { 3.72f, 1 }, { 4, 0 } };   // back over 7 %, not 0.5 (29.11.2026)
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
    const int i = static_cast<int>( s );
    if ( i >= static_cast<int>( ModSourceE::ENV1 ) && i <= static_cast<int>( ModSourceE::MACRO8 ) ) return true;
    if ( i >= static_cast<int>( ModSourceE::LENIA1 ) && i <= static_cast<int>( ModSourceE::LENIA4 ) ) return true;
    switch ( s )
    {
    case ModSourceE::MOD_WHEEL:
    case ModSourceE::PRESSURE:
    case ModSourceE::VELOCITY:
    case ModSourceE::RISSET:
    case ModSourceE::NIGHT:
    case ModSourceE::CASCADE:
    case ModSourceE::ROOT_AGE:
    case ModSourceE::CHORD:
    case ModSourceE::NOTE:
    case ModSourceE::VOICE_ENV:
    case ModSourceE::DROP:
    case ModSourceE::GRAINS:
    case ModSourceE::LOUDNESS:
    case ModSourceE::HEARD_BRIGHT:
    case ModSourceE::DISTANCE:
    case ModSourceE::CENTROID:
    case ModSourceE::FLUX:
    case ModSourceE::ROUGHNESS: return true;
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
    for ( int i = 0; i < NumLfos; ++i )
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
    m_chord = m_drop = 0.0f;
    m_heardDb = -70.0f;
    m_heardBright = 0.0f;
    for ( float &h : m_heard ) h = 0.0f;
    m_heard[0] = 0.5f;
    m_beatHz = m_beatPhase = 0.0f;
    std::fill( std::begin( m_values ), std::end( m_values ), 0.0f );
    // Lenia (Noctuary's and Empyrean's): the ring kernel, a seeded field, twenty generations at the default growth
    m_leniaRng.seed( 0x1E51Aull );
    {
        constexpr int R = LeniaRadius, K = 2 * R + 1;
        float         sum = 0.0f;
        for ( int dy = -R; dy <= R; ++dy )
            for ( int dx = -R; dx <= R; ++dx )
            {
                const float r = std::sqrt( static_cast<float>( dx * dx + dy * dy ) ) / static_cast<float>( R );
                const float d = ( r - 0.5f ) / 0.15f;
                const float k = r <= 1.0f ? std::exp( -0.5f * d * d ) : 0.0f;
                m_leniaKernel[( dy + R ) * K + ( dx + R )] = k;
                sum += k;
            }
        for ( float &k : m_leniaKernel ) k /= sum;
    }
    seedLenia();
    m_leniaRowAcc = 0.0f;
    for ( int k = 0; k < 4; ++k ) m_leniaTarget[k] = m_leniaOut[k] = 0.0f;
    for ( int g = 0; g < 20; ++g ) stepLenia( 1.0f, 1.0f, 0.15f );
    for ( int k = 0; k < 4; ++k ) m_leniaOut[k] = m_leniaTarget[k];
    // the reservoir (Empyrean's, on the CPU with 256 neurons): the coupling uniform in +-sqrt(3/N) (unit spectral
    // radius, scaled by Chaos as it runs), the inputs' and the readouts' weights in +-1, a small bias, a small start
    {
        Rng r;
        r.seed( 0x52455330ull );
        const float a = std::sqrt( 3.0f / static_cast<float>( ResN ) );
        m_resW.assign( static_cast<size_t>( ResN ) * ResN, 0.0f );
        m_resIn.assign( static_cast<size_t>( ResN ) * ResInputs, 0.0f );
        m_resOut.assign( static_cast<size_t>( 4 ) * ResN, 0.0f );
        for ( float &w : m_resW ) w = a * r.bipolar();
        for ( float &w : m_resIn ) w = r.bipolar();
        for ( float &w : m_resOut ) w = r.bipolar();
        for ( float &b : m_resBias ) b = 0.1f * r.bipolar();
        for ( int i = 0; i < ResN; ++i ) m_resX[0][i] = m_resX[1][i] = 0.1f * r.bipolar();
        m_resCur = 0;
        for ( int k = 0; k < ResInputs; ++k ) m_resMean[k] = m_resVar[k] = 0.0f;
        m_resStarted = false;
    }
    m_rissetPhase = 0.0;
    m_rissetU = 0.0f;
}

void Modulators::seedLenia()
{
    constexpr int S = LeniaSize;
    for ( float &v : m_lenia ) v = 0.0f;
    for ( int b = 0; b < 3; ++b )
    {
        const float cx = m_leniaRng.uniform() * S, cy = m_leniaRng.uniform() * S;
        const float rad = 2.5f + 2.5f * m_leniaRng.uniform();
        const float peak = 0.6f + 0.4f * m_leniaRng.uniform();
        for ( int y = 0; y < S; ++y )
            for ( int x = 0; x < S; ++x )
            {
                float dx = std::fabs( static_cast<float>( x ) - cx ), dy = std::fabs( static_cast<float>( y ) - cy );
                dx = std::min( dx, static_cast<float>( S ) - dx );
                dy = std::min( dy, static_cast<float>( S ) - dy );
                m_lenia[y * S + x] = std::min(
                    1.0f, m_lenia[y * S + x] + peak * std::exp( -( dx * dx + dy * dy ) / ( 2.0f * rad * rad ) ) );
            }
    }
    std::memcpy( m_leniaNext, m_lenia, sizeof( m_lenia ) );
    m_leniaRow = 0;
}

void Modulators::stepLenia( float dt, float rate, float mu )
{
    // Lenia (Chan 2019), as Noctuary runs it: a ring-shaped neighbourhood, a smooth growth bell, a tenth of the way per
    // step, rows stepped at the rate and the remainder carried over.
    constexpr int S = LeniaSize, R = LeniaRadius, K = 2 * R + 1;
    m_leniaRowAcc += static_cast<float>( S ) * dt * std::max( rate, 0.01f );
    int rows = static_cast<int>( m_leniaRowAcc );
    m_leniaRowAcc -= static_cast<float>( rows );
    rows = std::clamp( rows, 0, S );
    const float sigma = 0.02f;
    for ( int pass = 0; pass < rows; ++pass )
    {
        const int y = m_leniaRow;
        for ( int x = 0; x < S; ++x )
        {
            float u = 0.0f;
            for ( int dy = -R; dy <= R; ++dy )
            {
                const float *row = &m_lenia[( ( y + dy + S ) % S ) * S];
                const float *krow = &m_leniaKernel[( dy + R ) * K];
                for ( int dx = -R; dx <= R; ++dx ) u += krow[dx + R] * row[( x + dx + S ) % S];
            }
            const float d = ( u - mu ) / sigma;
            const float g = 2.0f * std::exp( -0.5f * d * d ) - 1.0f;
            m_leniaNext[y * S + x] = std::clamp( m_lenia[y * S + x] + 0.1f * g, 0.0f, 1.0f );
        }
        if ( ++m_leniaRow >= S )
        {
            m_leniaRow = 0;
            std::memcpy( m_lenia, m_leniaNext, sizeof( m_lenia ) );
            float mass = 0.0f;
            for ( float v : m_lenia ) mass += v;
            if ( mass < 3.0f || mass > 0.85f * static_cast<float>( S * S ) ) seedLenia();
            static const int px[4] = { 8, 24, 8, 24 }, py[4] = { 8, 8, 24, 24 };
            for ( int k = 0; k < 4; ++k )
            {
                float s = 0.0f;
                for ( int dy = -1; dy <= 1; ++dy )
                    for ( int dx = -1; dx <= 1; ++dx ) s += m_lenia[( ( py[k] + dy ) % S ) * S + ( px[k] + dx ) % S];
                m_leniaTarget[k] = s / 9.0f;
            }
        }
    }
    const float c = 1.0f - std::exp( -dt * std::max( rate, 0.01f ) );
    for ( int k = 0; k < 4; ++k ) m_leniaOut[k] += c * ( m_leniaTarget[k] - m_leniaOut[k] );
}

void Modulators::stepReservoir( float dt, const ModInputs &in )
{
    // what drives it: the music as the instrument hears and plays it, each input taken as its deviation from its own
    // running mean (half a minute) over its running deviation -- so it answers change, not level
    const float feed[ResInputs] = {
        m_values[static_cast<int>( ModSourceE::LOUDNESS )], m_values[static_cast<int>( ModSourceE::CENTROID )],
        m_values[static_cast<int>( ModSourceE::FLUX )],     m_values[static_cast<int>( ModSourceE::ROUGHNESS )],
        m_values[static_cast<int>( ModSourceE::BEAT )],     m_values[static_cast<int>( ModSourceE::NOTE )],
        m_values[static_cast<int>( ModSourceE::CASCADE )],  m_values[static_cast<int>( ModSourceE::LENIA1 )]
    };
    const float a = 1.0f - std::exp( -dt / 30.0f );
    float       u[ResInputs];
    for ( int k = 0; k < ResInputs; ++k )
    {
        if ( !m_resStarted )
        {
            m_resMean[k] = feed[k];
            m_resVar[k] = 0.0f;
        }
        const float d = feed[k] - m_resMean[k];
        m_resMean[k] += a * d;
        m_resVar[k] = ( 1.0f - a ) * ( m_resVar[k] + a * d * d );
        u[k] = std::clamp( 0.5f * d / ( std::sqrt( m_resVar[k] ) + 0.05f ), -2.0f, 2.0f );
    }
    m_resStarted = true;
    const float  leak = 1.0f - std::exp( -dt / std::max( in.m_resMemory, 0.05f ) );
    const float  chaos = in.m_resChaos, gain = in.m_resInput;
    const float *xp = m_resX[m_resCur];
    float       *xn = m_resX[1 - m_resCur];
    for ( int i = 0; i < ResN; ++i )
    {
        const float *row = &m_resW[static_cast<size_t>( i ) * ResN];
        float        s = 0.0f;
        for ( int j = 0; j < ResN; ++j ) s += row[j] * xp[j];
        float drive = 0.0f;
        for ( int k = 0; k < ResInputs; ++k ) drive += m_resIn[static_cast<size_t>( i ) * ResInputs + k] * u[k];
        xn[i] = ( 1.0f - leak ) * xp[i] + leak * std::tanh( chaos * s + gain * drive + m_resBias[i] );
    }
    m_resCur = 1 - m_resCur;
    for ( int k = 0; k < 4; ++k )
    {
        float s = 0.0f;
        for ( int i = 0; i < ResN; ++i ) s += m_resOut[static_cast<size_t>( k ) * ResN + i] * xn[i];
        m_values[static_cast<int>( ModSourceE::RESERVOIR1 ) + k] =
            std::tanh( s * 2.0f / std::sqrt( static_cast<float>( ResN ) ) );
    }
}

void Modulators::stepRisset( float dt, const ModInputs &in )
{
    // Risset's rhythm (Empyrean's): five layers of a pulse an octave of tempo apart, all slowing (or quickening) an
    // octave in Time, each weighted by a bell over its place in the octaves -- the slowest fading out below as a new
    // fastest fades in above -- so the pulse slows for ever and never arrives.
    constexpr int K = 5;
    const float   T = std::max( in.m_rissetTime, 1.0f );
    m_rissetU += ( in.m_rissetQuicker ? -dt : dt ) / T;
    if ( m_rissetU >= 1.0f )
    {
        m_rissetU -= 1.0f;
        m_rissetPhase = std::fmod( 2.0 * m_rissetPhase, static_cast<double>( 1 << K ) );
    }
    else if ( m_rissetU < 0.0f )
    {
        m_rissetU += 1.0f;
        m_rissetPhase *= 0.5;
    }
    const double slowest = in.m_rissetRate * std::exp2( 1.0 - 0.5 * K );
    m_rissetPhase += dt * slowest * std::exp2( -static_cast<double>( m_rissetU ) );
    if ( m_rissetPhase >= static_cast<double>( 1 << K ) ) m_rissetPhase -= static_cast<double>( 1 << K );
    float sum = 0.0f, weight = 0.0f;
    for ( int k = 0; k < K; ++k )
    {
        const float  pos = static_cast<float>( k ) + 1.0f - m_rissetU;
        const float  s = std::sin( 3.1415927f * pos / static_cast<float>( K ) );
        const float  w = s * s;
        const double ph = std::fmod( std::ldexp( m_rissetPhase, k ), 1.0 );
        const float  bump = 0.5f - 0.5f * static_cast<float>( std::cos( 6.283185307179586 * ph ) );
        const float  b2 = bump * bump;
        sum += w * b2 * b2;
        weight += w;
    }
    m_values[static_cast<int>( ModSourceE::RISSET )] = weight > 0.0f ? sum / weight : 0.0f;
}

float Modulators::lfo( int i, int shapeIndex, double phase ) const
{
    const double p = phase;
    switch ( shapeIndex )
    {
    case 0: return static_cast<float>( std::sin( 6.283185307179586 * p ) );
    case 1: return static_cast<float>( 1.0 - 4.0 * std::fabs( p - 0.5 ) );
    case 2: return p < 1.0 - Edge ? static_cast<float>( -1.0 + 2.0 * p / ( 1.0 - Edge ) )
                                  : static_cast<float>( 1.0 - 2.0 * ( p - ( 1.0 - Edge ) ) / Edge );
    case 3: return -lfo( i, 2, phase );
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
    // the LFOs: each read at its phase plus its offset (plan I phase 3) and scaled by its depth; synced, its cycle is
    // a division of the clock and its phase the clock's (Retrigger: from the last note on); a Retrigger LFO starts over
    // with every note. Offset 0, depth 1, Free and Global read as they always did.
    auto frac = []( double x ) { return x - std::floor( x ); };
    for ( int i = 0; i < NumLfos; ++i )
    {
        const double offset = std::clamp( static_cast<double>( in.m_lfoPhase[i] ), 0.0, 1.0 );
        const double q0 = frac( m_phase[i] + offset );
        const bool   synced = in.m_lfoBeats[i] > 0.0 && in.m_bpm > 0.0f;
        const double rate = synced ? in.m_bpm / 60.0 / in.m_lfoBeats[i] : std::max( 0.0f, in.m_lfoRate[i] );
        double       p;
        if ( in.m_lfoRetrigger[i] && in.m_noteStart )
            p = 0.0;
        else if ( synced && !in.m_lfoRetrigger[i] )
            p = in.m_beats / in.m_lfoBeats[i];   // locked to the clock
        else
            p = m_phase[i] + rate * dt;
        p -= std::floor( p );
        const double q = frac( p + offset );
        if ( q < q0 )
        {   // a new cycle: the Steps shape takes its next step
            m_stepFrom[i] = lfo( i, 6, q0 );
            m_stepTo[i] = m_rng.bipolar();
        }
        m_phase[i] = p;
        drift( m_walk[i], m_walkSmooth[i], static_cast<float>( rate ), dt, m_rng );
        m_values[static_cast<int>( ModSourceE::LFO1 ) + i] =
            in.m_lfoDepth[i] * lfo( i, std::clamp( in.m_lfoShape[i], 0, NumLfoShapes - 1 ), q );
    }
    // the phrase envelopes: scaled by their depth; synced, one cycle (their loop, or the whole shape) takes a division
    if ( in.m_phraseStart ) m_envTime = 0.0;
    m_envTime += dt;
    for ( int e = 0; e < NumEnvs; ++e )
    {
        const EnvShape &s = shapes().m_s[std::clamp( in.m_envShape[e], 0, NumEnvShapes - 1 )];
        double          speed = in.m_envRate[e];
        if ( in.m_envBeats[e] > 0.0 && in.m_bpm > 0.0f )
        {
            const bool   loop = s.m_loopStart >= 0 && s.m_loopEnd > s.m_loopStart && s.m_loopEnd < s.m_count;
            const double cycle = loop ? s.m_p[s.m_loopEnd].m_time - s.m_p[s.m_loopStart].m_time
                                      : ( s.m_count > 0 ? s.m_p[s.m_count - 1].m_time : 1.0 );
            speed = std::max( cycle, 0.01 ) / ( in.m_envBeats[e] * 60.0 / in.m_bpm );
        }
        m_values[static_cast<int>( ModSourceE::ENV1 ) + e] = in.m_envDepth[e] * shapeAt( s, m_envTime * speed );
    }
    for ( int k = 0; k < NumMacros; ++k )
        m_values[static_cast<int>( ModSourceE::MACRO1 ) + k] = std::clamp( in.m_macro[k], 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::MOD_WHEEL )] = std::clamp( in.m_wheel, 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::PRESSURE )] = std::clamp( in.m_pressure, 0.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::VELOCITY )] = std::clamp( in.m_velocity, 0.0f, 1.0f );
    // the slow random: a minute or so per swing
    drift( m_slow, m_slowSmooth, 1.0f / 60.0f, dt, m_rng );
    m_values[static_cast<int>( ModSourceE::RANDOM )] = std::clamp( m_slowSmooth * 1.6f, -1.0f, 1.0f );
    m_values[static_cast<int>( ModSourceE::RANDOM_NOTE )] = std::clamp( in.m_randomNote, -1.0f, 1.0f );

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
    m_values[static_cast<int>( ModSourceE::VOICE_ENV )] = std::clamp( in.m_voiceEnv, 0.0f, 1.0f );
    m_drop = in.m_drop ? 1.0f : m_drop * std::exp( -dt / 0.8f );
    m_values[static_cast<int>( ModSourceE::DROP )] = m_drop;
    {   // what it hears of itself, each followed at its own pace (a level jumps, a judgement settles)
        const float target[4] = { std::clamp( in.m_heardFar, 0.0f, 1.0f ), std::clamp( in.m_heardCentroid, 0.0f, 1.0f ),
                                  std::clamp( in.m_heardFlux * 4.0f, 0.0f, 1.0f ),
                                  std::clamp( in.m_roughness, 0.0f, 1.0f ) };
        const float tau[4] = { 1.0f, 0.5f, 0.2f, 1.0f };
        for ( int k = 0; k < 4; ++k )
        {
            m_heard[k] += ( 1.0f - std::exp( -dt / tau[k] ) ) * ( target[k] - m_heard[k] );
            m_values[static_cast<int>( ModSourceE::DISTANCE ) + k] = m_heard[k];
        }
    }
    // Lenia, at its rate and growth
    stepLenia( dt, in.m_leniaRate, in.m_leniaGrowth );
    for ( int k = 0; k < 4; ++k )
        m_values[static_cast<int>( ModSourceE::LENIA1 ) + k] = std::clamp( m_leniaOut[k], 0.0f, 1.0f );
    // the Beat (Noctuary's): the interval's beat rate followed over two seconds, standing still below a fiftieth of a
    // hertz -- a chord in tune leaves what it drives where it is
    m_beatHz += ( 1.0f - std::exp( -dt / 2.0f ) ) * ( std::clamp( in.m_beatHz, 0.0f, 30.0f ) - m_beatHz );
    if ( m_beatHz > 0.02f )
    {
        m_beatPhase += 6.2831853f * m_beatHz * dt;
        while ( m_beatPhase > 6.2831853f ) m_beatPhase -= 6.2831853f;
    }
    m_values[static_cast<int>( ModSourceE::BEAT )] = std::sin( m_beatPhase );
    stepRisset( dt, in );
    m_values[static_cast<int>( ModSourceE::NIGHT )] = std::clamp( in.m_night, 0.0f, 1.0f );
    stepReservoir( dt, in );
}

}   // namespace granular
