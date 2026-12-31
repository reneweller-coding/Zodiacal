/**
 * @file selftest.cpp
 * @brief granular_selftest: the parameters, the catalogue, the analysis, the GPU's choice and rendering, and the
 *        instrument on a corpus made in memory (and on the library, where it is installed).
 * @author Rene Weller
 */
#include "granular/Blur.h"
#include "granular/Cast.h"
#include "granular/Catalog.h"
#include "granular/Corpus.h"
#include "granular/Engine.h"
#include "granular/Grains.h"
#include "granular/Help.h"
#include "granular/JourneyWalk.h"
#include "granular/Loudness.h"
#include "granular/Modulation.h"
#include "granular/Presets.h"
#include "granular/PresetMap.h"
#include "granular/Route.h"
#include "TestRate.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace granular;

namespace
{
int g_failed = 0;   ///< checks that failed

/**
 * @brief One check.
 * @param[in] ok    whether it holds
 * @param[in] what  what it checks
 */
void check( bool ok, const std::string &what )
{
    std::printf( "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str() );
    if ( !ok ) ++g_failed;
}

/**
 * @brief A sine clip, stereo.
 * @param[in] hz       its frequency
 * @param[in] seconds  its length
 * @param[out] L       receives left
 * @param[out] R       receives right
 */
void sine( double hz, double seconds, std::vector<float> &L, std::vector<float> &R )
{
    const size_t n = static_cast<size_t>( seconds * 44100.0 );
    L.resize( n );
    R.resize( n );
    for ( size_t i = 0; i < n; ++i )
        L[i] = R[i] = 0.5f * static_cast<float>( std::sin( TwoPiD * hz * static_cast<double>( i ) / 44100.0 ) );
}

/**
 * @brief A noise clip, stereo.
 * @param[in]  seconds  its length
 * @param[out] L        receives left
 * @param[out] R        receives right
 */
void noise( double seconds, std::vector<float> &L, std::vector<float> &R )
{
    const size_t n = static_cast<size_t>( seconds * 44100.0 );
    L.resize( n );
    R.resize( n );
    Rng rng;
    rng.seed( 7 );
    for ( size_t i = 0; i < n; ++i )
    {
        L[i] = 0.3f * rng.bipolar();
        R[i] = 0.3f * rng.bipolar();
    }
}

/**
 * @brief Harmonic tones together, stereo: each fundamental with eight partials at 1 / n.
 * @param[in]  f0s      the fundamentals, Hz
 * @param[in]  seconds  its length
 * @param[out] L        receives left
 * @param[out] R        receives right
 */
void harmonic( const std::vector<double> &f0s, double seconds, std::vector<float> &L, std::vector<float> &R )
{
    const size_t n = static_cast<size_t>( seconds * 44100.0 );
    L.assign( n, 0.0f );
    R.assign( n, 0.0f );
    for ( double f0 : f0s )
        for ( int k = 1; k <= 8; ++k )
            for ( size_t i = 0; i < n; ++i )
                L[i] += static_cast<float>(
                    0.15 / k * std::sin( TwoPiD * k * f0 * static_cast<double>( i ) / 44100.0 ) );
    R = L;
}

/**
 * @brief The pitch a signal holds near a frequency: the strongest of a one-cent scan over +-60 cents.
 * @param[in] x     the signal
 * @param[in] hz    where to look
 * @param[in] rate  its rate
 * @return the frequency found, Hz
 */
double pitchNear( const std::vector<float> &x, double hz, double rate )
{
    double best = 0.0, at = hz;
    for ( int c = -60; c <= 60; ++c )
    {
        const double f = hz * std::pow( 2.0, c / 1200.0 ), w = TwoPiD * f / rate;
        double       re = 0.0, im = 0.0;
        for ( size_t i = 0; i < x.size(); ++i )
        {
            const double win = 0.5 - 0.5 * std::cos( TwoPiD * static_cast<double>( i ) / x.size() );
            re += win * x[i] * std::cos( w * static_cast<double>( i ) );
            im += win * x[i] * std::sin( w * static_cast<double>( i ) );
        }
        if ( re * re + im * im > best )
        {
            best = re * re + im * im;
            at = f;
        }
    }
    return at;
}

/** @return a corpus of three clips: A3 (220 Hz), E4 (329.6 Hz), noise */
CorpusData testCorpus()
{
    CorpusData         c;
    std::vector<float> L, R;
    sine( 220.0, 4.0, L, R );
    addClip( c, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, 57, false, "A3", -1, -1 );
    sine( 329.63, 4.0, L, R );
    addClip( c, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, 64, false, "E4", -1, -1 );
    noise( 4.0, L, R );
    addClip( c, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, -1, true, "noise", -1, -1 );
    c.m_key = "test";
    return c;
}

/**
 * @brief A request with neutral values.
 * @param[in] slot  its slot
 * @return the request
 */
GrainRequest request( int slot )
{
    GrainRequest r{};
    r.m_centre = 60.0f;
    r.m_length = 4800.0f;
    r.m_gainL = r.m_gainR = 1.0f;
    r.m_flat = 0.5f;
    r.m_sourceWidth = 1.0f;
    r.m_slot = slot;
    r.m_stream = -1;
    r.m_temperature = 0.0f;
    r.m_seed = 1234u + static_cast<std::uint32_t>( slot );
    return r;
}

/** @brief The parameter table and the text form. */
void testParams()
{
    std::set<std::string> keys;
    bool                  ranges = true;
    for ( int i = 0; i < NumParams; ++i )
    {
        const ParamDesc &d = paramDesc( static_cast<ParamIdE>( i ) );
        keys.insert( d.m_key );
        ranges = ranges && d.m_def >= d.m_min && d.m_def <= d.m_max && d.m_min < d.m_max;
    }
    check( static_cast<int>( keys.size() ) == NumParams, "every parameter has its own key" );
    check( ranges, "every default lies in its range" );
    ParamValues a;
    a[ParamIdE::DENSITY] = 1234.5f;
    a[ParamIdE::PALETTE] = 7.0f;
    ParamValues b;
    parseValues( formatValues( a ), b );
    check( std::fabs( b[ParamIdE::DENSITY] - 1234.5f ) < 0.01f && b[ParamIdE::PALETTE] == 7.0f, "values survive their text" );
    bool presets = numPresets() >= 16;
    for ( int p = 0; p < numPresets(); ++p )
    {
        ParamValues v;
        presets = presets && presetValues( p, v ) && parseValues( factoryPreset( p ).m_values, v ) > 40;
    }
    check( presets, "every factory preset reads (" + std::to_string( numPresets() ) + ")" );
    // What a host lists (18.12.2026, as in Noctuary 09b1afd): a host shows a parameter by its name alone, and "Depth"
    // four times over told an automation lane nothing. Every name it lists is its own.
    std::set<std::string> names;
    for ( int i = 0; i < NumParams; ++i ) names.insert( hostName( static_cast<ParamIdE>( i ) ) );
    check( static_cast<int>( names.size() ) == NumParams && names.count( "" ) == 0 && names.count( "Delay 2 Feedback" ) == 1 &&
               names.count( "Depth" ) == 0 && names.count( "Feedback" ) == 1 && names.count( "Density" ) == 1,
           "every parameter has a host name of its own (" + std::to_string( NumParams - static_cast<int>( names.size() ) ) +
               " listed more than once)" );
}

/**
 * @brief The sentences behind the knobs (Help.h, 25.12.2026): every parameter has one, none is its name again, none two
 *        parameters of different kinds share.
 *
 * A sentence here is at least twenty letters and ends as one; the members of a family (the eight LFOs, the envelopes,
 * the macros) say the same but for their number.
 */
void testHelp()
{
    auto letters = []( const std::string &s )
    {
        std::string out;
        for ( const char c : s )
            if ( std::isalnum( static_cast<unsigned char>( c ) ) )
                out += static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
        return out;
    };
    std::string                        missing, copies, open, doubles;
    std::map<std::string, std::string> seen;
    for ( int i = 0; i < NumParams; ++i )
    {
        const auto        id = static_cast<ParamIdE>( i );
        const ParamDesc  &d = paramDesc( id );
        const std::string text = paramHelp( id ), key = std::string( " " ) + d.m_key;
        if ( text.size() < 20 )
        {
            missing += key;
            continue;
        }
        const std::string plain = letters( text );
        if ( plain == letters( d.m_name ) || plain == letters( hostName( id ) ) ||
             plain == letters( std::string( d.m_group ) + d.m_name ) )
            copies += key;
        if ( text.back() != '.' && text.back() != ')' ) open += key;
        if ( !seen.emplace( text, d.m_key ).second ) doubles += key;
    }
    check( missing.empty(), "every parameter has its sentence" + missing );
    check( copies.empty(), "none is only its name" + copies );
    check( open.empty(), "each ends as a sentence" + open );
    check( doubles.empty(), "no two parameters share one" + doubles );
}

/** @brief The catalogue and the palettes. */
void testCatalog()
{
    check( catalogSize() > 8000, "the catalogue holds Noctuary's library (" + std::to_string( catalogSize() ) + " clips)" );
    bool all = true;
    for ( int p = 0; p < NumPalettes; ++p ) all = all && paletteClips( p, 16, 0 ).size() == 16;
    check( all, "every palette draws 16 clips" );
    check( paletteClips( 3, 32, 5 ) == paletteClips( 3, 32, 5 ), "the same draw gives the same clips" );
    check( paletteClips( 3, 32, 5 ) != paletteClips( 3, 32, 6 ), "another draw gives other clips" );
    const auto cats = paletteCategories( 0 );
    std::set<int> seen;
    for ( int i : paletteClips( 0, static_cast<int>( cats.size() ), 1 ) ) seen.insert( catalogClip( i ).m_category );
    check( seen.size() == cats.size(), "a small corpus still holds every category of its palette" );

    // Phase 7.2: a tonal palette's draw is 60 % tonal textures at least; a field palette's stays as it was drawn
    auto tonalShare = []( const std::vector<int> &clips )
    {
        int t = 0;
        for ( int i : clips ) t += catalogClip( i ).m_kind == 0 && catalogClip( i ).m_harm >= 0.5f ? 1 : 0;
        return static_cast<double>( t ) / static_cast<double>( std::max<size_t>( clips.size(), 1 ) );
    };
    auto paletteOf = []( const char *name )
    {
        for ( int p = 0; p < NumPalettes; ++p )
            if ( std::strcmp( PaletteNames[p], name ) == 0 ) return p;
        return 0;
    };
    const double deep = tonalShare( paletteClips( paletteOf( "Deep Space" ), 48, 3 ) );
    const double ritual = tonalShare( paletteClips( paletteOf( "Ritual" ), 40, 9 ) );
    const double water = tonalShare( paletteClips( paletteOf( "Water" ), 48, 3 ) );
    check( deep >= 0.6 && ritual >= 0.6, "a tonal palette draws 60 % tonal textures: Deep Space " +
                                             std::to_string( deep ) + ", Ritual " + std::to_string( ritual ) );
    check( water < 0.5, "a field palette stays a field palette: Water " + std::to_string( water ) );

    // 25.12.2026: drawn from the clips that are on the disk. With all of them nothing changes; of a small edition's (every
    // 43rd: 193 of them) only those come, fewer than asked where a palette has no more, none where it has none.
    std::vector<char> whole( static_cast<size_t>( catalogSize() ), 1 ), part( whole.size(), 0 );
    for ( size_t i = 0; i < part.size(); i += 43 ) part[i] = 1;
    bool same = true, only = true;
    int  drawn = 0, most = 0;
    for ( int p = 0; p < NumPalettes; ++p )
        for ( std::uint32_t seed = 0; seed < 8; ++seed )
        {
            same = same && paletteClips( p, 48, seed, &whole ) == paletteClips( p, 48, seed );
            const std::vector<int> few = paletteClips( p, 48, seed, &part );
            for ( int i : few ) only = only && part[static_cast<size_t>( i )] != 0;
            only = only && std::set<int>( few.begin(), few.end() ).size() == few.size();
            if ( seed == 0 )
            {
                int have = 0;
                for ( int c : paletteCategories( p ) )
                    for ( int i = 0; i < catalogSize(); ++i ) have += part[static_cast<size_t>( i )] && catalogClip( i ).m_category == c;
                drawn += static_cast<int>( few.size() );
                most += std::min( 48, have );
            }
        }
    for ( int c = 1; c < NumNearColours; ++c )
    {
        same = same && nearColourClips( c, 24, 7, &whole ) == nearColourClips( c, 24, 7 );
        for ( int i : nearColourClips( c, 24, 7, &part ) ) only = only && part[static_cast<size_t>( i )] != 0;
    }
    const std::vector<char> none( whole.size(), 0 );
    check( same, "with the whole library the draws are the same to the clip" );
    check( only && drawn == most, "of a small library's clips only those it holds are drawn, as many as there are (" +
                                      std::to_string( drawn ) + " of " + std::to_string( most ) + ")" );
    check( paletteClips( 3, 48, 1, &none ).empty() && nearColourClips( 1, 24, 1, &none ).empty(), "from nothing, nothing" );
}

/**
 * @brief The chord mask (Phase 7.2): open it gives back what went in, N samples late; at 1 on a chord, noise between two
 *        partials stands 12 dB under noise on one; with no note sounding it stands open.
 *
 * Between G4 and C5, 131 Hz apart; measured over the last four of twelve seconds, when the gains have settled.
 */
void testChordMask()
{
    const double       rate = DefaultSampleRate;
    const float        chord[3] = { 261.63f, 329.63f, 392.0f };   // C4 E4 G4
    std::vector<float> parts;
    for ( float f0 : chord )
        for ( int h = 1; h <= 12 && f0 * static_cast<float>( h ) < ChordMask::Top; ++h )
            parts.push_back( f0 * static_cast<float>( h ) );
    const int          n = 512, blocks = static_cast<int>( 12.0 * rate ) / n;   // the gains settle (1.5 s down)
    std::vector<float> noiseIn( static_cast<size_t>( blocks * n ) );
    Rng                rng;
    rng.seed( 11 );
    for ( float &x : noiseIn ) x = 0.3f * rng.bipolar();
    // runs the noise through a mask; returns what came out of the left channel
    auto run = [&]( ChordMask &m )
    {
        std::vector<float> out, L( static_cast<size_t>( n ) ), R( static_cast<size_t>( n ) );
        for ( int b = 0; b < blocks; ++b )
        {
            std::copy( noiseIn.begin() + b * n, noiseIn.begin() + ( b + 1 ) * n, L.begin() );
            R = L;
            m.process( L.data(), R.data(), n );
            out.insert( out.end(), L.begin(), L.end() );
        }
        return out;
    };
    ChordMask open;
    open.prepare( rate );
    open.set( 0.0f );
    open.setPartials( parts.data(), static_cast<int>( parts.size() ) );
    const std::vector<float> o = run( open );
    double                   err = 0.0, pw = 0.0;
    for ( size_t i = 2 * ChordMask::N; i < o.size(); ++i )
    {
        const double d = o[i] - noiseIn[i - ChordMask::N];
        err += d * d;
        pw += static_cast<double>( noiseIn[i - ChordMask::N] ) * noiseIn[i - ChordMask::N];
    }
    check( 10.0 * std::log10( err / pw + 1e-30 ) < -60.0,
           "open, the chord mask gives back what went in, N samples late (" +
               std::to_string( 10.0 * std::log10( err / pw + 1e-30 ) ) + " dB)" );

    ChordMask shut;
    shut.prepare( rate );
    shut.set( 1.0f );
    shut.setPartials( parts.data(), static_cast<int>( parts.size() ) );
    const std::vector<float> s = run( shut );
    // Welch: Hann segments of 8192 over the last four seconds, their power averaged
    constexpr int       W = 8192;
    RealFft             fft( W );
    std::vector<float>  re( W ), im( W ), x( W );
    std::vector<double> power( W / 2 + 1, 0.0 );
    for ( size_t at = s.size() - static_cast<size_t>( 4.0 * rate ); at + W <= s.size(); at += W / 2 )
    {
        for ( int i = 0; i < W; ++i )
            x[static_cast<size_t>( i )] = s[at + static_cast<size_t>( i )] *
                                          ( 0.5f - 0.5f * std::cos( TwoPi * static_cast<float>( i ) / W ) );
        fft.forward( x.data(), re.data(), im.data() );
        for ( int k = 0; k <= W / 2; ++k )
            power[static_cast<size_t>( k )] +=
                static_cast<double>( re[static_cast<size_t>( k )] ) * re[static_cast<size_t>( k )] +
                static_cast<double>( im[static_cast<size_t>( k )] ) * im[static_cast<size_t>( k )];
    }
    auto around = [&]( double hz )
    {   // the bins within 3 Hz
        double sum = 0.0;
        int    count = 0;
        for ( int k = 0; k <= W / 2; ++k )
            if ( std::fabs( k * rate / W - hz ) <= 3.0 )
            {
                sum += power[static_cast<size_t>( k )];
                ++count;
            }
        return sum / std::max( count, 1 );
    };
    const double between = 0.5 * ( chord[2] + 2.0 * chord[0] );   // G4 .. C5
    const double drop = 10.0 * std::log10( around( chord[0] ) / around( between ) );
    check( drop >= 12.0 && shut.gainAt( chord[0] ) > 0.9f && shut.gainAt( static_cast<float>( between ) ) < 0.25f,
           "at 1 on C major, noise between G4 and C5 stands " + std::to_string( drop ) +
               " dB under noise on C4 (bins " + std::to_string( shut.gainAt( chord[0] ) ) + " / " +
               std::to_string( shut.gainAt( static_cast<float>( between ) ) ) + ")" );
    ChordMask none;
    none.prepare( rate );
    none.set( 1.0f );
    none.setPartials( nullptr, 0 );
    run( none );
    check( none.gainAt( static_cast<float>( between ) ) > 0.99f, "with no note sounding the mask stands open" );
}

/** @brief The units' analysis. */
void testAnalysis()
{
    const CorpusData c = testCorpus();
    check( c.m_clips.size() == 3 && !c.m_units.empty(), "three clips give units (" + std::to_string( c.m_units.size() ) + ")" );
    auto peakPc = []( const CorpusUnit &u )
    {
        int best = 0;
        for ( int k = 1; k < 12; ++k )
            if ( u.m_chroma[k] > u.m_chroma[best] ) best = k;
        return best;
    };
    const CorpusUnit &a = c.m_units[static_cast<size_t>( c.m_clips[0].m_firstUnit + 2 )];
    const CorpusUnit &e = c.m_units[static_cast<size_t>( c.m_clips[1].m_firstUnit + 2 )];
    const CorpusUnit &n = c.m_units[static_cast<size_t>( c.m_clips[2].m_firstUnit + 2 )];
    check( peakPc( a ) == 9 && peakPc( e ) == 4, "a sine's chroma peaks at its pitch class (A 9, E 4)" );
    check( a.m_noise < 0.3f && n.m_noise > 0.6f,
           "noise is noisy (" + std::to_string( n.m_noise ) + "), a sine is not (" + std::to_string( a.m_noise ) + ")" );
    check( e.m_bright > a.m_bright && n.m_bright > e.m_bright, "brightness follows the centroid" );
    check( std::fabs( 20.0f * std::log10( a.m_gain * 0.98f / std::sqrt( 2.0f ) ) - UnitLevelDb ) < 1.0f,
           "a unit's gain brings it to the corpus's level" );

    // the sieve (Phase 7.2): a tone's tuning and clarity, a chord's three notes, noise, a low E
    CorpusData         s;
    std::vector<float> L, R;
    harmonic( { 220.0 * std::pow( 2.0, 30.0 / 1200.0 ) }, 3.0, L, R );
    addClip( s, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, 57, false, "A3+30", -1, -1 );
    harmonic( { 261.63, 329.63, 392.0 }, 3.0, L, R );
    addClip( s, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, -1, false, "C major", -1, -1 );
    noise( 3.0, L, R );
    addClip( s, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, -1, false, "noise", -1, -1 );
    harmonic( { 82.41 }, 3.0, L, R );
    addClip( s, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, -1, false, "E2", -1, -1 );
    auto mid = [&s]( int clip ) -> const CorpusUnit &
    { return s.m_units[static_cast<size_t>( s.m_clips[static_cast<size_t>( clip )].m_firstUnit + 30 )]; };
    const CorpusUnit &t = mid( 0 ), &ch = mid( 1 ), &nz = mid( 2 ), &lo = mid( 3 );
    check( std::fabs( t.m_tune - 30.0f ) < 4.0f && t.m_pitch > 0.85f && peakPc( t ) == 9,
           "a tone at A3 + 30 cents: tune " + std::to_string( t.m_tune ) + ", pitch " + std::to_string( t.m_pitch ) );
    int entries = 0;
    for ( float v : ch.m_chroma ) entries += v > 0.3f ? 1 : 0;
    check( ch.m_pitch < 0.6f && entries == 3 && ch.m_chroma[0] > 0.3f && ch.m_chroma[4] > 0.3f && ch.m_chroma[7] > 0.3f,
           "a C major chord: three notes (" + std::to_string( entries ) + "), pitch " + std::to_string( ch.m_pitch ) );
    check( nz.m_pitch < 0.2f, "noise holds no note (pitch " + std::to_string( nz.m_pitch ) + ")" );
    check( peakPc( lo ) == 4, "a low tone at 82 Hz lands on E (" + std::to_string( peakPc( lo ) ) + ")" );
}

/** @brief The GPU: what it chooses and how it renders. */
void testGpu()
{
    GrainEngine gpu;
    GrainConfig cfg;
    cfg.maxGrains = 4096;
    cfg.maxRequests = 64;
    cfg.maxStreams = 4;
    cfg.corpusBytes = 16u << 20;
    std::string error;
    if ( !gpu.open( cfg, &error ) )
    {
        check( false, "the GPU opens: " + error );
        return;
    }
    const CorpusData c = testCorpus();
    check( gpu.upload( c, 0, &error ), "a corpus goes up" );
    std::vector<float> out( OutChannels * cfg.blockSize );

    // 1. E wanted, no transposition: the E clip
    GrainRequest r = request( 0 );
    r.m_template[4] = 1.0f;
    r.m_harmony = 1.0f;
    r.m_shift = 0.0f;
    gpu.render( &r, 1, 1, out.data() );
    check( gpu.choices()[0].m_clip == 1 && std::fabs( gpu.choices()[0].m_semis ) < 0.01f, "E wanted, E chosen as it is" );

    // 2. C# wanted, up to 5 semitones: E down a minor third (3) beats A up a major third (4)
    r = request( 1 );
    r.m_template[1] = 1.0f;
    r.m_harmony = 1.0f;
    r.m_shift = 5.0f;
    gpu.render( &r, 1, 2, out.data() );
    check( gpu.choices()[0].m_clip == 1 && std::fabs( gpu.choices()[0].m_semis + 3.0f ) < 0.01f,
           "C# wanted: E moved down three semitones (" + std::to_string( gpu.choices()[0].m_clip ) + ", " +
               std::to_string( gpu.choices()[0].m_semis ) + ")" );

    // 3. noise wanted: the noise clip
    r = request( 2 );
    r.m_noise = 1.0f;
    r.m_focus = 1.0f;
    r.m_bright = 0.9f;
    gpu.render( &r, 1, 3, out.data() );
    check( gpu.choices()[0].m_clip == 2, "noise wanted, noise chosen" );

    // 4. a grain starts on its sample and stays inside its length
    gpu.clearGrains();
    r = request( 0 );
    r.m_template[4] = 1.0f;
    r.m_harmony = 1.0f;
    r.m_onsetSample = 40;
    r.m_length = 300.0f;
    gpu.render( &r, 1, 1, out.data() );
    float before = 0.0f, after = 0.0f;
    for ( int i = 0; i < 40; ++i ) before += std::fabs( out[static_cast<size_t>( i )] );
    for ( int i = 41; i < cfg.blockSize; ++i ) after += std::fabs( out[static_cast<size_t>( i )] );
    check( before == 0.0f && after > 0.0f, "a grain starts on its sample" );
    double tail = 0.0;
    for ( int b = 0; b < 4; ++b )
    {
        gpu.render( nullptr, 0, 1, out.data() );
        if ( b >= 2 )
            for ( float x : out ) tail += std::fabs( x );
    }
    check( tail == 0.0, "and is silent after its length" );

    // 5. exact tuning (Phase 7.2): a tone 40 cents sharp sounds where its note is asked, beside one in tune
    {
        CorpusData         tc;
        std::vector<float> L, R;
        harmonic( { 220.0 }, 4.0, L, R );
        addClip( tc, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, 57, false, "A3", -1, -1 );
        harmonic( { 293.66 * std::pow( 2.0, 40.0 / 1200.0 ) }, 4.0, L, R );
        addClip( tc, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, 62, false, "D4+40", -1, -1 );
        GrainEngine tg;
        if ( tg.open( cfg, &error ) && tg.upload( tc, 0, &error ) )
        {
            double found[2] = {};
            for ( int k = 0; k < 2; ++k )
            {
                tg.clearGrains();
                GrainRequest q = request( 0 );
                q.m_template[k == 0 ? 9 : 2] = 1.0f;
                q.m_harmony = 1.0f;
                q.m_length = static_cast<float>( 1.5 * cfg.sampleRate );
                q.m_flat = 0.9f;
                std::vector<float> got;
                for ( int b = 0; b < static_cast<int>( 1.4 * cfg.sampleRate ) / cfg.blockSize; ++b )
                {
                    tg.render( b == 0 ? &q : nullptr, b == 0 ? 1 : 0, 1, out.data() );
                    got.insert( got.end(), out.begin(), out.begin() + cfg.blockSize );
                }
                got.erase( got.begin(), got.begin() + static_cast<std::ptrdiff_t>( 0.3 * cfg.sampleRate ) );
                found[k] = 1200.0 * std::log2( pitchNear( got, k == 0 ? 220.0 : 293.66, cfg.sampleRate ) /
                                               ( k == 0 ? 220.0 : 293.66 ) );
            }
            check( std::fabs( found[0] ) < 3.0 && std::fabs( found[1] ) < 3.0 && std::fabs( found[0] - found[1] ) < 5.0,
                   "a tone 40 cents sharp lands in tune: " + std::to_string( found[1] ) + " cents, the tuned one " +
                       std::to_string( found[0] ) );
        }
        else
            check( false, "the tuning test's corpus goes up: " + error );
    }

    // 6. a single-note voice gets the single note, not the chord that holds it (foreign notes cost, Phase 7.2)
    {
        CorpusData         cc;
        std::vector<float> L, R;
        harmonic( { 220.0, 277.18, 329.63 }, 3.0, L, R );
        addClip( cc, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, -1, false, "A major", -1, -1 );
        harmonic( { 220.0 }, 3.0, L, R );
        addClip( cc, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, 57, false, "A3", -1, -1 );
        GrainEngine cg;
        if ( cg.open( cfg, &error ) && cg.upload( cc, 0, &error ) )
        {
            GrainRequest q = request( 0 );
            q.m_template[9] = 0.97f;   // its own note with a little of its fifth, as makeTemplate gives it
            q.m_template[4] = 0.24f;
            q.m_harmony = 0.8f;
            q.m_shift = 0.0f;
            cg.render( &q, 1, 1, out.data() );
            check( cg.choices()[0].m_clip == 1, "a single-note voice takes the single note, not the chord (" +
                                                    std::to_string( cg.choices()[0].m_clip ) + ")" );
        }
        else
            check( false, "the chord test's corpus goes up: " + error );
    }

    // 8. the cloud's phase (30.11.2026): sixty short grains of a sine read at random places add up to the tone when they
    //    start on its running phase, and to a fluttering sum of random phases when they do not
    {
        GrainEngine ag;
        if ( ag.open( cfg, &error ) && ag.upload( c, 0, &error ) )
        {
            double rms[3] = {}, flutter[3] = {};
            for ( int k = 0; k < 3; ++k )
            {
                ag.clearGrains();
                std::vector<float>        got;
                std::vector<GrainRequest> qs;
                std::uint32_t             dice = 77u;
                int                       slot = 0;
                const int                 blocks = static_cast<int>( 1.0 * cfg.sampleRate ) / cfg.blockSize;
                for ( int b = 0; b < blocks; ++b )
                {
                    qs.clear();
                    for ( int g = 0; g < 8; ++g )
                    {
                        GrainRequest q = request( slot );
                        slot = ( slot + 1 ) % cfg.maxGrains;
                        q.m_template[9] = 1.0f;   // A: the 220 Hz clip
                        q.m_harmony = 1.0f;
                        q.m_shift = 0.0f;
                        q.m_length = static_cast<float>( 0.02 * cfg.sampleRate );
                        q.m_flat = 0.0f;
                        q.m_spray = 1.0f;   // anywhere in a second round the unit
                        q.m_gainL = q.m_gainR = 0.05f;
                        dice = dice * 1664525u + 1013904223u;
                        q.m_seed = dice;
                        q.m_onsetSample = static_cast<int>( ( dice >> 8 ) % static_cast<std::uint32_t>( cfg.blockSize ) );
                        if ( k >= 1 )
                        {
                            q.m_flags |= REQ_ALIGN;
                            q.m_alignOverlap = k == 2 ? 60.0f : 0.0f;   // 2: the level given back
                            q.m_alignHz = 220.0f;
                            q.m_alignPhase = static_cast<float>( std::fmod(
                                220.0 * ( static_cast<double>( b ) * cfg.blockSize + q.m_onsetSample ) / cfg.sampleRate,
                                8.0 ) );
                        }
                        qs.push_back( q );
                    }
                    ag.render( qs.data(), static_cast<int>( qs.size() ), cfg.maxGrains, out.data() );
                    got.insert( got.end(), out.begin(), out.begin() + cfg.blockSize );
                }
                got.erase( got.begin(), got.begin() + static_cast<std::ptrdiff_t>( 0.2 * cfg.sampleRate ) );
                double s2 = 0.0;
                for ( float x : got ) s2 += static_cast<double>( x ) * x;
                rms[k] = std::sqrt( s2 / static_cast<double>( got.size() ) );
                // the flutter: the rms of 10 ms stretches against their mean
                std::vector<double> parts;
                const size_t        hop = static_cast<size_t>( 0.01 * cfg.sampleRate );
                for ( size_t i = 0; i + hop <= got.size(); i += hop )
                {
                    double p = 0.0;
                    for ( size_t j = i; j < i + hop; ++j ) p += static_cast<double>( got[j] ) * got[j];
                    parts.push_back( std::sqrt( p / static_cast<double>( hop ) ) );
                }
                double mean = 0.0, var = 0.0;
                for ( double p : parts ) mean += p / static_cast<double>( parts.size() );
                for ( double p : parts ) var += ( p - mean ) * ( p - mean ) / static_cast<double>( parts.size() );
                flutter[k] = std::sqrt( var ) / std::max( mean, 1e-12 );
            }
            check( rms[1] > 3.0 * rms[0] && flutter[1] < 0.5 * flutter[0],
                   "short grains on the running phase add up to the tone: " + std::to_string( rms[1] / rms[0] ) +
                       " times the random phases' level, flutter " + std::to_string( flutter[1] ) + " against " +
                       std::to_string( flutter[0] ) );
            const double db = 20.0 * std::log10( std::max( rms[2], 1e-12 ) / std::max( rms[0], 1e-12 ) );
            check( std::fabs( db ) < 3.0 && flutter[2] < 0.5 * flutter[0],
                   "and, their overlap known, at the random phases' level: " + std::to_string( db ) + " dB, flutter " +
                       std::to_string( flutter[2] ) );
        }
        else
            check( false, "the phase test's corpus goes up: " + error );
    }

    // 9. the strand (30.11.2026): a tone of three partials no single one of which is its pitch (220, 550, 1210 Hz),
    //    held on one place and moved up three semitones, grains of 80 ms every 40 ms: read on where the last grain goes
    //    on best (WSOLA) it stands as the tone (as one long grain of it does: three partials beat in 10 ms of it too);
    //    read at the place every time it beats at the grains' rate; read backwards (Reverse, 01.12.2026) it stands too
    {
        CorpusData         wc;
        std::vector<float> L, R;
        harmonic( { 220.0, 550.0, 1210.0 }, 4.0, L, R );
        addClip( wc, L.data(), R.data(), static_cast<std::int64_t>( L.size() ), 44100.0, 57, false, "A3 bell", -1, -1 );
        GrainEngine wg;
        if ( wg.open( cfg, &error ) && wg.upload( wc, 0, &error ) )
        {
            double    rms[4] = {}, flutter[4] = {};
            const int hop = static_cast<int>( 0.04 * cfg.sampleRate );
            for ( int k = 0; k < 4; ++k )
            {
                wg.clearGrains();
                std::vector<float> got;
                int                slot = 0, next = 0, born = 0;
                const int          blocks = static_cast<int>( 1.2 * cfg.sampleRate ) / cfg.blockSize;
                for ( int b = 0; b < blocks; ++b )
                {
                    GrainRequest q = request( slot );
                    int          count = 0;
                    if ( next < ( b + 1 ) * cfg.blockSize && ( k != 2 || born == 0 ) )
                    {
                        slot = ( slot + 1 ) % cfg.maxGrains;
                        q.m_template[9] = 1.0f;
                        q.m_harmony = 1.0f;
                        q.m_shift = 0.0f;
                        q.m_cents = 300.0f;
                        q.m_length = static_cast<float>( 2 * hop );
                        q.m_shape = 0.0f;
                        q.m_flat = 0.0f;
                        q.m_spray = 0.0f;
                        q.m_scan = 0.0f;
                        q.m_gainL = q.m_gainR = 0.2f;
                        q.m_stream = 0;
                        q.m_onsetSample = next - b * cfg.blockSize;
                        q.m_flags = k == 1 ? REQ_STRAND : k == 3 ? ( REQ_STRAND | REQ_REVERSE ) : REQ_ANCHOR;
                        if ( born > 0 )
                            q.m_flags = k == 1   ? ( REQ_STRAND | REQ_FOLLOW )
                                        : k == 3 ? ( REQ_STRAND | REQ_FOLLOW | REQ_REVERSE )
                                                 : REQ_FOLLOW;
                        q.m_hop = static_cast<float>( hop );
                        q.m_alignHz = static_cast<float>( 220.0 * std::pow( 2.0, 3.0 / 12.0 ) );
                        if ( k == 2 )
                        {   // the tone as it is: one grain over all of it
                            q.m_flags = 0;
                            q.m_length = static_cast<float>( 1.3 * cfg.sampleRate );
                            q.m_flat = 0.95f;
                        }
                        count = 1;
                        ++born;
                        next += hop;
                    }
                    wg.render( &q, count, cfg.maxGrains, out.data() );
                    got.insert( got.end(), out.begin(), out.begin() + cfg.blockSize );
                }
                got.erase( got.begin(), got.begin() + static_cast<std::ptrdiff_t>( 0.2 * cfg.sampleRate ) );
                double s2 = 0.0;
                for ( float x : got ) s2 += static_cast<double>( x ) * x;
                rms[k] = std::sqrt( s2 / static_cast<double>( got.size() ) );
                std::vector<double> parts;
                const size_t        part = static_cast<size_t>( 0.01 * cfg.sampleRate );
                for ( size_t i = 0; i + part <= got.size(); i += part )
                {
                    double p = 0.0;
                    for ( size_t j = i; j < i + part; ++j ) p += static_cast<double>( got[j] ) * got[j];
                    parts.push_back( std::sqrt( p / static_cast<double>( part ) ) );
                }
                double mean = 0.0, var = 0.0;
                for ( double p : parts ) mean += p / static_cast<double>( parts.size() );
                for ( double p : parts ) var += ( p - mean ) * ( p - mean ) / static_cast<double>( parts.size() );
                flutter[k] = std::sqrt( var ) / std::max( mean, 1e-12 );
            }
            check( flutter[1] < flutter[2] + 0.02 && flutter[1] < 0.5 * flutter[0] && rms[1] > 0.0,
                   "a strand read on where its last grain goes on stands as the tone: flutter " +
                       std::to_string( flutter[1] ) + " (the tone's own " + std::to_string( flutter[2] ) + ") against " +
                       std::to_string( flutter[0] ) + " at one place, " +
                       std::to_string( 20.0 * std::log10( std::max( rms[1], 1e-12 ) / std::max( rms[0], 1e-12 ) ) ) +
                       " dB" );
            check( flutter[3] < flutter[2] + 0.02 && rms[3] > 0.7 * rms[1],
                   "and read backwards: flutter " + std::to_string( flutter[3] ) + ", " +
                       std::to_string( 20.0 * std::log10( std::max( rms[3], 1e-12 ) / std::max( rms[1], 1e-12 ) ) ) +
                       " dB against forwards" );
        }
        else
            check( false, "the strand test's corpus goes up: " + error );
    }

    // 7. a quarter of a million slots summed in one block
    GrainEngine big;
    GrainConfig bc = cfg;
    bc.maxGrains = 262144;
    bc.maxRequests = 2048;
    if ( big.open( bc, &error ) && big.upload( c, 0, nullptr ) )
    {
        std::vector<GrainRequest> rs;
        for ( int i = 0; i < 2048; ++i )
        {
            GrainRequest q = request( i * 127 );
            q.m_temperature = 0.3f;
            q.m_length = TestRateF;
            q.m_gainL = q.m_gainR = 1e-3f;
            rs.push_back( q );
        }
        big.render( rs.data(), 2048, 262144, out.data() );
        for ( int k = 0; k < 20; ++k ) big.render( nullptr, 0, 262144, out.data() );
        bool finite = true;
        for ( float x : out ) finite = finite && std::isfinite( x );
        check( finite, "262,144 slots rendered (" + std::to_string( big.lastGpuMs() ) + " ms per block)" );
    }
}

/**
 * @brief Renders an engine offline.
 * @param[in,out] e        the engine
 * @param[in]     seconds  how long
 * @param[out]    L        receives left
 * @param[out]    R        receives right
 */
void run( Engine &e, double seconds, std::vector<float> &L, std::vector<float> &R )
{
    const size_t n = static_cast<size_t>( seconds * DefaultSampleRate );
    L.assign( n, 0.0f );
    R.assign( n, 0.0f );
    for ( size_t i = 0; i < n; i += 512 )
        e.process( L.data() + i, R.data() + i, static_cast<int>( std::min<size_t>( 512, n - i ) ) );
}

/**
 * @brief An engine on the test corpus playing a chord.
 * @param[in] density  grains per second
 * @param[in] seed     the dice
 * @param[out] L       receives left
 * @param[out] R       receives right
 * @return false when it could not be prepared
 */
bool chord( float density, std::uint64_t seed, std::vector<float> &L, std::vector<float> &R )
{
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_seed = seed;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::DENSITY, density );
    e->setParam( ParamIdE::ATTACK, 0.2f );
    e->setParam( ParamIdE::DROPS, 0.0f );
    e->setParam( ParamIdE::SWARM, 0.0f );
    if ( !e->prepare( cfg, nullptr ) ) return false;
    e->setRealtime( false );
    if ( !e->useCorpus( testCorpus() ) ) return false;
    e->noteOn( 57, 0.8f, 0 );
    e->noteOn( 64, 0.8f, 0 );
    run( *e, 6.0, L, R );
    return true;
}

/** @brief The instrument on the test corpus. */
void testEngine()
{
    std::vector<float> L, R, L2, R2;
    if ( !chord( 60.0f, 11, L, R ) )
    {
        check( false, "an engine plays the test corpus" );
        return;
    }
    const LoudnessResult a = measureLoudness( L.data(), R.data(), L.size(), DefaultSampleRate, TestRate );
    bool                 finite = true;
    for ( float x : L ) finite = finite && std::isfinite( x );
    check( finite && a.m_loudest3s > -40.0f && a.m_peakDb < 0.0f,
           "a chord sounds (" + std::to_string( a.m_loudest3s ) + " LUFS, peak " + std::to_string( a.m_peakDb ) + ")" );
    chord( 60.0f, 11, L2, R2 );
    check( L == L2 && R == R2, "the same seed renders the same samples" );
    chord( 3000.0f, 11, L2, R2 );
    const LoudnessResult b = measureLoudness( L2.data(), R2.data(), L2.size(), DefaultSampleRate, TestRate );
    check( std::fabs( a.m_loudest3s - b.m_loudest3s ) < 5.0f,
           "60 and 3000 grains a second sound about as loud (" + std::to_string( a.m_loudest3s ) + ", " +
               std::to_string( b.m_loudest3s ) + ")" );
}

/**
 * @brief The power of a signal at one frequency (Goertzel), as a share of its whole power.
 * @param[in] x     the signal
 * @param[in] hz    the frequency
 * @param[in] rate  the sample rate
 * @return the share, 0 .. 1
 */
double powerAt( const std::vector<float> &x, double hz, double rate )
{
    const double w = TwoPiD * hz / rate, c = 2.0 * std::cos( w );
    double       s1 = 0.0, s2 = 0.0, all = 0.0;
    for ( float v : x )
    {
        const double s = v + c * s1 - s2;
        s2 = s1;
        s1 = s;
        all += static_cast<double>( v ) * v;
    }
    const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return all > 0.0 ? p / ( all * static_cast<double>( x.size() ) / 2.0 ) : 0.0;
}

/** @brief The matrix, the sources and the resonators. */
void testModulation()
{
    ModRow rows[ModRows];
    const int read = modRowsFromText( "lfo1>bright:0.25;random>density:-0.03*macro1;nonsense>bright:1;lfo2>palette:1", rows,
                                      ModRows );
    check( read == 2 && rows[1].m_via == ModSourceE::MACRO1 &&
               modRowsToText( rows, ModRows ) == "lfo1>bright:0.25;random>density:-0.03*macro1",
           "the matrix reads and writes its text (unknown sources and a corpus target left out)" );
    Modulators m;
    m.reset( 3 );
    ModInputs in;
    in.m_lfoRate[0] = 1.0f;
    float lo = 1.0f, hi = -1.0f;
    for ( int i = 0; i < 400; ++i )
    {
        m.advance( 0.005f, in );
        lo = std::min( lo, m.value( ModSourceE::LFO1 ) );
        hi = std::max( hi, m.value( ModSourceE::LFO1 ) );
    }
    check( lo < -0.95f && hi > 0.95f, "an LFO at 1 Hz swings over two seconds" );
    bool             chaos = true;
    float            spanLo[3] = { 1.0f, 1.0f, 1.0f }, spanHi[3] = { -1.0f, -1.0f, -1.0f };
    const ModSourceE moving[3] = { ModSourceE::LENIA1, ModSourceE::RESERVOIR1, ModSourceE::RISSET };
    for ( int i = 0; i < 20000; ++i )
    {   // a note that wanders, so the reservoir has something to answer
        in.m_note = 0.5f + 0.3f * std::sin( 0.0007f * static_cast<float>( i ) );
        m.advance( 0.01f, in );
        for ( int s = 1; s < NumModSources; ++s )
            chaos = chaos && std::isfinite( m.value( static_cast<ModSourceE>( s ) ) ) &&
                    std::fabs( m.value( static_cast<ModSourceE>( s ) ) ) <= 1.0f;
        for ( int k = 0; k < 3; ++k )
        {
            spanLo[k] = std::min( spanLo[k], m.value( moving[k] ) );
            spanHi[k] = std::max( spanHi[k], m.value( moving[k] ) );
        }
    }
    check( chaos, "every source stays finite and in range over 200 s" );
    check( spanHi[0] - spanLo[0] > 0.05f && spanHi[1] - spanLo[1] > 0.05f && spanHi[2] - spanLo[2] > 0.2f,
           "Lenia, the reservoir and Risset's pulse move (" + std::to_string( spanHi[0] - spanLo[0] ) + ", " +
               std::to_string( spanHi[1] - spanLo[1] ) + ", " + std::to_string( spanHi[2] - spanLo[2] ) + ")" );

    // an LFO on the density: the births swing with it
    auto e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::DROPS, 0.0f );
    e->setParam( ParamIdE::ATTACK, 0.05f );
    e->setParam( ParamIdE::DENSITY, 200.0f );
    e->setParam( ParamIdE::LFO1_SHAPE, 4.0f );   // square
    e->setParam( ParamIdE::LFO1_RATE, 0.25f );
    e->setModText( "lfo1>density:0.1" );
    if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
    {
        check( false, "an engine for the matrix" );
        return;
    }
    e->noteOn( 57, 0.8f, 0 );
    std::vector<float> L, R;
    float              least = 1e9f, most = 0.0f;
    for ( int k = 0; k < 8; ++k )
    {
        run( *e, 0.5, L, R );
        const float played = paramFromNorm( ParamIdE::DENSITY, e->playedNorm( ParamIdE::DENSITY ) );
        least = std::min( least, played );
        most = std::max( most, played );
    }
    check( most > 3.0f * least, "an LFO on Density moves it (" + std::to_string( least ) + " .. " + std::to_string( most ) + ")" );

