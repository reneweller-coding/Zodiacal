/**
 * @file Sky.cpp
 * @brief Four sounds of space on the CPU (Sky.h): Saturn's radio, the Perseus groan, a star's light curve, the
 *        interstellar plasma's hum (02.12.2026).
 * @author Rene Weller
 */
#include "granular/Sky.h"

#include <algorithm>
#include <cmath>

namespace granular
{

namespace
{

constexpr double SkyPi = 3.14159265358979;   ///< pi
// Each set so that at the bank's knobs (0.25 .. 0.45) it sits some 8 .. 12 dB under the whole preset: measured alone
// (the conductor, ground, floor, sub and drops off, the preset's rooms kept) against the whole in twelve presets of
// the four groups, 6 .. 18 dB under with the median 10.5, then Saturn and the plasma 2 dB up, the star 1. At a knob's 1
// alone about -27 .. -34 dBFS (testSky; Saturn's storms and the plasma's shocks are louder in a preset than there).
// The first levels (02.12.2026, morning) had left Saturn 33 dB, the star 27 and the groan 17 under the whole, and the
// new groups sounded like the old ones.
constexpr float  SaturnLevel = 3.4f;         ///< Saturn's chirps against a voice
constexpr float  PerseusLevel = 1.4f;        ///< the groan against a voice
constexpr float  KeplerLevel = 4.2f;         ///< the star's light against a voice
constexpr float  PlasmaLevel = 2.1f;         ///< the plasma's hum against a voice
constexpr int    GroanHarmonics = 8;         ///< the groan's voices' harmonics (1 / h, a dark saw)

/**
 * @brief One step of a slow random walk of unit spread (an Ornstein-Uhlenbeck process).
 * @param[in,out] x    the walk
 * @param[in]     dt   s
 * @param[in]     tau  s: its memory
 * @param[in,out] rng  the dice
 */
void walk( float &x, double dt, double tau, Rng &rng )
{
    const double a = std::exp( -dt / tau );
    x = static_cast<float>( a * x + std::sqrt( std::max( 0.0, 1.0 - a * a ) ) * 1.7320508 * rng.bipolar() );
}

/**
 * @brief sin(2 pi x).
 * @param[in] x  cycles
 * @return the sine
 */
inline float sinTurn( double x )
{
    return static_cast<float>( std::sin( 2.0 * SkyPi * x ) );
}

}   // namespace

void Sky::prepare( double sampleRate, std::uint64_t seed )
{
    m_fs = sampleRate;
    m_rng.seed( seed ^ 0x5C1E5u );
    for ( Chirp &c : m_chirps ) c = Chirp{};
    m_chirpWait = 0.0;
    m_storm = 0.0f;
    for ( int v = 0; v < 3; ++v )
    {
        m_groanPh[v] = static_cast<double>( m_rng.uniform() );
        m_groanBend[v] = 0.0f;
    }
    for ( auto &z : m_groanLp ) z[0] = z[1] = 0.0f;
    m_swellClock = 0.0;
    for ( double &ph : m_starPh ) ph = 0.0;
    m_starNote = -1;
    m_transitClock = 0.0;
    m_flare = 0.0f;
    m_flareWait = 30.0;
    m_granule = 0.0f;
    m_plasmaPh = 0.0;
    for ( auto &z : m_plasmaZ ) z[0] = z[1] = 0.0f;
    m_plasmaNote = -1;
    m_eventWait = 60.0;
    m_eventT = -1.0;
    m_plasmaWalk = 0.0f;
}

void Sky::render( const SkyParams &p, const std::function<double( int )> &freqOf, const int *chord, int chordCount,
                  int rootPc, float level, float *nl, float *nr, float *fl, float *fr, int n )
{
    m_freqOf = &freqOf;
    m_chord = chord;
    m_chordCount = chordCount;
    m_rootPc = rootPc;
    saturn( p, level, nl, nr, n );
    perseus( p, level, nl, nr, fl, fr, n );
    kepler( p, level, nl, nr, n );
    plasma( p, level, fl, fr, n );
    m_freqOf = nullptr;
    m_chord = nullptr;
}

int Sky::chordNoteNear( double around )
{
    const int n = m_chordCount;
    const int pc = n > 0 ? ( ( m_chord[m_rng.below( n )] % 12 ) + 12 ) % 12 : ( ( m_rootPc % 12 ) + 12 ) % 12;
    const int base = static_cast<int>( std::floor( around ) );
    int       note = base - ( ( base - pc ) % 12 + 12 ) % 12;   // the pitch class at or under the register ...
    if ( around - note > 6.0 ) note += 12;                       // ... or over it, whichever is nearer
    return std::clamp( note, 0, 127 );
}

/**
 * Saturn's kilometric radiation, as Cassini's RPWS heard it: arcs of tone in a band -- each from a note of the chord,
 * bending a twentieth to a quarter of an octave up or down and, half of them, back again (the inverted V) --, a
 * Poisson stream at Rate a second, in storms: Storms of the rate rides a slow walk, silent between the storms.
 *
 * @param[in]  sp  the sky's knobs
 * @param[in]  k0  the engine's level for the sky (Engine SkyLevel)
 * @param[in,out] L,R  the near plane, added to
 * @param[in]  n   samples
 */
void Sky::saturn( const SkyParams &sp, float k0, float *L, float *R, int n )
{
    const float level = std::clamp( sp.m_saturn, 0.0f, 1.0f );
    bool        any = false;
    for ( const Chirp &c : m_chirps ) any = any || c.m_on;
    if ( level <= 0.0f && !any ) return;
    const double dt = n / m_fs;
    walk( m_storm, dt, 20.0, m_rng );
    if ( level > 0.0f )
    {
        const float  storms = std::clamp( sp.m_saturnStorms, 0.0f, 1.0f );
        const double now = ( 1.0 - storms ) + storms * std::max( 0.0, 1.2 * m_storm + 0.3 );
        const double rate = std::max( 0.0, static_cast<double>( sp.m_saturnRate ) * now );
        m_chirpWait -= dt;
        for ( int guard = 0; m_chirpWait <= 0.0 && guard < 16; ++guard )
        {
            if ( rate <= 1.0e-3 )
            {
                m_chirpWait = 0.5;
                break;
            }
            m_chirpWait += -std::log( std::max( 1.0e-6, static_cast<double>( m_rng.uniform() ) ) ) / rate;
            Chirp *slot = &m_chirps[0];
            for ( Chirp &c : m_chirps )
            {
                if ( !c.m_on )
                {
                    slot = &c;
                    break;
                }
                if ( c.m_t > slot->m_t ) slot = &c;
            }
            Chirp c;
            c.m_on = true;
            c.m_f0 = ( *m_freqOf )( chordNoteNear( 84.0 + 12.0 * sp.m_saturnBand + 12.0 * ( m_rng.uniform() - 0.5 ) ) );
            c.m_len = 0.06 + 0.29 * m_rng.uniform();
            c.m_bend = ( m_rng.uniform() < 0.5f ? -1.0 : 1.0 ) * ( 0.05 + 0.2 * m_rng.uniform() );
            c.m_arch = m_rng.uniform() < 0.5f ? 0.3 + 0.4 * m_rng.uniform() : 1.0;
            c.m_amp = level * ( 0.4f + 0.6f * m_rng.uniform() );
            c.m_pan = 0.8f * m_rng.bipolar();
            *slot = c;
        }
    }
    const float k = SaturnLevel * k0;
    for ( int s = 0; s < n; ++s )
    {
        float l = 0.0f, r = 0.0f;
        for ( Chirp &c : m_chirps )
        {
            if ( !c.m_on ) continue;
            const double u = c.m_t / c.m_len;
            if ( u >= 1.0 )
            {
                c.m_on = false;
                continue;
            }
            const double shape =
                u < c.m_arch ? u / c.m_arch : ( c.m_arch < 1.0 ? ( 1.0 - u ) / ( 1.0 - c.m_arch ) : 1.0 );
            const double f = c.m_f0 * std::exp2( c.m_bend * shape );
            c.m_phase += f / m_fs;
            if ( c.m_phase >= 1.0 ) c.m_phase -= 1.0;
            const double e = std::sin( SkyPi * u );
            const float  v = c.m_amp * static_cast<float>( e * e ) * sinTurn( c.m_phase );
            l += v * ( 1.0f - c.m_pan ) * 0.5f;
            r += v * ( 1.0f + c.m_pan ) * 0.5f;
            c.m_t += 1.0 / m_fs;
        }
        L[s] += k * l;
        R[s] += k * r;
    }
}

/**
 * The Perseus cluster's groan, as NASA made its pressure waves audible: three dark voices on the root (the octave from
 * C2), its octave and the fifth over that, each bending slowly (Bend: up to a semitone), swelling as a pressure wave
 * passes (every Swell seconds) and opening its low pass with it; mostly far.
 *
 * @param[in]  sp  the sky's knobs
 * @param[in]  k0  the engine's level for the sky (Engine SkyLevel)
 * @param[in,out] L,R  the near plane, added to
 * @param[in,out] FL,FR  the far plane, added to
 * @param[in]  n   samples
 */
void Sky::perseus( const SkyParams &sp, float k0, float *L, float *R, float *FL, float *FR, int n )
{
    const float level = std::clamp( sp.m_perseus, 0.0f, 1.0f );
    if ( level <= 0.0f ) return;
    const double dt = n / m_fs;
    const double root = ( *m_freqOf )( 36 + ( ( m_rootPc % 12 ) + 12 ) % 12 );
    const double ratio[3] = { 1.0, 2.0, 3.0 };
    const float  amp[3] = { 1.0f, 0.6f, 0.4f };
    double       inc[3];
    for ( int v = 0; v < 3; ++v )
    {
        walk( m_groanBend[v], dt, 8.0, m_rng );
        const double cents =
            100.0 * std::clamp( sp.m_perseusBend, 0.0f, 1.0f ) * std::clamp( m_groanBend[v], -1.5f, 1.5f );
        inc[v] = root * ratio[v] * std::exp2( cents / 1200.0 ) / m_fs;
    }
    m_swellClock = std::fmod( m_swellClock + dt / std::max( 4.0, static_cast<double>( sp.m_perseusSwell ) ), 1.0 );
    const double wave = std::pow( 0.5 - 0.5 * std::cos( 2.0 * SkyPi * m_swellClock ), 1.5 );
    const float  env = static_cast<float>( 0.35 + 0.65 * wave );
    const double cut = std::min( root * ( 2.0 + 10.0 * wave ), 0.2 * m_fs );
    const float  a = static_cast<float>( std::exp( -2.0 * SkyPi * cut / m_fs ) );
    const float  k = PerseusLevel * k0 * level;
    for ( int s = 0; s < n; ++s )
    {
        float y[2] = {};
        for ( int v = 0; v < 3; ++v )
        {
            m_groanPh[v] += inc[v];
            if ( m_groanPh[v] >= 1.0 ) m_groanPh[v] -= 1.0;
            float saw = 0.0f;
            for ( int h = 1; h <= GroanHarmonics; ++h ) saw += sinTurn( m_groanPh[v] * h ) / static_cast<float>( h );
            y[0] += amp[v] * ( v == 2 ? 0.4f : 0.6f ) * saw;   // the fifth leans right, the octave left
            y[1] += amp[v] * ( v == 1 ? 0.4f : 0.6f ) * saw;
        }
        for ( int c = 0; c < 2; ++c )
        {
            m_groanLp[c][0] = a * m_groanLp[c][0] + ( 1.0f - a ) * y[c];
            m_groanLp[c][1] = a * m_groanLp[c][1] + ( 1.0f - a ) * m_groanLp[c][0];
        }
        const float l = k * env * m_groanLp[0][1], r = k * env * m_groanLp[1][1];
        L[s] += 0.3f * l;
        R[s] += 0.3f * r;
        FL[s] += 0.7f * l;
        FR[s] += 0.7f * r;
    }
}

/**
 * A star's light curve, as Kepler watched it, made a tone: a note of the chord high up (with its fifth and octave),
 * flickering a little with its granulation; every Transit seconds its planet crosses it and the light dips, Depth deep,
 * in a limb-darkened U over an eighth of the period -- and the star takes a note of the chord as it is then; flares
 * (Flares a minute) brighten it at once and fade over seconds.
 *
 * @param[in]  sp  the sky's knobs
 * @param[in]  k0  the engine's level for the sky (Engine SkyLevel)
 * @param[in,out] L,R  the near plane, added to
 * @param[in]  n   samples
 */
void Sky::kepler( const SkyParams &sp, float k0, float *L, float *R, int n )
{
    const float level = std::clamp( sp.m_kepler, 0.0f, 1.0f );
    if ( level <= 0.0f )
    {
        m_starNote = -1;
        return;
    }
    const double dt = n / m_fs;
    const double period = std::max( 4.0, static_cast<double>( sp.m_keplerTransit ) );
    const double length = std::max( 2.0, period / 8.0 );
    if ( m_starNote < 0 ) m_starNote = chordNoteNear( 88.0 );
    m_transitClock += dt;
    if ( m_transitClock >= period )
    {
        m_transitClock -= period;
        m_starNote = chordNoteNear( 88.0 );
    }
    double dip = 0.0;
    if ( m_transitClock < length )
        dip = std::clamp( sp.m_keplerDepth, 0.0f, 1.0f ) * std::sqrt( std::sin( SkyPi * m_transitClock / length ) );
    const double rate = std::max( 0.0, static_cast<double>( sp.m_keplerFlares ) );
    if ( rate > 0.0 && ( m_flareWait -= dt ) <= 0.0 )
    {
        m_flareWait = -std::log( std::max( 1.0e-6, static_cast<double>( m_rng.uniform() ) ) ) * 60.0 / rate;
        m_flare = 1.0f;
    }
    m_flare *= static_cast<float>( std::exp( -dt / 3.0 ) );
    walk( m_granule, dt, 0.3, m_rng );
    const double f = ( *m_freqOf )( m_starNote );
    const double inc[3] = { f / m_fs, 1.5 * f / m_fs, 2.0 * f / m_fs };
    const float  light = static_cast<float>( ( 1.0 - dip ) * ( 1.0 + 0.06 * m_granule ) );
    const float  mix[3] = { 1.0f, 0.3f, 0.15f + 0.6f * m_flare };
    const float  k = KeplerLevel * k0 * level * light * ( 1.0f + 0.8f * m_flare );
    for ( int s = 0; s < n; ++s )
    {
        float v = 0.0f;
        for ( int h = 0; h < 3; ++h )
        {
            if ( inc[h] >= 0.45 ) continue;
            m_starPh[h] += inc[h];
            if ( m_starPh[h] >= 1.0 ) m_starPh[h] -= 1.0;
            v += mix[h] * sinTurn( m_starPh[h] );
        }
        L[s] += k * 0.5f * v;
        R[s] += k * 0.5f * v;
    }
}

/**
 * The interstellar plasma as Voyager 1 heard it beyond the heliopause: a faint, steady narrow band round its plasma
 * frequency -- a note of the chord high up, a tone in a band of noise Width wide, the width breathing slowly --; a
 * shock from the Sun arriving (Events a minute) makes it ring out and moves it up to the next note of the chord, as the
 * plasma's density and its frequency rose; far off.
 *
 * @param[in]  sp  the sky's knobs
 * @param[in]  k0  the engine's level for the sky (Engine SkyLevel)
 * @param[in,out] FL,FR  the far plane, added to
 * @param[in]  n   samples
 */
void Sky::plasma( const SkyParams &sp, float k0, float *FL, float *FR, int n )
{
    const float level = std::clamp( sp.m_plasma, 0.0f, 1.0f );
    if ( level <= 0.0f )
    {
        m_plasmaNote = -1;
        return;
    }
    const double dt = n / m_fs;
    if ( m_plasmaNote < 0 ) m_plasmaNote = chordNoteNear( 93.0 );
    const double rate = std::max( 0.0, static_cast<double>( sp.m_plasmaEvents ) );
    if ( rate > 0.0 && ( m_eventWait -= dt ) <= 0.0 )
    {
        m_eventWait = -std::log( std::max( 1.0e-6, static_cast<double>( m_rng.uniform() ) ) ) * 60.0 / rate;
        m_eventT = 0.0;
        const int up = chordNoteNear( m_plasmaNote + 4.0 );   // the next note of the chord over it
        m_plasmaNote = up > 103 ? up - 12 : std::max( up, m_plasmaNote + 1 );
    }
    float swell = 1.0f;
    if ( m_eventT >= 0.0 )
    {
        swell += static_cast<float>( 2.0 * std::min( 1.0, m_eventT / 0.5 ) * std::exp( -m_eventT / 8.0 ) );
        m_eventT = m_eventT > 60.0 ? -1.0 : m_eventT + dt;
    }
    walk( m_plasmaWalk, dt, 30.0, m_rng );
    const double f = std::min( ( *m_freqOf )( m_plasmaNote ), 0.4 * m_fs );
    const double width =
        std::clamp( static_cast<double>( sp.m_plasmaWidth ) * ( 1.0 + 0.4 * m_plasmaWalk ), 0.02, 1.0 );
    const double q = 4.0 + 120.0 * ( 1.0 - width );
    const double w = 2.0 * SkyPi * f / m_fs, alpha = std::sin( w ) / ( 2.0 * q );
    const float  b0 = static_cast<float>( alpha / ( 1.0 + alpha ) );
    const float  a1 = static_cast<float>( -2.0 * std::cos( w ) / ( 1.0 + alpha ) );
    const float  a2 = static_cast<float>( ( 1.0 - alpha ) / ( 1.0 + alpha ) );
    const float  noiseGain = static_cast<float>( 0.5 * 0.577 / std::sqrt( SkyPi * f / ( q * m_fs ) ) );
    const float  k = PlasmaLevel * k0 * level * swell;
    for ( int s = 0; s < n; ++s )
    {
        m_plasmaPh += f / m_fs;
        if ( m_plasmaPh >= 1.0 ) m_plasmaPh -= 1.0;
        const float tone = 0.6f * sinTurn( m_plasmaPh );
        for ( int c = 0; c < 2; ++c )
        {
            const float x = m_rng.bipolar();
            float      *z = m_plasmaZ[c];
            const float o = b0 * x + z[0];
            z[0] = -a1 * o + z[1];
            z[1] = -b0 * x - a2 * o;
            ( c == 0 ? FL : FR )[s] += k * ( tone + noiseGain * o );
        }
    }
}

}   // namespace granular
