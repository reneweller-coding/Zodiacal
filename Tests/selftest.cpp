/**
 * @file selftest.cpp
 * @brief granular_selftest: the parameters, the catalogue, the analysis, the GPU's choice and rendering, and the
 *        instrument on a corpus made in memory (and on the library, where it is installed).
 * @author Rene Weller
 */
#include "granular/Catalog.h"
#include "granular/Corpus.h"
#include "granular/Engine.h"
#include "granular/Grains.h"
#include "granular/Loudness.h"
#include "granular/Presets.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <set>
#include <string>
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
        L[i] = R[i] = 0.5f * static_cast<float>( std::sin( 2.0 * 3.14159265358979 * hz * static_cast<double>( i ) / 44100.0 ) );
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
    gpu.render( &r, 1, 0, 1, out.data() );
    check( gpu.choices()[0].m_clip == 1 && std::fabs( gpu.choices()[0].m_semis ) < 0.01f, "E wanted, E chosen as it is" );

    // 2. C# wanted, up to 5 semitones: E down a minor third (3) beats A up a major third (4)
    r = request( 1 );
    r.m_template[1] = 1.0f;
    r.m_harmony = 1.0f;
    r.m_shift = 5.0f;
    gpu.render( &r, 1, 0, 2, out.data() );
    check( gpu.choices()[0].m_clip == 1 && std::fabs( gpu.choices()[0].m_semis + 3.0f ) < 0.01f,
           "C# wanted: E moved down three semitones (" + std::to_string( gpu.choices()[0].m_clip ) + ", " +
               std::to_string( gpu.choices()[0].m_semis ) + ")" );

    // 3. noise wanted: the noise clip
    r = request( 2 );
    r.m_noise = 1.0f;
    r.m_focus = 1.0f;
    r.m_bright = 0.9f;
    gpu.render( &r, 1, 0, 3, out.data() );
    check( gpu.choices()[0].m_clip == 2, "noise wanted, noise chosen" );

    // 4. a grain starts on its sample and stays inside its length
    gpu.clearGrains();
    r = request( 0 );
    r.m_template[4] = 1.0f;
    r.m_harmony = 1.0f;
    r.m_onsetSample = 40;
    r.m_length = 300.0f;
    gpu.render( &r, 1, 0, 1, out.data() );
    float before = 0.0f, after = 0.0f;
    for ( int i = 0; i < 40; ++i ) before += std::fabs( out[static_cast<size_t>( i )] );
    for ( int i = 41; i < cfg.blockSize; ++i ) after += std::fabs( out[static_cast<size_t>( i )] );
    check( before == 0.0f && after > 0.0f, "a grain starts on its sample" );
    double tail = 0.0;
    for ( int b = 0; b < 4; ++b )
    {
        gpu.render( nullptr, 0, 0, 1, out.data() );
        if ( b >= 2 )
            for ( float x : out ) tail += std::fabs( x );
    }
    check( tail == 0.0, "and is silent after its length" );

    // 5. a quarter of a million slots summed in one block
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
            q.m_length = 48000.0f;
            q.m_gainL = q.m_gainR = 1e-3f;
            rs.push_back( q );
        }
        big.render( rs.data(), 2048, 0, 262144, out.data() );
        for ( int k = 0; k < 20; ++k ) big.render( nullptr, 0, 0, 262144, out.data() );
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
    const LoudnessResult a = measureLoudness( L.data(), R.data(), L.size(), DefaultSampleRate, 48000 );
    bool                 finite = true;
    for ( float x : L ) finite = finite && std::isfinite( x );
    check( finite && a.m_loudest3s > -40.0f && a.m_peakDb < 0.0f,
           "a chord sounds (" + std::to_string( a.m_loudest3s ) + " LUFS, peak " + std::to_string( a.m_peakDb ) + ")" );
    chord( 60.0f, 11, L2, R2 );
    check( L == L2 && R == R2, "the same seed renders the same samples" );
    chord( 3000.0f, 11, L2, R2 );
    const LoudnessResult b = measureLoudness( L2.data(), R2.data(), L2.size(), DefaultSampleRate, 48000 );
    check( std::fabs( a.m_loudest3s - b.m_loudest3s ) < 5.0f,
           "60 and 3000 grains a second sound about as loud (" + std::to_string( a.m_loudest3s ) + ", " +
               std::to_string( b.m_loudest3s ) + ")" );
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
}   // namespace

/**
 * @brief The tests.
 * @return the number of failed checks
 */
int main()
{
    testParams();
    testCatalog();
    testAnalysis();
    testGpu();
    testEngine();
    testLibrary();
    std::printf( g_failed ? "\n%d checks failed\n" : "\nall checks passed\n", g_failed );
    return g_failed;
}