    // the resonators: noise grains through them sing the voice's note
    auto r = std::make_unique<Engine>();
    r->setParam( ParamIdE::AUTO, 0.0f );
    r->setParam( ParamIdE::DROPS, 0.0f );
    r->setParam( ParamIdE::ATTACK, 0.05f );
    r->setParam( ParamIdE::SCALE, 0.0f );
    r->setParam( ParamIdE::NOISE, 1.0f );
    r->setParam( ParamIdE::FOCUS, 1.0f );
    r->setParam( ParamIdE::HALL_SEND, 0.0f );
    r->setParam( ParamIdE::DISTANCE, 0.0f );
    r->setParam( ParamIdE::ECHO, 0.0f );
    r->setParam( ParamIdE::RING, 0.8f );
    // Depth 0: a near voice is dry (Phase 7.3), and with no hall to sustain it the resonated note stands 5-12 times
    // over the noise, not 20 -- the resonators are tested here, the planes in testPlanes
    r->setParam( ParamIdE::PLANE_DEPTH, 0.0f );
    // no floor, ground, sub or bed (01.12.2026): they read the noise too and level themselves by what they hear, and
    // as strands drew other places for the voice the noise's share at 220 Hz moved four-fold without the resonators
    r->setParam( ParamIdE::FLOOR, 0.0f );
    r->setParam( ParamIdE::GROUND, 0.0f );
    r->setParam( ParamIdE::SUB, 0.0f );
    r->setParam( ParamIdE::BED, 0.0f );
    double shares[2];
    for ( int pass = 0; pass < 2; ++pass )
    {
        r->setParam( ParamIdE::RESONANCE, pass == 0 ? 0.0f : 1.0f );
        CorpusData         noiseOnly;
        std::vector<float> nl, nr;
        noise( 4.0, nl, nr );
        addClip( noiseOnly, nl.data(), nr.data(), static_cast<std::int64_t>( nl.size() ), 44100.0, -1, true, "noise", -1, -1 );
        if ( !r->prepare( cfg, nullptr ) || ( r->setRealtime( false ), !r->useCorpus( std::move( noiseOnly ) ) ) )
        {
            check( false, "an engine for the resonators" );
            return;
        }
        r->noteOn( 57, 0.8f, 0 );   // A3, 220 Hz in 12-TET
        run( *r, 3.0, L, R );
        L.erase( L.begin(), L.begin() + TestRate );
        shares[pass] = powerAt( L, 220.0, DefaultSampleRate );
    }
    check( shares[1] > 20.0 * shares[0],
           "Resonance turns noise into the voice's note (220 Hz: " + std::to_string( shares[0] ) + " -> " +
               std::to_string( shares[1] ) + " of the power)" );
}

/**
 * @brief The share of a signal's power under a frequency (two 12 dB low passes in a row).
 * @param[in] x     the signal
 * @param[in] hz    the corner
 * @param[in] rate  the sample rate
 * @return the share, 0 .. 1
 */
double shareUnder( const std::vector<float> &x, float hz, double rate )
{
    Svf a, b;
    a.setQ( hz, 0.5412f, static_cast<float>( rate ) );
    b.setQ( hz, 1.3066f, static_cast<float>( rate ) );
    double low = 0.0, all = 0.0;
    for ( float v : x )
    {
        const float y = b.lp( a.lp( v ) );
        low += static_cast<double>( y ) * y;
        all += static_cast<double>( v ) * v;
    }
    return all > 0.0 ? low / all : 0.0;
}

/** @brief The floor (12.11.2026): a chord up high gets its bass, on the lowest voice's pitch class. */
void testFloor()
{
    double shares[2], ground = 0.0, beside = 0.0;
    for ( int pass = 0; pass < 2; ++pass )
    {
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::DROPS, 0.0f );
        e->setParam( ParamIdE::ATTACK, 0.2f );
        e->setParam( ParamIdE::SCALE, 0.0f );
        e->setParam( ParamIdE::BALANCE, 0.0f );
        e->setParam( ParamIdE::FLOOR, pass == 0 ? 0.0f : 1.0f );
        e->setParam( ParamIdE::GROUND, 0.0f );
        e->setParam( ParamIdE::SUB, 0.0f );
        e->setParam( ParamIdE::BED, 0.0f );   // the floor alone: the bed from C3 (Phase 7.2) holds C3 under 141 Hz
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
        {
            check( false, "an engine for the floor" );
            return;
        }
        e->noteOn( 72, 0.8f, 0 );   // C5 and G5: the ground on C2 (65.4 Hz)
        e->noteOn( 79, 0.8f, 0 );
        std::vector<float> L, R;
        run( *e, 12.0, L, R );
        L.erase( L.begin(), L.begin() + 6 * TestRate );   // FloorMatch listens over seconds
        shares[pass] = shareUnder( L, 141.0f, DefaultSampleRate );
        if ( pass == 1 )
        {
            ground = powerAt( L, 65.406, DefaultSampleRate );
            beside = powerAt( L, 73.416, DefaultSampleRate );   // D2: not in the chord
        }
    }
    // The aims ask for a fifth of the whole under 141 Hz (-7.2 and -22.5 dB); a rest with bass of its own holds more
    check( shares[0] < 0.02 && shares[1] > 0.15 && shares[1] < 0.5,
           "the floor puts a bass under a high chord (under 141 Hz: " + std::to_string( shares[0] ) + " -> " +
               std::to_string( shares[1] ) + " of the power)" );
    check( ground > 0.005 && ground > 4.0 * beside,
           "on the lowest voice's pitch class (65.4 Hz: " + std::to_string( ground ) +
               " of the power, D2 beside it: " + std::to_string( beside ) + ")" );
}

/**
 * @brief A signal's power within some cents of a frequency, as a share of all of it (Goertzel bins summed).
 * @param[in] x      the signal
 * @param[in] hz     the frequency
 * @param[in] cents  how far either side
 * @param[in] rate   the sample rate
 * @return the share, 0 .. 1
 */
double powerNear( const std::vector<float> &x, double hz, double cents, double rate )
{
    const double step = rate / static_cast<double>( x.size() ), r = std::pow( 2.0, cents / 1200.0 );
    double       sum = 0.0;
    for ( double f = hz / r; f <= hz * r; f += step ) sum += powerAt( x, f, rate );
    return sum;
}

/**
 * @brief The four sounds of space (02.12.2026, Sky.h): Saturn's chirps, the Perseus groan, the star's light and the
 *        plasma's hum each sound where they are set, the groan on the root (C2, 65.4 Hz: 10 dB over the gap a
 *        quarter tone up), the star on a C high up; nothing at 0.
 */
void testSky()
{
    auto level = []( std::initializer_list<std::pair<ParamIdE, float>> set, double seconds, std::vector<float> &L,
                     std::vector<float> &R )
    {
        CorpusData         c;
        std::vector<float> a( static_cast<size_t>( 2.0 * 44100.0 ), 0.0f );
        for ( size_t i = 0; i < a.size(); ++i )
            a[i] = 0.2f * static_cast<float>( std::sin( TwoPiD * 220.0 * static_cast<double>( i ) / 44100.0 ) );
        addClip( c, a.data(), a.data(), static_cast<std::int64_t>( a.size() ), 44100.0, 57, false, "A3", -1, -1 );
        c.m_key = "sky test";
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        for ( ParamIdE id : { ParamIdE::AUTO, ParamIdE::DROPS, ParamIdE::GROUND, ParamIdE::BED, ParamIdE::SUB,
                              ParamIdE::FLOOR, ParamIdE::HALL_SEND, ParamIdE::ECHO, ParamIdE::NEAR_KIND } )
            e->setParam( id, 0.0f );
        e->setParam( ParamIdE::SCALE, 0.0f );
        e->setParam( ParamIdE::ROOT, 0.0f );
        for ( const auto &kv : set ) e->setParam( kv.first, kv.second );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( std::move( c ) ) ) ) return false;
        run( *e, seconds, L, R );
        return true;
    };
    std::vector<float> L, R;
    double             groan = 0.0, star = 0.0, sounds[4] = { -200.0, -200.0, -200.0, -200.0 }, quiet = 0.0;
    const ParamIdE     which[4] = { ParamIdE::SATURN, ParamIdE::PERSEUS, ParamIdE::KEPLER, ParamIdE::PLASMA };
    bool               ran = true;
    for ( int k = 0; k < 4 && ran; ++k )
    {
        ran = level( { { which[k], 1.0f }, { ParamIdE::SATURN_STORMS, 0.0f }, { ParamIdE::KEPLER_DEPTH, 0.0f } }, 10.0,
                     L, R );
        if ( !ran ) break;
        L.erase( L.begin(), L.begin() + TestRate );
        double p = 0.0;
        for ( float x : L ) p += static_cast<double>( x ) * x;
        sounds[k] = 10.0 * std::log10( std::max( p / static_cast<double>( L.size() ), 1e-30 ) );
        if ( which[k] == ParamIdE::PERSEUS )
            groan = 10.0 * std::log10( std::max( powerAt( L, 65.406, DefaultSampleRate ), 1e-30 ) /
                                       std::max( powerAt( L, 67.32, DefaultSampleRate ), 1e-30 ) );
        if ( which[k] == ParamIdE::KEPLER )   // the star's note: a C over E6 (C7, 2093 Hz) or under it (C6)
            star = 10.0 * std::log10( std::max( powerAt( L, 2093.0, DefaultSampleRate ) + powerAt( L, 1046.5, DefaultSampleRate ), 1e-30 ) /
                                      std::max( powerAt( L, 1480.0, DefaultSampleRate ), 1e-30 ) );
    }
    if ( ran && level( {}, 3.0, L, R ) )
        for ( float x : L ) quiet = std::max( quiet, static_cast<double>( std::fabs( x ) ) );
    // each at its knob's 1 within -38 .. -20 dBFS: the first levels had them 13 .. 27 dB lower, and in the presets
    // (knobs 0.25 .. 0.45) they went under the grains
    bool heard = true;
    for ( double s : sounds ) heard = heard && s > -38.0 && s < -20.0;
    check( ran && groan > 10.0 && star > 20.0 && heard && quiet < 1e-6,
           "the sky: Saturn, Perseus (on the root), the star (on a C), the plasma sound; nothing at 0 (" +
               std::to_string( sounds[0] ) + " / " + std::to_string( sounds[1] ) + " / " + std::to_string( sounds[2] ) +
               " / " + std::to_string( sounds[3] ) + " dBFS, groan " + std::to_string( groan ) + " dB, star " +
               std::to_string( star ) + " dB, " + std::to_string( quiet ) + " off)" );
}

/**
 * @brief The ground's harmonics (Phase 7.1, 18.11.2026): from a harmonic clip, a ground on D2 keeps its octave and
 *        the fifth above it within 12 dB of its fundamental, and its fifth harmonic -- a major third, F#4 -- 30 dB
 *        under it.
 */
void testGroundHarmonics()
{
    CorpusData         c;
    std::vector<float> L, R;
    {   // A2 with twelve harmonics, each at 1/n
        const size_t n = static_cast<size_t>( 4.0 * 44100.0 );
        L.assign( n, 0.0f );
        for ( size_t i = 0; i < n; ++i )
            for ( int h = 1; h <= 12; ++h )
                L[i] += 0.25f / static_cast<float>( h ) *
                        static_cast<float>(
                            std::sin( TwoPiD * 110.0 * h * static_cast<double>( i ) / 44100.0 ) );
        R = L;
        addClip( c, L.data(), R.data(), static_cast<std::int64_t>( n ), 44100.0, 45, false, "A2 harmonic", -1, -1 );
    }
    c.m_key = "harmonic test";
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::DROPS, 0.0f );
    e->setParam( ParamIdE::ATTACK, 0.2f );
    e->setParam( ParamIdE::SCALE, 0.0f );
    e->setParam( ParamIdE::BALANCE, 0.0f );
    e->setParam( ParamIdE::TAME, 0.0f );
    e->setParam( ParamIdE::LEVELER, 0.0f );
    e->setParam( ParamIdE::BED, 0.0f );
    e->setParam( ParamIdE::OCTAVES, 0.0f );
    e->setParam( ParamIdE::REGISTER, 1.0f );   // the voice's grains on D5, away from the ground's partials
    e->setParam( ParamIdE::FLOOR, 0.0f );
    e->setParam( ParamIdE::GROUND, 1.0f );
    e->setParam( ParamIdE::SUB, 0.0f );
    if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( std::move( c ) ) ) )
    {
        check( false, "an engine for the ground's harmonics" );
        return;
    }
    e->noteOn( 74, 0.8f, 0 );   // D5: the ground on D2 (73.4 Hz)
    // eighteen seconds measured, both sides' power: the ground is two halves, left and right (Phase 7.3) -- on the
    // middle, how the halves' partials met moved the fifth by 4 dB (-8.4 .. -12.5 dB as the voice's grains or strands
    // drew other dice before the ground's, 01.12.2026)
    run( *e, 24.0, L, R );
    L.erase( L.begin(), L.begin() + 6 * TestRate );
    R.erase( R.begin(), R.begin() + 6 * TestRate );
    const double f0 = 73.416;
    auto         both = [&]( double hz )
    { return 0.5 * ( powerNear( L, hz, 25.0, DefaultSampleRate ) + powerNear( R, hz, 25.0, DefaultSampleRate ) ); };
    const double p1 = both( f0 ), p2 = both( 2.0 * f0 ), p3 = both( 3.0 * f0 ), p5 = both( 5.0 * f0 );
    auto         db = []( double a, double b )
    { return std::to_string( 10.0 * std::log10( std::max( a, 1e-30 ) / std::max( b, 1e-30 ) ) ); };
    check( p1 > 0.01 && p2 > p1 / 16.0 && p3 > p1 / 16.0,
           "the ground keeps its octave and fifth (147 Hz " + db( p2, p1 ) + " dB, 220 Hz " + db( p3, p1 ) +
               " dB against 73.4 Hz, " + std::to_string( p1 ) + " of the power)" );
    check( p5 < p1 / 1000.0, "and not its major third (367 Hz " + db( p5, p1 ) + " dB)" );
}

/**
 * @brief The share of a signal's power over a frequency (two 12 dB high passes in a row).
 * @param[in] x     the signal
 * @param[in] hz    the corner
 * @param[in] rate  the sample rate
 * @return the share, 0 .. 1
 */
double shareOver( const std::vector<float> &x, float hz, double rate )
{
    Svf a, b;
    a.setQ( hz, 0.5412f, static_cast<float>( rate ) );
    b.setQ( hz, 1.3066f, static_cast<float>( rate ) );
    double high = 0.0, all = 0.0;
    for ( float v : x )
    {
        float lp, bp, h1, h2;
        a.tick( v, lp, bp, h1 );
        b.tick( h1, lp, bp, h2 );
        high += static_cast<double>( h2 ) * h2;
        all += static_cast<double>( v ) * v;
    }
    return all > 0.0 ? high / all : 0.0;
}

/**
 * @brief The bed and the tamed highs (13.11.2026): a single voice gets a bed under it, as much as it leaves room
 *        for; noisy grains' air is taken down toward Robert Rich's.
 *
 * The bed is read off its own layer, against the voice's (25.12.2026). Until then the check asked for 1.26 times the
 * power with the bed on. But some of the voice's strands sound the bed's own note, and these are sines: whether the two
 * add or cancel was chance. The strands' new choice (setPathChoice) took the sum from x1.71 to x1.25, with the bed's
 * layer the same to the last digit, -36.28 dB, and the voice's at -30.50 and -31.24 dB; without the phases the sums would
 * have been x1.28 and x1.33. With the bed off its layer is silent.
 */
void testBedAndTame()
{
    double layer[2] = {}, air[2] = {};   // layer: the bed's and the voice's, of what plays together
    for ( int pass = 0; pass < 4; ++pass )
    {
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::DROPS, 0.0f );
        e->setParam( ParamIdE::ATTACK, 0.2f );
        e->setParam( ParamIdE::FLOOR, 0.0f );
        e->setParam( ParamIdE::GROUND, 0.0f );
        e->setParam( ParamIdE::SUB, 0.0f );
        e->setParam( ParamIdE::LEVELER, 0.0f );
        if ( pass < 2 )
        {
            e->setParam( ParamIdE::BED, 1.0f );
            e->setLayerMix( 0u, 1u << ( pass == 0 ? LAYER_BED : LAYER_PLAYED ) );
        }
        else
        {   // the noise clip and every grain bright and noisy: air far over Rich's
            e->setParam( ParamIdE::BED, 0.0f );
            e->setParam( ParamIdE::NOISE, 1.0f );
            e->setParam( ParamIdE::BRIGHT, 1.0f );
            e->setParam( ParamIdE::BALANCE, 0.0f );
            e->setParam( ParamIdE::TAME, pass == 2 ? 0.0f : 1.0f );
        }
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
        {
            check( false, "an engine for the bed" );
            return;
        }
        // one voice: A3 -- for the bed A4 (01.12.2026): the bed from C3 played its A3, and a voice of a few strands
        // of these sines and the bed's long grains on one pitch added or cancelled as their phases met (x1.1 .. x2.6)
        e->noteOn( pass < 2 ? 69 : 57, 0.8f, 0 );
        std::vector<float> L, R;
        run( *e, 16.0, L, R );
        L.erase( L.begin(), L.begin() + 8 * TestRate );   // the bed comes in over seconds, the tamer listens over six
        double p = 0.0;
        for ( float v : L ) p += static_cast<double>( v ) * v;
        if ( pass < 2 )
            layer[pass] = p / static_cast<double>( L.size() );
        else
            air[pass - 2] = shareOver( L, 5700.0f, DefaultSampleRate );
    }
    check( layer[1] > 0.0 && layer[0] > 0.1 * layer[1],
           "a single voice gets a bed, at most 10 dB below it (the bed " +
               std::to_string( 10.0 * std::log10( layer[0] + 1e-30 ) ) + " dB, the voice " +
               std::to_string( 10.0 * std::log10( layer[1] + 1e-30 ) ) + " dB)" );
    check( air[1] < 0.6 * air[0] && air[0] > 0.0, "Tame takes the noise's air down (" + std::to_string( air[0] ) +
                                                      " -> " + std::to_string( air[1] ) +
                                                      " of the power over 5.7 kHz)" );
}

/**
 * @brief The correlation of two channels in a band: their cross spectrum over Hann segments of 8192.
 * @param[in] L     left
 * @param[in] R     right
 * @param[in] lo    the band's lower edge, Hz
 * @param[in] hi    its upper edge
 * @param[in] rate  their rate
 * @return -1 .. 1
 */
double bandCorrelation( const std::vector<float> &L, const std::vector<float> &R, double lo, double hi, double rate )
{
    constexpr int      W = 8192;
    RealFft            fft( W );
    std::vector<float> a( W ), b( W ), ar( W ), ai( W ), br( W ), bi( W );
    double             lr = 0.0, ll = 0.0, rr = 0.0;
    for ( size_t at = 0; at + W <= L.size(); at += W / 2 )
    {
        for ( int i = 0; i < W; ++i )
        {
            const float w = 0.5f - 0.5f * std::cos( TwoPi * static_cast<float>( i ) / W );
            a[static_cast<size_t>( i )] = L[at + static_cast<size_t>( i )] * w;
            b[static_cast<size_t>( i )] = R[at + static_cast<size_t>( i )] * w;
        }
        fft.forward( a.data(), ar.data(), ai.data() );
        fft.forward( b.data(), br.data(), bi.data() );
        for ( int k = 1; k < W / 2; ++k )
        {
            const double f = k * rate / W;
            if ( f < lo || f > hi ) continue;
            const size_t s = static_cast<size_t>( k );
            lr += static_cast<double>( ar[s] ) * br[s] + static_cast<double>( ai[s] ) * bi[s];
            ll += static_cast<double>( ar[s] ) * ar[s] + static_cast<double>( ai[s] ) * ai[s];
            rr += static_cast<double>( br[s] ) * br[s] + static_cast<double>( bi[s] ) * bi[s];
        }
    }
    return ll > 0.0 && rr > 0.0 ? lr / std::sqrt( ll * rr ) : 1.0;
}

/**
 * @brief The planes (Phase 7.3): a note played by hand stands near -- its grains within 0.1 of its place and near --
 *        and the ground, in two halves, is wide in the lows.
 */
void testPlanes()
{
    {
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::DROPS, 0.0f );
        e->setParam( ParamIdE::BED, 0.0f );
        e->setParam( ParamIdE::PLANE_DEPTH, 1.0f );
        e->setParam( ParamIdE::WIDTH, 0.6f );
        e->setParam( ParamIdE::SWARM, 0.0f );
        e->setParam( ParamIdE::DISTANCE, 0.5f );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
        {
            check( false, "an engine for the planes" );
            return;
        }
        e->noteOn( 64, 0.8f, 0 );
        std::vector<float> L, R;
        run( *e, 4.0, L, R );
        std::vector<GrainDot> dots;
        e->grainDots( dots, 0.0 );
        float lo = 2.0f, hi = -2.0f, farMost = 0.0f;
        int   count = 0;
        for ( const GrainDot &d : dots )
            if ( d.m_voice >= 0 && d.m_voice < MaxVoices )
            {
                lo = std::min( lo, d.m_pan );
                hi = std::max( hi, d.m_pan );
                farMost = std::max( farMost, d.m_far );
                ++count;
            }
        check( count > 10 && hi - lo <= 0.2f && farMost <= 0.2f,
               "a near voice's grains keep to its place (" + std::to_string( count ) + " grains, pans " +
                   std::to_string( lo ) + " .. " + std::to_string( hi ) + ", far at most " + std::to_string( farMost ) +
                   ")" );
    }
    {
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::DROPS, 0.0f );
        e->setParam( ParamIdE::BED, 0.0f );
        e->setParam( ParamIdE::SUB, 0.0f );
        e->setParam( ParamIdE::FLOOR, 1.0f );
        e->setParam( ParamIdE::GROUND, 1.0f );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
        {
            check( false, "an engine for the ground's width" );
            return;
        }
        e->noteOn( 72, 0.8f, 0 );   // C5 and G5 over a ground on C2
        e->noteOn( 79, 0.8f, 0 );
        std::vector<float> L, R;
        run( *e, 16.0, L, R );
        L.erase( L.begin(), L.begin() + 6 * TestRate );
        R.erase( R.begin(), R.begin() + 6 * TestRate );
        const double c = bandCorrelation( L, R, 56.0, 250.0, DefaultSampleRate );
        check( c < 0.5, "the ground in two halves is wide: correlation 56-250 Hz " + std::to_string( c ) );
    }
}

/** @brief A glide (12.11.2026): the sound moves from one setting to the next over its time, not at once. */
void testGlide()
{
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::DROPS, 0.0f );
    e->setParam( ParamIdE::DENSITY, 20.0f );
    e->setModText( "" );
    if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
    {
        check( false, "an engine for the glide" );
        return;
    }
    e->noteOn( 57, 0.8f, 0 );
    std::vector<float> L, R;
    run( *e, 0.5, L, R );
    e->beginGlide( 2.0 );
    e->setParam( ParamIdE::DENSITY, 2000.0f );
    const float before = paramFromNorm( ParamIdE::DENSITY, e->playedNorm( ParamIdE::DENSITY ) );
    run( *e, 1.0, L, R );
    const float middle = paramFromNorm( ParamIdE::DENSITY, e->playedNorm( ParamIdE::DENSITY ) );
    run( *e, 1.5, L, R );
    const float after = paramFromNorm( ParamIdE::DENSITY, e->playedNorm( ParamIdE::DENSITY ) );
    check( before < 25.0f && middle > 60.0f && middle < 1500.0f && after > 1990.0f,
           "a glide moves Density over its time (" + std::to_string( before ) + ", " + std::to_string( middle ) + ", " +
               std::to_string( after ) + ")" );
    // the map: on a preset's own point the blend is that preset
    MapBlender    blender;
    MorphState    s;
    MapNeighbours around;
    float         x, y;
    presetMapPosition( 42, x, y );
    blender.blend( x, y, 0.3f, s, &around );
    ParamValues v;
    presetValues( 42, v );
    check( around.m_count > 0 && around.m_index[0] == 42 && around.m_weight[0] > 0.9f &&
               std::fabs( s.m_values[ParamIdE::DENSITY] - v[ParamIdE::DENSITY] ) < 0.05f * v[ParamIdE::DENSITY],
           "on a preset's point the map plays that preset (" + std::to_string( around.m_weight[0] ) + ")" );
    Journey j;
    check( numBuiltinJourneys() > 40 && j.parse( builtinJourneyText( 0 ) ) && !j.m_steps.empty() &&
               findPreset( j.m_steps[0].m_preset ) >= 0,
           "the journeys read and name presets of the bank (" + std::to_string( numBuiltinJourneys() ) + ")" );
    Route route;
    check( numRoutePresets() > 5 && route.parse( routePreset( 0 ).m_points ) && route.count() > 2,
           "the routes read (" + std::to_string( numRoutePresets() ) + ")" );
}

/** @brief The instrument on the library, where it is installed. */
void testLibrary()
{
    if ( findLibrary().empty() )
    {
        std::printf( "skip  the library is not installed\n" );
        return;
    }
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_corpusBytes = 128u << 20;
    e->setParam( ParamIdE::PALETTE, 0.0f );
    e->setParam( ParamIdE::PALETTE_CLIPS, 6.0f );
    e->setParam( ParamIdE::ATTACK, 0.5f );
    if ( !e->prepare( cfg, nullptr ) )
    {
        check( false, "an engine opens for the library" );
        return;
    }
    e->setRealtime( false );
    const bool loaded = e->waitCorpus( 120.0 );
    const auto s = e->corpusStatus();
    check( loaded && s.m_clips == 6 && s.m_units > 100,
           "six clips of Bowls & Bells load (" + std::to_string( s.m_units ) + " units)" );
    e->requestFill();
    std::vector<float> L, R;
    run( *e, 8.0, L, R );
    const LoudnessResult lr = measureLoudness( L.data(), R.data(), L.size(), DefaultSampleRate, 96000 );
    check( lr.m_loudest3s > -45.0f, "the conductor plays them (" + std::to_string( lr.m_loudest3s ) + " LUFS)" );
}

/**
 * @brief The Master is a volume (Phase 7.4, 21.11.2026): the instrument hears its loudness as before the Master as set,
 *        so a preset levelled down plays the piece the bank measured at 0 dB -- the Loudness source the same at 0 and
 *        at -12 dB (heard after the Master it read 0.2 lower), the output 12 dB apart.
 */
void testHeardBeforeMaster()
{
    if ( findLibrary().empty() )
    {
        std::printf( "skip  the library is not installed\n" );
        return;
    }
    float heard[2] = {}, loud[2] = {};
    for ( int k = 0; k < 2; ++k )
    {
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_corpusBytes = 128u << 20;
        e->setParam( ParamIdE::PALETTE, 0.0f );
        e->setParam( ParamIdE::PALETTE_CLIPS, 6.0f );
        e->setParam( ParamIdE::ATTACK, 0.5f );
        e->setParam( ParamIdE::MASTER, k == 0 ? 0.0f : -12.0f );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->waitCorpus( 120.0 ) ) )
        {
            check( false, "an engine opens for the library" );
            return;
        }
        e->requestFill();
        std::vector<float> L, R;
        run( *e, 8.0, L, R );
        heard[k] = e->sourceValue( ModSourceE::LOUDNESS );
        loud[k] = measureLoudness( L.data(), R.data(), L.size(), DefaultSampleRate, 96000 ).m_integrated;
    }
    check( std::fabs( heard[0] - heard[1] ) < 0.03f && heard[0] > 0.05f,
           "the Loudness it hears is the same at Master 0 and -12 dB (" + std::to_string( heard[0] ) + ", " +
               std::to_string( heard[1] ) + ")" );
    check( std::fabs( loud[0] - loud[1] - 12.0f ) < 1.5f,
           "and the output 12 dB apart (" + std::to_string( loud[0] - loud[1] ) + " dB)" );
}
}   // namespace

/**
 * @brief The leveler (Phase 7.3): the form passes, an outlier is caught -- a swell of 4 dB over 120 s keeps more than 3,
 *        a strike 15 dB over the long level is taken down by 5 dB at least.
 */
void testLeveler()
{
    const float block = 1024.0f / TestRateF;
    {
        GrainLeveler lev;
        float        lo = 1e9f, hi = -1e9f;
        for ( int b = 0; b * block < 600.0f; ++b )
        {
            const float t = b * block, in = -30.0f + 2.0f * std::sin( TwoPi * t / 120.0f );
            const float out = in + lev.process( in, block, 0.6f );
            if ( t > 360.0f )
            {
                lo = std::min( lo, out );
                hi = std::max( hi, out );
            }
        }
        check( hi - lo > 3.0f, "the leveler lets a swell of 4 dB over two minutes through (" +
                                   std::to_string( hi - lo ) + " dB left)" );
    }
    {
        GrainLeveler lev;
        float        cut = 0.0f;
        for ( int b = 0; b * block < 200.0f; ++b )
        {
            const float t = b * block, in = t > 180.0f ? -15.0f : -30.0f;
            const float g = lev.process( in, block, 0.6f );
            if ( t > 185.0f ) cut = std::min( cut, g );
        }
        check( cut < -5.0f, "and catches a strike 15 dB over its level (" + std::to_string( cut ) + " dB)" );
    }
}

/**
 * @brief An engine for the conductors' audit: no corpus, nothing rendered.
 * @param[in] seed  the dice
 * @return the engine, or null
 */
std::unique_ptr<Engine> conductorEngine( std::uint64_t seed )
{
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 4096;
    cfg.m_corpusBytes = 1u << 20;
    cfg.m_seed = seed;
    if ( !e->prepare( cfg, nullptr ) ) return nullptr;
    e->setRealtime( false );
    return e;
}

/**
 * @brief Whether two pitches rub: a semitone, a major seventh or a tritone apart (in cents, folded into the octave).
 * @param[in] a  Hz
 * @param[in] b  Hz
 * @return true when they rub
 */
bool rubbing( double a, double b )
{
    double c = std::fmod( std::fabs( 1200.0 * std::log2( a / b ) ), 1200.0 );
    c = std::min( c, 1200.0 - c );
    return ( c > 25.0 && c < 150.0 ) || c > 550.0;
}

/**
 * @brief The conductors (Phase 7.5, after Noctuary's testConductorsListen and testConductorOwnVoices).
 *
 * Two conductors that hear each other: the second on the fifth, both Free, three seeds of an hour without audio
 * (auditConductor) -- the share of the time a note of one stands a semitone, a major seventh or a tritone from a note of
 * the other, within two octaves, is small (Noctuary: 41 % before they heard each other, none with the veto). A conductor
 * that hears its own notes: three notes at Consonance 0.95 hold no minor second or ninth among them. And the second
 * conductor's notes stand on the far plane.
 */
void testConductors()
{
    double rub = 0.0, both = 0.0;
    for ( std::uint64_t seed : { 1151ull, 1152ull, 1153ull } )
    {
        auto e = conductorEngine( seed );
        if ( !e )
        {
            check( false, "an engine for the conductors" );
            return;
        }
        e->setParam( ParamIdE::AUTO, 1.0f );
        e->setParam( ParamIdE::AUTO_MODE, 0.0f );
        e->setParam( ParamIdE::AUTO_RATE, 20.0f );
        e->setParam( ParamIdE::AUTO_NOTES, 3.0f );
        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e->setParam( ParamIdE::BRAIN2_INTERVAL, 7.0f );
        e->setParam( ParamIdE::BRAIN2_NOTES, 2.0f );
        e->setParam( ParamIdE::BRAIN2_RATE, 15.0f );
        e->setParam( ParamIdE::PIECE_RESTS, 0.0f );   // both all the time: what they do to each other is asked here
        std::map<int, double> held[3];                // per conductor: note -> Hz
        double                last = 0.0;
        auto                  tally = [&]( double now )
        {
            if ( now > 60.0 && !held[1].empty() && !held[2].empty() )
            {
                const double dt = now - std::max( last, 60.0 );
                bool         r = false;
                for ( const auto &a : held[1] )
                    for ( const auto &b : held[2] )
                        r = r || ( std::fabs( 1200.0 * std::log2( a.second / b.second ) ) < 2400.0 &&
                                   rubbing( a.second, b.second ) );
                both += dt;
                if ( r ) rub += dt;
            }
            last = now;
        };
        e->auditConductor( 3600.0, 0.005,
                           [&]( double at, int which, const BrainEvent &ev )
                           {
                               tally( at );
                               if ( ev.m_type == BrainEvent::TypeE::NOTE_ON )
                                   held[which][ev.m_note] = e->frequencyOf( ev.m_note );
                               else
                                   held[which].erase( ev.m_note );
                           } );
        tally( 3600.0 );
    }
    const double share = 100.0 * rub / std::max( both, 1.0 );
    std::printf(
        "  [probe] %.1f %% of %.0f s with both sounding: a semitone, a major seventh or a tritone across them\n", share,
        both );
    check( both > 3.0 * 3000.0, "conductors: both sound most of the three hours" );
    check( share < 3.0, "conductors: the two hear each other and seldom rub (" + std::to_string( share ) + " %)" );

    double own = 0.0, sounding = 0.0;
    for ( std::uint64_t seed : { 1171ull, 1172ull, 1173ull } )
    {
        auto e = conductorEngine( seed );
        if ( !e )
        {
            check( false, "an engine for the conductor" );
            return;
        }
        e->setParam( ParamIdE::AUTO, 1.0f );
        e->setParam( ParamIdE::AUTO_MODE, 0.0f );
        e->setParam( ParamIdE::AUTO_RATE, 12.0f );
        e->setParam( ParamIdE::AUTO_NOTES, 3.0f );
        e->setParam( ParamIdE::CONSONANCE, 0.95f );
        std::map<int, double> held;
        double                last = 0.0;
        auto                  tally = [&]( double now )
        {
            if ( now > 60.0 && held.size() >= 2 )
            {
                const double dt = now - std::max( last, 60.0 );
                bool         r = false;
                for ( auto a = held.begin(); a != held.end(); ++a )
                    for ( auto b = std::next( a ); b != held.end(); ++b )
                    {
                        const double d = std::fabs( 1200.0 * std::log2( a->second / b->second ) );
                        r = r || ( d > 25.0 && d < 150.0 ) || ( d > 1225.0 && d < 1350.0 );
                    }
                sounding += dt;
                if ( r ) own += dt;
            }
            last = now;
        };
        e->auditConductor( 3600.0, 0.005,
                           [&]( double at, int which, const BrainEvent &ev )
                           {
                               if ( which != 1 ) return;
                               tally( at );
                               if ( ev.m_type == BrainEvent::TypeE::NOTE_ON )
                                   held[ev.m_note] = e->frequencyOf( ev.m_note );
                               else
                                   held.erase( ev.m_note );
                           } );
        tally( 3600.0 );
    }
    const double ownShare = 100.0 * own / std::max( sounding, 1.0 );
    std::printf( "  [probe] Free, three notes at Consonance 0.95: %.1f %% of %.0f s with a minor second or ninth\n",
                 ownShare, sounding );
    check( sounding > 3.0 * 3000.0 && ownShare < 2.0,
           "conductor: set consonant, it puts no minor second beside its own notes (" + std::to_string( ownShare ) +
               " %)" );

    {   // the second conductor's notes stand on the far plane
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::DROPS, 0.0f );
        e->setParam( ParamIdE::BED, 0.0f );
        e->setParam( ParamIdE::PLANE_DEPTH, 1.0f );
        e->setParam( ParamIdE::DISTANCE, 0.5f );
        e->setParam( ParamIdE::SWARM, 0.0f );
        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e->setParam( ParamIdE::BRAIN2_RATE, 3.0f );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
        {
            check( false, "an engine for the second conductor" );
            return;
        }
        std::vector<float> L, R;
        run( *e, 12.0, L, R );
        std::vector<GrainDot> dots;
        e->grainDots( dots, 0.0 );
        float nearest = 2.0f;
        int   count = 0;
        for ( const GrainDot &d : dots )
            if ( d.m_voice >= 0 && d.m_voice < MaxVoices )
            {
                nearest = std::min( nearest, d.m_far );
                ++count;
            }
        check( count > 10 && nearest >= 0.7f, "the second conductor's notes stand far (" + std::to_string( count ) +
                                                  " grains, the nearest at " + std::to_string( nearest ) + ")" );
    }
}

/**
 * @brief The figures (Phase 7.5, after Empyrean's test 114).
 *
 * Against both conductors in a tuning whose keys snap (JI 7-limit on D, the default), the second on the fifth with
 * chords of its own, four figures that change, chords that move, an hour without audio: no figure note begins a
 * semitone, a major seventh or a tritone from a note either conductor sounds unless it is one of their notes, and a
 * good share of them stand on one. As played, their grains stand near the ear on streams of their own.
 */
void testFigures()
{
    {
        auto e = conductorEngine( 1191ull );
        if ( !e )
        {
            check( false, "an engine for the figures" );
            return;
        }
        e->setParam( ParamIdE::AUTO, 1.0f );
        e->setParam( ParamIdE::AUTO_MODE, 1.0f );
        e->setParam( ParamIdE::AUTO_RATE, 15.0f );   // the chord moves
        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e->setParam( ParamIdE::BRAIN2_INTERVAL, 7.0f );
        e->setParam( ParamIdE::BRAIN2_NOTES, 3.0f );
        e->setParam( ParamIdE::BRAIN2_RATE, 12.0f );
        e->setParam( ParamIdE::FIGURES, 4.0f );
        e->setParam( ParamIdE::FIGURE_EVERY, 6.0f );
        e->setParam( ParamIdE::FIGURE_NOTES, 5.0f );
        e->setParam( ParamIdE::FIGURE_PACE, 0.6f );
        e->setParam( ParamIdE::FIGURE_CHANGE, 0.5f );
        e->auditConductor( 3600.0, 0.01, []( double, int, const BrainEvent & ) {} );
        const int notes = e->figureNotes(), clashes = e->figureClashes(), tones = e->figureChordTones();
        std::printf( "  [probe] %d figure notes in an hour, %d rubbing against a conductor's, %d on one\n", notes,
                     clashes, tones );
        check( notes > 1000 && clashes == 0, "figures: no note rubs against either conductor, in a tuning whose keys "
                                             "snap (" +
                                                 std::to_string( clashes ) + " of " + std::to_string( notes ) + ")" );
        check( tones * 3 >= notes, "figures: a third of their notes or more on a conductor's note" );
    }
    {   // as played: near, on their own streams
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        e->setParam( ParamIdE::AUTO, 1.0f );
        e->setParam( ParamIdE::AUTO_RATE, 8.0f );
        e->setParam( ParamIdE::DROPS, 0.0f );
        e->setParam( ParamIdE::FIGURES, 2.0f );
        e->setParam( ParamIdE::FIGURE_EVERY, 6.0f );
        e->setParam( ParamIdE::FIGURE_PACE, 0.5f );
        e->setParam( ParamIdE::FIGURE_DEPTH, 0.1f );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
        {
            check( false, "an engine for the figures as played" );
            return;
        }
        std::vector<float> L, R;
        run( *e, 30.0, L, R );
        std::vector<GrainDot> dots;
        e->grainDots( dots, 0.0 );
        float farMost = 0.0f;
        int   count = 0;
        for ( const GrainDot &d : dots )
            if ( d.m_voice >= FigureStream && d.m_voice < FigureStream + FigureVoices )
            {
                farMost = std::max( farMost, d.m_far );
                ++count;
            }
        check( e->figureNotes() > 5 && count > 10 && farMost <= 0.2f,
               "figures as played: near, on their own streams (" + std::to_string( e->figureNotes() ) + " notes, " +
                   std::to_string( count ) + " grains, far at most " + std::to_string( farMost ) + ")" );
    }
}

/**
 * @brief The conductors' arrival repairs (plan F1b, Noctuary c93cf69; Engine::setArriveMask, 20.11.2026).
 *
 * Without the card (an engine never prepared, seeded with seedConductors): a long Attack under conductors that move
 * fast -- Chords exchanging every few seconds, Free with its room full, Layers -- half an hour each. With all four
 * repairs (15, the default: an engine never told of a mask plays every event the same) fewer notes are let go before
 * their attack has brought them in than with none (0).
 */
void testArrival()
{
    struct Case
    {
        float m_mode, m_rate, m_notes, m_layers;
    };
    const Case cases[] = { { 1.0f, 3.0f, 4.0f, 0.0f }, { 0.0f, 3.0f, 3.0f, 0.0f }, { 0.0f, 5.0f, 5.0f, 0.9f } };
    auto       play = [&]( const Case &c, int mask, std::uint64_t &hash )
    {
        auto e = std::make_unique<Engine>();
        e->setParam( ParamIdE::AUTO, 1.0f );
        e->setParam( ParamIdE::AUTO_MODE, c.m_mode );
        e->setParam( ParamIdE::AUTO_RATE, c.m_rate );
        e->setParam( ParamIdE::AUTO_NOTES, c.m_notes );
        e->setParam( ParamIdE::BRAIN_LAYERS, c.m_layers );
        e->setParam( ParamIdE::ATTACK, 6.0f );
        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e->setParam( ParamIdE::BRAIN2_RATE, 4.0f );
        if ( mask >= 0 ) e->setArriveMask( mask );
        e->seedConductors( 2011 );
        e->requestFill();
        std::map<std::pair<int, int>, double> on;
        int                                   shortNotes = 0;
        hash = 1469598103934665603ull;
        e->auditConductor( 1800.0, 128.0 / DefaultSampleRate,
                           [&]( double t, int which, const BrainEvent &ev )
                           {
                               const bool start = ev.m_type == BrainEvent::TypeE::NOTE_ON;
                               hash = ( hash ^ static_cast<std::uint64_t>( std::llround( t * DefaultSampleRate ) ) ) * 1099511628211ull;
                               hash = ( hash ^ static_cast<std::uint64_t>( which * 256 + ev.m_note * 2 + start ) ) *
                                      1099511628211ull;
                               if ( which == 3 ) return;
                               const auto key = std::make_pair( which, ev.m_note );
                               if ( start )
                                   on[key] = t;
                               else if ( auto it = on.find( key ); it != on.end() )
                               {
                                   if ( t - it->second < 6.0 ) ++shortNotes;
                                   on.erase( it );
                               }
                           } );
        return shortNotes;
    };
    int before = 0, after = 0;
    for ( const Case &c : cases )
    {
        std::uint64_t untold = 0, zero = 0, all = 0;
        play( c, -1, untold );
        before += play( c, 0, zero );
        after += play( c, 15, all );
        check( untold == all, "arrival: the engine plays all four repairs by default" );
    }
    std::printf( "  [probe] notes let go before a 6 s attack, three settings, half an hour each: %d without the "
                 "repairs, %d with all four\n",
                 before, after );
    check( before > 20 && after * 3 < before, "arrival: the repairs keep most notes until they have arrived (" +
                                                  std::to_string( before ) + " -> " + std::to_string( after ) + ")" );
}

/**
 * @brief The figures' notes arrive and are no restrikes (Empyrean d9c2fc3 and f3cea79, tests 123 and 124).
 *
 * Without the card: four figures on short loops, once struck (0.5 s pace under a 0.6 s attack) and once sung (2.5 s
 * under 3.5 s), in JI 7-limit (keys snap), half an hour each. No figure note begins on a pitch a figure still sounds --
 * held, or let go less than 22/60 of Figure Release before (22 dB down) -- and none is held for less than twice its
 * attack.
 */
void testFigureNotes()
{
    int notes = 0, restrikes = 0, shortNotes = 0, moved = 0, left = 0;
    for ( const float attack : { 0.6f, 3.5f } )
    {
        const float pace = attack < 1.0f ? 0.5f : 2.5f, release = attack < 1.0f ? 3.0f : 8.0f;
        auto        e = std::make_unique<Engine>();
        e->setParam( ParamIdE::AUTO, 1.0f );
        e->setParam( ParamIdE::AUTO_RATE, 10.0f );
        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e->setParam( ParamIdE::BRAIN2_INTERVAL, 7.0f );
        e->setParam( ParamIdE::FIGURES, 4.0f );
        e->setParam( ParamIdE::FIGURE_EVERY, 6.0f );
        e->setParam( ParamIdE::FIGURE_NOTES, 6.0f );
        e->setParam( ParamIdE::FIGURE_PACE, pace );
        e->setParam( ParamIdE::FIGURE_CHANGE, 0.5f );
        e->setParam( ParamIdE::FIGURE_ATTACK, attack );
        e->setParam( ParamIdE::FIGURE_RELEASE, release );
        e->seedConductors( 1231 );
        e->requestFill();
        const double                    dt = 128.0 / DefaultSampleRate;
        std::multimap<int, double>      held;   // note -> when it began
        std::vector<std::pair<double, double>> ringing;   // (until, Hz)
        e->auditConductor( 1800.0, dt,
                           [&]( double t, int which, const BrainEvent &ev )
                           {
                               if ( which != 3 ) return;
                               const double hz = e->frequencyOf( ev.m_note );
                               auto         same = [&]( double other )
                               { return std::fabs( 1200.0 * std::log2( hz / other ) ) < 25.0; };
                               if ( ev.m_type == BrainEvent::TypeE::NOTE_ON )
                               {
                                   ++notes;
                                   bool again = false;
                                   for ( const auto &h : held ) again = again || same( e->frequencyOf( h.first ) );
                                   for ( const auto &r : ringing ) again = again || ( r.first > t + dt && same( r.second ) );
                                   if ( again ) ++restrikes;
                                   held.emplace( ev.m_note, t );
                               }
                               else if ( auto it = held.find( ev.m_note ); it != held.end() )
                               {
                                   if ( t - it->second < 2.0 * attack - dt ) ++shortNotes;
                                   ringing.emplace_back( t + 22.0 / 60.0 * release, hz );
                                   held.erase( it );
                               }
                           } );
        int       l = 0;
        const int m = e->figureMoved( l );
        moved += m;
        left += l;
    }
    std::printf( "  [probe] %d figure notes in an hour: %d on a pitch a figure still sounded, %d held under twice their "
                 "attack; %d moved, %d left out\n",
                 notes, restrikes, shortNotes, moved, left );
    check( notes > 500 && restrikes == 0, "figures: no note on a pitch a figure still sounds (" +
                                               std::to_string( restrikes ) + " of " + std::to_string( notes ) + ")" );
    check( shortNotes == 0, "figures: every note held twice its attack (" + std::to_string( shortNotes ) + ")" );
}

/**
 * @brief The family jam in the engine (21.11.2026, as Empyrean's and Noctuary's; plan E3), on the card, without a corpus.
 *
 * A leader publishes the notes its conductors sound (jamNotes(); nothing while it does not lead). A follower keeps its
 * conductor's root on the leader's pitch class (setJamRoot()). A follower that hears notes (setJamHeard()) rubs less
 * against them -- a semitone, a major seventh or a tritone, within two octaves -- than one that does not; checked over
 * two minutes, the sounding notes looked at every half second.
 */
void testJam()
{
    auto setUp = [&]( Engine &e )
    {
        e.setParam( ParamIdE::AUTO, 1.0f );
        e.setParam( ParamIdE::AUTO_MODE, 0.0f );
        e.setParam( ParamIdE::AUTO_RATE, 6.0f );
        e.setParam( ParamIdE::AUTO_NOTES, 4.0f );
    };
    std::vector<float> L( 512 ), R( 512 );
    auto               play = [&]( Engine &e, double seconds, const std::function<void( double )> &each )
    {
        const int blocks = static_cast<int>( seconds * DefaultSampleRate / 512.0 );
        for ( int b = 0; b < blocks; ++b )
        {
            e.process( L.data(), R.data(), 512 );
            if ( each ) each( ( b + 1 ) * 512.0 / DefaultSampleRate );
        }
    };
    // the leader
    auto lead = conductorEngine( 1171 );
    if ( !lead )
    {
        check( false, "an engine for the jam" );
        return;
    }
    setUp( *lead );
    float hz[64];
    play( *lead, 10.0, {} );
    const int before = lead->jamNotes( hz, 64 );
    lead->setJamLead( true );
    play( *lead, 10.0, {} );
    const int published = lead->jamNotes( hz, 64 );
    bool      finite = published > 0;
    for ( int k = 0; k < published; ++k ) finite = finite && std::isfinite( hz[k] ) && hz[k] > 20.0f;
    check( before == 0 && finite, "jam: a leader publishes its conductors' notes (" + std::to_string( published ) +
                                      "), nothing before it leads" );
    // a follower on the leader's root
    auto follow = conductorEngine( 1172 );
    setUp( *follow );
    play( *follow, 5.0, {} );
    const int pc = ( ( follow->conductorRoot() % 12 ) + 12 + 5 ) % 12;   // a root it does not have
    follow->setJamRoot( pc );
    play( *follow, 10.0, {} );
    check( ( ( follow->conductorRoot() % 12 ) + 12 ) % 12 == pc, "jam: a follower keeps its root on the leader's" );
    // hearing the leader's notes
    double rubs[2] = {};
    for ( int hear = 0; hear < 2; ++hear )
    {
        auto e = conductorEngine( 1173 );
        setUp( *e );
        const double heard[3] = { e->frequencyOf( 61 ), e->frequencyOf( 66 ), e->frequencyOf( 70 ) };
        double       next = 0.0;
        play( *e, 120.0,
              [&]( double t )
              {
                  if ( hear ) e->setJamHeard( heard, 3 );
                  if ( t < next ) return;
                  next = t + 0.5;
                  int   notes[granular::MaxVoices];
                  float gains[granular::MaxVoices];
                  const int n = e->sounding( notes, gains );
                  bool      r = false;
                  for ( int i = 0; i < n; ++i )
                      for ( const double h : heard )
                      {
                          const double f = e->frequencyOf( notes[i] );
                          r = r || ( std::fabs( 1200.0 * std::log2( f / h ) ) < 2400.0 && rubbing( f, h ) );
                      }
                  if ( r ) rubs[hear] += 0.5;
              } );
    }
    std::printf( "  [probe] two minutes against three heard notes: %.1f s rubbing deaf, %.1f s hearing them\n", rubs[0],
                 rubs[1] );
    check( rubs[1] < rubs[0] || ( rubs[0] == 0.0 && rubs[1] == 0.0 ),
           "jam: a follower that hears the leader rubs less against its notes" );
}

/**
 * @brief A pitch let go rests before its conductor strikes it again (Empyrean cd1bad8; Engine::readBrainParams,
 *        21.11.2026).
 *
 * Without the card: both conductors, Chords and Free, at a rate of 10 s (the first) and 12 s (the second) -- a rest of
 * thirty seconds each -- half an hour each. No conductor begins a note within 25 cents of a pitch it let go less than
 * 30 s before (15 under C5), as the tuning plays them, but for the few after a wait in vain, which halves the rest
 * (23.12.2026), and none inside that half; and they still play.
 */
void testPitchRest()
{
    int onsets = 0, restrikes = 0, early = 0;
    for ( const float mode : { 0.0f, 1.0f } )
    {
        auto e = std::make_unique<Engine>();
        e->setParam( ParamIdE::AUTO, 1.0f );
        e->setParam( ParamIdE::AUTO_MODE, mode );
        e->setParam( ParamIdE::AUTO_RATE, 10.0f );
        e->setParam( ParamIdE::AUTO_NOTES, 4.0f );
        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e->setParam( ParamIdE::BRAIN2_RATE, 12.0f );
        e->seedConductors( 2111 );
        e->requestFill();
        std::map<std::pair<int, int>, double>            on;    // (conductor, note) -> when it began
        std::vector<std::tuple<int, double, double>>     gone;  // (conductor, when let go, Hz)
        e->auditConductor( 1800.0, 128.0 / DefaultSampleRate,
                           [&]( double t, int which, const BrainEvent &ev )
                           {
                               if ( which != 1 && which != 2 ) return;
                               const double hz = e->frequencyOf( ev.m_note );
                               const auto   key = std::make_pair( which, ev.m_note );
                               if ( ev.m_type == BrainEvent::TypeE::NOTE_ON )
                               {
                                   ++onsets;
                                   for ( const auto &[w, when, f] : gone )
                                       if ( w == which && t - when < ( f < 523.25 ? 7.49 : 14.99 ) &&
                                            std::fabs( 1200.0 * std::log2( hz / f ) ) < 25.0 )
                                       {
                                           ++early;
                                           break;
                                       }
                                   for ( const auto &[w, when, f] : gone )
                                       if ( w == which && t - when < ( f < 523.25 ? 15.0 : 30.0 ) &&   // M35
                                            std::fabs( 1200.0 * std::log2( hz / f ) ) < 25.0 )
                                       {
                                           ++restrikes;
                                           break;
                                       }
                                   on[key] = t;
                               }
                               else if ( on.erase( key ) )
                                   gone.emplace_back( which, t, hz );
                           } );
    }
    std::printf( "  [probe] conductors, an hour: %d onsets, %d on a pitch the same conductor let go under 30 s before, %d under 15\n",
                 onsets, restrikes, early );
    check( onsets > 200 && early == 0, "conductors: a pitch let go rests half its rest at the least (" +
                                           std::to_string( early ) + " of " + std::to_string( onsets ) + ")" );
    check( restrikes * 20 < onsets, "conductors: a pitch let go rests 30 s (15 under C5), one in twenty less at most (" +
                                               std::to_string( restrikes ) + " of " + std::to_string( onsets ) + ")" );
}

/**
 * @brief A journey passes the presets marked "never again" by (Empyrean ffdf8a8, its selftest 125; JourneyPlayer::
 *        setSkip, 21.11.2026).
 *
 * Without the card: a cyclic journey of eight steps, three of them marked. A thousand steps play none of the three and
 * the other five in turn; a step marked while the journey runs is passed by from then on; every step marked plays all
 * eight as written; a journey that does not cycle ends after the last unmarked step; the listener's
 * word (setCyclic) lets one that cycles end, and one that ends go round.
 */
void testNeverAgain()
{
    granular::Journey j;
    for ( int i = 0; i < 8; ++i )
    {
        granular::JourneyStep st;
        st.m_preset = "Step " + std::to_string( i );
        st.m_dwellLo = st.m_dwellHi = 10.0;
        st.m_fadeLo = st.m_fadeHi = 2.0;
        j.m_steps.push_back( st );
    }
    auto run = [&]( granular::JourneyPlayer &p, int steps, std::map<std::string, int> &seen )
    {
        granular::JourneyStep st;
        double                fade = 0.0;
        for ( int k = 0; k < steps && p.running(); )
            if ( p.advance( 10.0, st, fade ) )
            {
                ++seen[st.m_preset];
                ++k;
            }
    };
    granular::JourneyPlayer p;
    p.setSkip( { "Step 1", "Step 4", "Step 6" } );
    p.start( j, 7 );
    std::map<std::string, int> seen;
    run( p, 1000, seen );
    const bool none = seen.count( "Step 1" ) == 0 && seen.count( "Step 4" ) == 0 && seen.count( "Step 6" ) == 0;
    check( none && seen.size() == 5 && p.playedSteps() == 5,
           "never again: a journey passes the marked steps by (" + std::to_string( seen.size() ) + " of 8 played)" );
    p.setSkip( { "Step 1", "Step 4", "Step 6", "Step 0" } );   // marked while it runs
    seen.clear();
    run( p, 100, seen );
    check( seen.count( "Step 0" ) == 0 && seen.size() == 4, "never again: a step marked while the journey runs is passed "
                                                            "by from then on" );
    granular::JourneyPlayer all;
    std::vector<std::string> every;
    for ( const auto &st : j.m_steps ) every.push_back( st.m_preset );
    all.setSkip( every );
    all.start( j, 7 );
    seen.clear();
    run( all, 80, seen );
    check( seen.size() == 8, "never again: every step marked plays the journey as written" );
    granular::Journey once = j;
    once.m_cyclic = false;
    granular::JourneyPlayer q;
    q.setSkip( { "Step 7", "Step 6" } );
    q.start( once, 7 );
    seen.clear();
    run( q, 100, seen );
    check( !q.running() && seen.size() == 6 && seen.count( "Step 7" ) == 0,
           "never again: a journey that does not cycle ends after its last unmarked step" );
    q.start( once, 7 );
    q.setCyclic( true );
    seen.clear();
    run( q, 100, seen );
    const bool round = q.running() && q.passes() > 10;
    q.setCyclic( false );   // while it plays: it ends with this pass
    run( q, 100, seen );
    check( round && !q.running() && q.step() == 5, "a journey: the listener has it go round, or end with this pass" );
}

/**
 * @brief What a journey's step does to the sound (JourneyWalk.h, 25.12.2026), without the card: the first step keeps its
 *        own key, every later one stands in the key by journeyKey, judged against the Root it is told; the guests are the
 *        journey's other steps without those marked "never again"; a step the bank does not know changes nothing, the
 *        next counts on; a journey's length is the sum of its dwells.
 */
void testJourneyWalk()
{
    // two presets whose keys lie a tritone apart, one whose key is free to come, all from the bank
    auto rootOf = []( int i )
    {
        ParamValues v;
        presetValues( i, v );
        return static_cast<int>( v[ParamIdE::ROOT] );
    };
    int far = -1, near = -1;
    for ( int i = 1; i < numPresets() && ( far < 0 || near < 0 ); ++i )
    {
        const int d = ( rootOf( i ) - rootOf( 0 ) + 12 ) % 12;
        if ( d == 6 && far < 0 ) far = i;
        if ( d == 5 && near < 0 ) near = i;
    }
    check( far > 0 && near > 0, "journey walk: the bank has the keys the test needs" );
    if ( far < 0 || near < 0 ) return;
    Journey j;
    for ( const std::string &name : { std::string( factoryPreset( 0 ).m_name ), std::string( factoryPreset( far ).m_name ),
                                      std::string( "no such preset" ), std::string( factoryPreset( near ).m_name ) } )
    {
        JourneyStep s;
        s.m_preset = name;
        s.m_dwellLo = 10.0;
        s.m_dwellHi = 30.0;
        s.m_fadeLo = s.m_fadeHi = 4.0;
        j.m_steps.push_back( s );
    }
    JourneyWalk w;
    w.setNeverAgain( { factoryPreset( near ).m_name } );
    w.start( j, 3 );
    JourneyMove m;
    const bool  first = w.advance( 0.0, 11, m );
    check( first && m.m_preset == 0 && static_cast<int>( m.m_sound.m_values[ParamIdE::ROOT] ) == rootOf( 0 ),
           "journey walk: the first step comes at once, in its own key" );
    check( m.m_guests.size() == 1 && m.m_guests[0].m_name == factoryPreset( far ).m_name,
           "journey walk: its guests are the other steps, without the one never wanted again" );
    check( !w.advance( 0.01, rootOf( 0 ), m ), "journey walk: and it stays" );
    const double left = w.player().remaining();
    const bool   second = w.advance( left + 0.001, rootOf( 0 ), m );
    check( second && m.m_preset == far && m.m_glide == 4.0 &&
               static_cast<int>( m.m_sound.m_values[ParamIdE::ROOT] ) == ( rootOf( 0 ) + 7 ) % 12,
           "journey walk: a step a tritone away plays a fifth from the key before" );
    const bool third = w.advance( 1000.0, rootOf( 0 ), m );
    check( third && m.m_preset == -1 && m.m_index == 2 && m.m_guests.empty(),
           "journey walk: a preset the bank does not have asks for nothing" );
    const bool round = w.advance( 1000.0, rootOf( 0 ), m );
    check( round && m.m_preset == 0 && w.player().passes() == 1,
           "journey walk: the step marked never again is passed by, the journey goes round" );
    // the length: walked here step by step with the same dice
    JourneyWalk again;
    again.start( j, 9 );
    double sum = 0.0;
    again.advance( 0.0, 0, m );
    for ( int k = 0; k < 8; ++k )
    {
        sum += again.player().remaining();
        again.advance( again.player().remaining(), 0, m );
    }
    const double length = journeyLength( j, 9, 2, {} );
    Journey once = j;
    once.m_cyclic = false;
    check( std::fabs( length - sum ) < 1e-6 && journeyLength( once, 9, 2, {} ) == length && length > 80.0 && length < 240.0,
           "journey walk: two passes last what their eight dwells do (" + std::to_string( length ) + " s)" );
}

/**
 * @brief The cast (27.11.2026, PLAN_MOTION M1-M3).
 *
 * Without the card: CastDirector -- a new piece changes at least one of its two sounds, B is always a guest, A is home
 * about one piece in two, and a note takes A or B by its conductor. With the card and the library: an engine with no
 * pool and one whose pool waits behind Cast off render the same samples; a guest forced plays notes whose grains choose
 * only its own clips while home's choose only the palette's; and a guest's place is not given to a new guest while a
 * voice plays it, but is once the voice has rung out.
 */
void testCast()
{
    {
        CastDirector c;
        c.reset( 7 );
        const unsigned ready = 0xEu;   // all three places
        c.step( 0, true, ready, 0.0f );
        c.step( 1, true, ready, 0.0f );   // the frame's first piece is the opening's
        bool opening = c.a() == 0 && c.b() == 1;
        int  pieces = 0, changed = 0, homeA = 0, bGuest = 0, together = 0;
        for ( int piece = 2; piece <= 401; ++piece )
        {
            const int a = c.a(), b = c.b();
            c.step( piece, true, ready, 0.0f );
            const bool bChanged = c.b() != b, aAtStart = c.a() != a;
            c.step( piece, true, ready, 1.0f );   // the piece ends: A has changed sides by now, if it does
            ++pieces;
            changed += c.a() != a || c.b() != b ? 1 : 0;
            together += bChanged && aAtStart ? 1 : 0;   // (27.11.2026) never: A changes in the middle
            homeA += c.a() == 0 ? 1 : 0;
            bGuest += c.b() > 0 && c.b() != c.a() ? 1 : 0;
        }
        int byConductor = 0;
        for ( int k = 0; k < 100; ++k )
            byConductor += c.choose( true, true, 60, 60.0f, 0.0f, ready ) == c.b() &&
                                   c.choose( false, true, 60, 60.0f, 0.0f, ready ) == c.a()
                               ? 1
                               : 0;
        std::printf( "  [probe] cast: %d pieces, %d changed, A home in %d, B a guest in %d\n", pieces, changed, homeA,
                     bGuest );
        check( opening && changed == pieces && bGuest == pieces && homeA > 120 && homeA < 280 && byConductor == 100 &&
                   together == 0,
               "cast: every piece changes a sound, B a guest, home comes back, notes by conductor, A and B never "
               "change together" );
        c.reset( 7 );
        c.step( 0, true, 0u, 0.0f );
        check( c.choose( false, true, 60, 60.0f, 0.5f, 0u ) == 0 && c.b() == 0, "cast: no guests, home" );
        check( journeyKey( 0, 1 ) == 0 && journeyKey( 3, 2 ) == 3 && journeyKey( 0, 6 ) == 7 && journeyKey( 2, 9 ) == 9,
               "journeys keep their key: a semitone stays, a tritone becomes the fifth (M10)" );
    }
    if ( findLibrary().empty() )
    {
        std::printf( "skip  the library is not installed\n" );
        return;
    }
    auto guest = []( const char *name, float palette, float seed )
    {
        CastGuest g;
        g.m_name = name;
        g.m_values[ParamIdE::PALETTE] = palette;
        g.m_values[ParamIdE::PALETTE_CLIPS] = 4.0f;
        g.m_values[ParamIdE::PALETTE_SEED] = seed;
        g.m_values[ParamIdE::LENGTH] = 0.3f;
        return g;
    };
    auto make = [&]( std::unique_ptr<Engine> &e, const std::vector<CastGuest> &pool, float castOn )
    {
        e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_corpusBytes = 128u << 20;
        e->setParam( ParamIdE::PALETTE, 0.0f );
        e->setParam( ParamIdE::PALETTE_CLIPS, 6.0f );
        e->setParam( ParamIdE::ATTACK, 0.5f );
        e->setParam( ParamIdE::RELEASE, 0.5f );
        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e->setParam( ParamIdE::CAST_ON, castOn );
        if ( !pool.empty() ) e->setCastPool( pool );
        if ( !e->prepare( cfg, nullptr ) ) return false;
        e->setRealtime( false );
        if ( !e->waitCorpus( 120.0 ) ) return false;
        e->requestFill();
        return true;
    };
    std::unique_ptr<Engine> plain, off, cast;
    std::vector<float>      L1, R1, L2, R2;
    if ( !make( plain, {}, 1.0f ) || !make( off, { guest( "Guest A", 5.0f, 3.0f ) }, 0.0f ) )
    {
        check( false, "cast: engines open for the library" );
        return;
    }
    run( *plain, 6.0, L1, R1 );
    run( *off, 6.0, L2, R2 );
    check( L1 == L2 && R1 == R2, "cast: no guests and Cast off render the same samples" );
    const int homeUnits = plain->corpusStatus().m_units;
    plain.reset();
    off.reset();

    if ( !make( cast, { guest( "Guest A", 5.0f, 3.0f ) }, 1.0f ) )
    {
        check( false, "cast: an engine with a guest opens" );
        return;
    }
    cast->forceCast( 1 );
    std::vector<GrainDot> dots;
    double                since = 0.0;
    int                   guestVoices = 0;
    for ( int k = 0; k < 12; ++k )
    {
        run( *cast, 0.5, L1, R1 );
        since = cast->grainDots( dots, since );
        guestVoices = std::max( guestVoices, cast->stats().m_guests );
    }
    int guestGrains = 0, guestWrong = 0, homeWrong = 0;
    for ( const GrainDot &d : dots )
    {
        if ( d.m_unit < 0 || d.m_voice < 0 || d.m_voice >= MaxVoices ) continue;
        if ( d.m_sound == 1 )
        {
            ++guestGrains;
            guestWrong += d.m_unit < homeUnits ? 1 : 0;
        }
        else
            homeWrong += d.m_unit >= homeUnits ? 1 : 0;
    }
    std::printf( "  [probe] cast: %d guest voices, %d guest grains (%d outside its clips), %d home grains outside "
                 "the palette; %d units with the guest, %d without\n",
                 guestVoices, guestGrains, guestWrong, homeWrong, cast->corpusStatus().m_units, homeUnits );
    check( guestVoices > 0 && guestGrains > 0 && guestWrong == 0 && homeWrong == 0 && cast->castName( 1 ) == "Guest A",
           "cast: a forced guest plays, its grains on its own clips, home's on the palette's" );

    // a new guest for place 1 waits while a voice plays it
    const int readBefore = cast->corpusClipsRead();
    cast->setCastPool( { guest( "Guest B", 7.0f, 5.0f ) } );
    run( *cast, 1.0, L1, R1 );
    const bool waited = cast->stats().m_guests > 0 && cast->castName( 1 ) == "Guest A";
    cast->setParam( ParamIdE::AUTO, 0.0f );   // the conductors let go; the voices ring out
    cast->setParam( ParamIdE::BRAIN2_ON, 0.0f );
    cast->forceCast( -1 );
    for ( int k = 0; k < 40 && cast->stats().m_guests > 0; ++k ) run( *cast, 0.5, L1, R1 );
    run( *cast, 0.5, L1, R1 );
    check( waited && cast->castName( 1 ) == "Guest B",
           "cast: a guest's place is given to a new guest only once no voice plays it" );
    // ... and only that guest is read from disk for it: home's palette is kept from the load before (27.11.2026)
    const bool loaded = cast->waitCorpus( 120.0 );
    const int  read = cast->corpusClipsRead() - readBefore;
    std::printf( "  [probe] cast: %d clips read for the new guest (it has 4, home 6)\n", read );
    check( loaded && read == 4, "cast: a new guest reads its own clips, not home's again" );
}

/**
 * @brief One note on the test corpus, its level over the last second (plan I's tests).
 * @param[in] set      sets the parameters before the note
 * @param[in] seconds  how long it plays
 * @param[in] vel      its velocity
 * @return the RMS of the last second, 0 when the engine could not play
 */
double noteLevel( const std::function<void( Engine & )> &set, double seconds, float vel = 0.8f )
{
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_seed = 21;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    cfg.m_ceiling = false;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::DENSITY, 80.0f );
    e->setParam( ParamIdE::DROPS, 0.0f );
    e->setParam( ParamIdE::SWARM, 0.0f );
    e->setParam( ParamIdE::GROUND, 0.0f );
    e->setParam( ParamIdE::SUB, 0.0f );
    e->setParam( ParamIdE::FLOOR, 0.0f );
    e->setParam( ParamIdE::BED, 0.0f );
    e->setParam( ParamIdE::LEVELER, 0.0f );
    for ( const ParamIdE id : { ParamIdE::ECHO, ParamIdE::NEAR_MIX, ParamIdE::EARLY, ParamIdE::ENS_MIX,
                                ParamIdE::HALL_SEND, ParamIdE::DISTANCE } )
        e->setParam( id, 0.0f );   // dry: the effects' tails are not the envelope
    set( *e );
    if ( !e->prepare( cfg, nullptr ) ) return 0.0;
    e->setRealtime( false );
    if ( !e->useCorpus( testCorpus() ) ) return 0.0;
    e->noteOn( 60, vel, 0 );
    std::vector<float> L, R;
    run( *e, seconds, L, R );
    const size_t from = L.size() - static_cast<size_t>( DefaultSampleRate );
    double       s = 0.0;
    for ( size_t i = from; i < L.size(); ++i ) s += 0.5 * ( double( L[i] ) * L[i] + double( R[i] ) * R[i] );
    return std::sqrt( s / static_cast<double>( L.size() - from ) );
}

/** @brief Plan I, phase 1 (04.12.2026): Decay and Sustain, Vel to Attack. */
void testEnvelope()
{
    auto attack = []( Engine &e ) { e.setParam( ParamIdE::ATTACK, 0.3f ); };
    const double held = noteLevel( attack, 5.0 );
    const double fallen = noteLevel(
        [&]( Engine &e )
        {
            attack( e );
            e.setParam( ParamIdE::DECAY, 0.6f );
            e.setParam( ParamIdE::SUSTAIN, 0.25f );
        },
        5.0 );
    std::printf( "  [probe] envelope: held %.5f, Sustain 0.25 %.5f\n", held, fallen );
    check( held > 0.0 && fallen < 0.45 * held && fallen > 0.1 * held, "Sustain 0.25 holds a quarter of the level" );
    const double gone = noteLevel(
        [&]( Engine &e )
        {
            attack( e );
            e.setParam( ParamIdE::DECAY, 0.3f );
            e.setParam( ParamIdE::SUSTAIN, 0.0f );
        },
        4.0 );
    std::printf( "  [probe] Sustain 0: %.6f\n", gone );
    check( gone < 0.05 * held, "Sustain 0: the note dies away with its key down" );
    auto slow = []( Engine &e ) { e.setParam( ParamIdE::ATTACK, 8.0f ); };
    const double plain = noteLevel( slow, 2.0, 1.0f );
    const double quick = noteLevel(
        [&]( Engine &e )
        {
            slow( e );
            e.setParam( ParamIdE::VEL_ATTACK, 1.0f );
        },
        2.0, 1.0f );
    std::printf( "  [probe] Vel to Attack: %.5f without, %.5f with\n", plain, quick );
    check( quick > 2.0 * plain, "Vel to Attack 1: a hard note arrives sooner" );
}

/** @brief Plan I, phase 2 (04.12.2026): Noctuary's voice filter on the voices' buses. */
void testFilter()
{
    auto filter = []( float model, float cutoff, float reso )
    {
        return [=]( Engine &e )
        {
            e.setParam( ParamIdE::ATTACK, 0.3f );
            e.setParam( ParamIdE::FILTER_ON, 1.0f );
            e.setParam( ParamIdE::FILTER_MODEL, model );
            e.setParam( ParamIdE::CUTOFF, cutoff );
            e.setParam( ParamIdE::FILTER_RESONANCE, reso );
            e.setParam( ParamIdE::FILTER_ENV, 0.0f );
            e.setParam( ParamIdE::KEY_TRACK, 0.0f );
            e.setParam( ParamIdE::FILTER_DRIFT, 0.0f );
        };
    };
    const double dry = noteLevel( []( Engine &e ) { e.setParam( ParamIdE::ATTACK, 0.3f ); }, 3.0 );
    const double shut = noteLevel( filter( 2.0f, 40.0f, 0.0f ), 3.0 );       // LP 24 at 40 Hz
    const double open = noteLevel( filter( 1.0f, 18000.0f, 0.0f ), 3.0 );    // LP 12 wide open
    const double high = noteLevel( filter( 3.0f, 12000.0f, 0.0f ), 3.0 );    // HP 12 high up
    const double moog = noteLevel( filter( 10.0f, 900.0f, 0.8f ), 3.0 );     // the Moog ladder, ringing
    std::printf( "  [probe] filter: dry %.5f, LP24 40 Hz %.5f, LP12 open %.5f, HP 12 kHz %.5f, Moog %.5f\n", dry,
                 shut, open, high, moog );
    check( dry > 0.0 && shut < 0.2 * dry, "the filter shut takes the voices away" );
    check( open > 0.7 * dry && open < 1.4 * dry, "the filter wide open leaves them" );
    check( high < 0.5 * dry, "a high pass high up thins them" );
    check( std::isfinite( moog ) && moog > 0.0 && moog < 4.0 * dry, "a circuit model plays" );
}

/** @brief Plan I, phase 3 (04.12.2026): the LFOs' phase, depth, sync and mode, the envelopes' depth, the clock. */
void testLfoClock()
{
    const int lfo1 = static_cast<int>( ModSourceE::LFO1 ), env1 = static_cast<int>( ModSourceE::ENV1 );
    auto      peak = []( ModInputs in, ModSourceE s, double seconds )
    {
        Modulators m;
        m.reset( 3 );
        float most = 0.0f;
        for ( double t = 0.0; t < seconds; t += 0.01 )
        {
            m.advance( 0.01f, in );
            most = std::max( most, std::fabs( m.value( s ) ) );
        }
        return most;
    };
    ModInputs in;
    in.m_lfoShape[0] = 0;
    in.m_lfoRate[0] = 1.0f;
    const float full = peak( in, ModSourceE::LFO1, 3.0 );
    in.m_lfoDepth[0] = 0.4f;
    const float shallow = peak( in, ModSourceE::LFO1, 3.0 );
    check( full > 0.95f && std::fabs( shallow - 0.4f * full ) < 0.02f, "an LFO's depth scales it" );
    {   // the offset: a sine half a cycle on is its mirror (the LFOs start where their dice put them)
        ModInputs  q;
        Modulators a, b;
        a.reset( 3 );
        b.reset( 3 );
        q.m_lfoShape[0] = 0;
        q.m_lfoRate[0] = 0.3f;
        float worst = 0.0f, most = 0.0f;
        for ( int k = 0; k < 300; ++k )
        {
            q.m_lfoPhase[0] = 0.0f;
            a.advance( 0.01f, q );
            q.m_lfoPhase[0] = 0.5f;
            b.advance( 0.01f, q );
            worst = std::max( worst, std::fabs( a.value( ModSourceE::LFO1 ) + b.value( ModSourceE::LFO1 ) ) );
            most = std::max( most, std::fabs( a.value( ModSourceE::LFO1 ) ) );
        }
        check( worst < 0.01f && most > 0.9f, "an LFO's phase moves where it stands" );
    }
    {   // synced: a quarter of a 1/4 cycle into the clock, the sine is at its top; with Retrigger a note starts it over
        ModInputs  q;
        Modulators m;
        m.reset( 3 );
        q.m_lfoShape[0] = 0;
        q.m_lfoBeats[0] = 1.0;
        q.m_bpm = 120.0f;
        q.m_beats = 8.25;
        m.advance( 0.001f, q );
        const float locked = m.value( ModSourceE::LFO1 );
        q.m_lfoRetrigger[0] = true;
        q.m_noteStart = true;
        m.advance( 0.001f, q );
        const float again = m.value( ModSourceE::LFO1 );
        q.m_noteStart = false;
        for ( int k = 0; k < 125; ++k ) m.advance( 0.001f, q );   // an eighth of a second at 2 Hz: a quarter cycle on
        const float quarter = m.value( ModSourceE::LFO1 );
        std::printf( "  [probe] synced LFO: %.3f locked, %.3f retriggered, %.3f a quarter on\n", locked, again, quarter );
        check( locked > 0.99f && std::fabs( again ) < 0.02f && quarter > 0.98f,
               "a synced LFO follows the clock, Retrigger starts it with the note" );
    }
    ModInputs e;
    e.m_envShape[0] = 0;   // Swell
    e.m_envRate[0] = 1.0f;
    const float whole = peak( e, ModSourceE::ENV1, 9.0 );
    e.m_envDepth[0] = 0.5f;
    const float half = peak( e, ModSourceE::ENV1, 9.0 );
    check( whole > 0.95f && std::fabs( half - 0.5f * whole ) < 0.02f, "an envelope's depth scales it" );
    (void)lfo1;
    (void)env1;

    auto         eng = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    eng->setParam( ParamIdE::AUTO, 0.0f );
    eng->setParam( ParamIdE::TEMPO, 120.0f );
    if ( !eng->prepare( cfg, nullptr ) )
    {
        check( false, "an engine for the clock" );
        return;
    }
    eng->setRealtime( false );
    eng->useCorpus( testCorpus() );
    std::vector<float> L, R;
    run( *eng, 2.0, L, R );
    std::printf( "  [probe] clock: %.3f beats in two seconds at 120 bpm\n", eng->clockBeats() );
    check( std::fabs( eng->clockBeats() - 4.0 ) < 0.1, "the internal clock runs at Tempo" );
}

/** @brief Plan I, phase 4 (04.12.2026): A4, Purity, Transpose and Portamento move the pitches, the defaults do not. */
void testTuning()
{
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::SCALE, 1.0f );   // JI Major
    e->setParam( ParamIdE::ROOT, 0.0f );
    if ( !e->prepare( cfg, nullptr ) )
    {
        check( false, "an engine for the tuning" );
        return;
    }
    e->setRealtime( false );
    e->useCorpus( testCorpus() );
    std::vector<float> L, R;
    run( *e, 0.1, L, R );
    const double third = e->frequencyOf( 64 ), c4 = e->frequencyOf( 60 );
    check( std::fabs( third / c4 - 1.25 ) < 1e-6, "the default tuning plays the scale's ratios" );
    e->setParam( ParamIdE::REF_PITCH, 432.0f );
    run( *e, 0.1, L, R );
    check( std::fabs( e->frequencyOf( 60 ) / c4 - 432.0 / 440.0 ) < 1e-6, "A4 432 moves every pitch" );
    e->setParam( ParamIdE::REF_PITCH, static_cast<float>( ConcertA ) );
    e->setParam( ParamIdE::PURITY, 0.0f );
    run( *e, 0.1, L, R );
    check( std::fabs( e->frequencyOf( 64 ) / e->frequencyOf( 60 ) - std::exp2( 4.0 / 12.0 ) ) < 1e-6,
           "Purity 0 plays twelve equal steps" );
    e->setParam( ParamIdE::PURITY, 1.0f );
    e->setParam( ParamIdE::TRANSPOSE, 2.0f );   // a fifth up
    run( *e, 4.0, L, R );
    std::printf( "  [probe] transposed: %.4f\n", e->frequencyOf( 60 ) / c4 );
    check( std::fabs( e->frequencyOf( 60 ) / c4 - 1.5 ) < 1e-3, "Transpose a fifth up glides to 3/2" );
}

/** @brief Plan I, phase 5 (04.12.2026): the hands on the played notes -- MPE per channel, the wheel, Portamento. */
void testMpe()
{
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::MPE_ON, 1.0f );
    e->setParam( ParamIdE::BEND_RANGE, 48.0f );
    if ( !e->prepare( cfg, nullptr ) )
    {
        check( false, "an engine for MPE" );
        return;
    }
    e->setRealtime( false );
    e->useCorpus( testCorpus() );
    std::vector<float> L, R;
    e->noteOn( 60, 0.8f, 0, 2 );
    e->noteOn( 64, 0.8f, 0, 3 );
    e->expression( 2, 0, 0.25f, 0 );   // a quarter of 48: an octave up, channel 2's note alone
    run( *e, 0.1, L, R );
    std::printf( "  [probe] MPE: %.1f and %.1f cents\n", e->playedCents( 60 ), e->playedCents( 64 ) );
    check( std::fabs( e->playedCents( 60 ) - 1200.0f ) < 1.0f && std::fabs( e->playedCents( 64 ) ) < 0.01f,
           "MPE: a channel's bend moves its own note" );
    e->setParam( ParamIdE::MPE_ON, 0.0f );
    e->setParam( ParamIdE::BEND_RANGE, 2.0f );
    e->expression( 5, 0, -0.5f, 0 );   // the wheel half down: a semitone down for every played note
    run( *e, 0.1, L, R );
    check( std::fabs( e->playedCents( 64 ) + 100.0f ) < 1.0f, "without MPE the wheel moves every played note" );
    e->expression( 5, 0, 0.0f, 0 );
    e->noteOff( 60, 0, 2 );
    e->noteOff( 64, 0, 3 );
    e->setParam( ParamIdE::PORTAMENTO, 1.0f );
    e->noteOn( 48, 0.8f, 0, 1 );
    run( *e, 0.1, L, R );
    e->noteOn( 60, 0.8f, 0, 1 );
    run( *e, 0.5, L, R );
    const float half = e->playedCents( 60 );
    run( *e, 0.7, L, R );
    std::printf( "  [probe] Portamento: %.0f cents half way, %.0f after\n", half, e->playedCents( 60 ) );
    check( half < -400.0f && half > -800.0f && std::fabs( e->playedCents( 60 ) ) < 1.0f,
           "Portamento glides a new note from the last one" );
}

/** @brief Plan I, phase 6 (04.12.2026): Morph A - B plays the blend of its slots, and lets go of it. */
void testMorph()
{
    auto         e = std::make_unique<Engine>();
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    e->setParam( ParamIdE::AUTO, 0.0f );
    e->setParam( ParamIdE::MORPH_GLIDE, 0.1f );
    if ( !e->prepare( cfg, nullptr ) )
    {
        check( false, "an engine for the morph" );
        return;
    }
    e->setRealtime( false );
    e->useCorpus( testCorpus() );
    ParamValues a, b;
    a[ParamIdE::DENSITY] = 10.0f;
    b[ParamIdE::DENSITY] = 1000.0f;
    e->setMorphSlot( 0, a, "" );
    e->setMorphSlot( 1, b, "lfo1>bright:0.5" );
    e->setParam( ParamIdE::MORPH_ACTIVE, 1.0f );
    e->setParam( ParamIdE::MORPH_POS, 0.5f );
    std::vector<float> L, R;
    run( *e, 0.5, L, R );
    const float want = paramToNorm( ParamIdE::DENSITY, morphValue( ParamIdE::DENSITY, 10.0f, 1000.0f, 0.5f ) );
    std::printf( "  [probe] morph: Density at %.3f, the blend %.3f\n", e->playedNorm( ParamIdE::DENSITY ), want );
    check( std::fabs( e->playedNorm( ParamIdE::DENSITY ) - want ) < 0.005f, "Morph plays the blend of A and B" );
    e->setParam( ParamIdE::MORPH_ACTIVE, 0.0f );
    run( *e, 0.5, L, R );
    check( std::fabs( e->playedNorm( ParamIdE::DENSITY ) - paramToNorm( ParamIdE::DENSITY, 40.0f ) ) < 0.005f,
           "Morph off: the knobs again" );
}

/**
 * @brief The layers' mixer (18.12.2026, as in Noctuary a384714): set and let go before a note, nothing changes to the
 *        bit; Mute fades a layer out on a line over a tenth of a second and silences it; Solo leaves only its layer;
 *        Mute wins over Solo; no parameter moves.
 */
void testLayerMix()
{
    // the played notes on the test corpus and the plasma (the sky), nearly dry: no figures, echo, loop or reflections,
    // the hall short (its tail is what is left 1 s after a mute: -48 dB, -65 dB after 3 s)
    auto make = []( float plasma )
    {
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 16u << 20;
        for ( ParamIdE id : { ParamIdE::AUTO, ParamIdE::DROPS, ParamIdE::GROUND, ParamIdE::BED, ParamIdE::SUB,
                              ParamIdE::FLOOR, ParamIdE::DISTANCE, ParamIdE::HALL_SEND, ParamIdE::ECHO, ParamIdE::NEAR_MIX,
                              ParamIdE::EARLY, ParamIdE::LOOP_MIX, ParamIdE::ROOM, ParamIdE::FB_BUS, ParamIdE::NEAR_KIND,
                              ParamIdE::FIGURES, ParamIdE::PATINA } )
            e->setParam( id, 0.0f );
        e->setParam( ParamIdE::HALL_DECAY, 0.5f );
        e->setParam( ParamIdE::PLASMA, plasma );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( testCorpus() ) ) )
            return std::unique_ptr<Engine>();
        e->noteOn( 57, 0.8f, 0 );
        e->noteOn( 64, 0.8f, 0 );
        return e;
    };
    auto tailDb = []( const std::vector<float> &x )   // the last half second's power
    {
        double p = 0.0;
        for ( size_t i = x.size() - 24000; i < x.size(); ++i ) p += static_cast<double>( x[i] ) * x[i];
        return 10.0 * std::log10( p / 24000.0 + 1e-30 );
    };
    std::vector<float> L, R, L2, R2;
    auto               a = make( 0.0f ), b = make( 0.0f );
    if ( !a || !b )
    {
        check( false, "an engine for the layers' mixer" );
        return;
    }
    b->setLayerMix( 1u << LAYER_PLAYED, 1u << LAYER_SKY );
    b->setLayerMix( 0u, 0u );
    run( *a, 1.5, L, R );
    run( *b, 1.5, L2, R2 );
    check( L == L2 && R == R2, "the mixer set and let go before a note: the same samples" );
    const double neutral = tailDb( L );
    float        before[NumParams];
    for ( int i = 0; i < NumParams; ++i ) before[i] = b->param( static_cast<ParamIdE>( i ) );
    b->setLayerMix( 1u << LAYER_PLAYED, 0u );
    std::vector<float> fade;   // the played layer's gain every 512 samples through the fade
    L2.assign( 512, 0.0f );
    R2.assign( 512, 0.0f );
    for ( int k = 0; k < 24; ++k )
    {
        b->process( L2.data(), R2.data(), 512 );
        fade.push_back( b->layerGain( LAYER_PLAYED ) );
    }
    int    between = 0;
    double jump = 0.0;
    for ( size_t k = 0; k < fade.size(); ++k )
    {
        between += fade[k] > 0.0f && fade[k] < 1.0f ? 1 : 0;
        jump = std::max( jump, static_cast<double>( ( k ? fade[k - 1] : 1.0f ) - fade[k] ) );
    }
    check( between >= 3 && jump < 0.15 && fade.back() == 0.0f,
           "Mute fades the layer out on a line (" + std::to_string( between ) + " steps between, the largest " +
               std::to_string( jump ) + ")" );
    run( *b, 1.0, L2, R2 );
    const double muted1 = tailDb( L2 );
    run( *b, 2.0, L2, R2 );
    const double muted = tailDb( L2 );
    std::printf( "  [probe] layer mix: muted %.1f dB after 1 s, %.1f dB after 3 s\n", muted1, muted );
    bool         still = true;
    for ( int i = 0; i < NumParams; ++i ) still = still && b->param( static_cast<ParamIdE>( i ) ) == before[i];
    check( muted < neutral - 25.0 && still, "a muted layer is silent, and no parameter moved (" +
                                                std::to_string( neutral ) + " -> " + std::to_string( muted ) + " dB)" );
    auto c = make( 1.0f );
    if ( !c ) return;
    run( *c, 1.0, L, R );
    const double both = tailDb( L );
    c->setLayerMix( 0u, 1u << LAYER_SKY );
    run( *c, 1.5, L, R );
    const double sky = tailDb( L );
    const bool   soloed = c->layerGain( LAYER_PLAYED ) == 0.0f && c->layerGain( LAYER_SKY ) == 1.0f;
    c->setLayerMix( 1u << LAYER_SKY, 1u << LAYER_SKY );
    run( *c, 1.0, L, R );
    const double none = tailDb( L );
    check( soloed && sky > -60.0 && sky < both && none < sky - 25.0,
           "Solo leaves its layer alone, Mute wins over Solo (" + std::to_string( both ) + ", " + std::to_string( sky ) +
               ", " + std::to_string( none ) + " dB)" );
}

/**
 * @brief The tests.
 * @param[in] argc  1, or 2 with a part of a test's name
 * @param[in] argv  the program and that part: only the tests whose name holds it run
 * @return the number of failed checks
 */
int main( int argc, char **argv )
{
    // granular_selftest [part]: only the tests whose name holds it (granular_selftest Modulation)
    const char *only = argc > 1 ? argv[1] : "";
    const struct
    {
        const char *m_name;
        void ( *m_run )();
    } tests[] = {
        { "Params", testParams },         { "Catalog", testCatalog }, { "ChordMask", testChordMask },
        { "Analysis", testAnalysis },     { "Gpu", testGpu },         { "Engine", testEngine },
        { "Modulation", testModulation }, { "Floor", testFloor },     { "GroundHarmonics", testGroundHarmonics }, { "Sky", testSky },
        { "BedAndTame", testBedAndTame }, { "Planes", testPlanes },   { "Leveler", testLeveler },
        { "Glide", testGlide },           { "Library", testLibrary }, { "Conductors", testConductors },
        { "Figures", testFigures },       { "Arrival", testArrival }, { "FigureNotes", testFigureNotes },
        { "PitchRest", testPitchRest },   { "NeverAgain", testNeverAgain }, { "Jam", testJam },
        { "HeardBeforeMaster", testHeardBeforeMaster }, { "Cast", testCast }, { "Envelope", testEnvelope },
        { "Filter", testFilter }, { "LfoClock", testLfoClock }, { "Tuning", testTuning }, { "Mpe", testMpe }, { "Morph", testMorph },
        { "LayerMix", testLayerMix }, { "Help", testHelp }, { "JourneyWalk", testJourneyWalk }
    };
    for ( const auto &t : tests )
        if ( std::strstr( t.m_name, only ) ) t.m_run();
    std::printf( g_failed ? "\n%d checks failed\n" : "\nall checks passed\n", g_failed );
    return g_failed;
}
