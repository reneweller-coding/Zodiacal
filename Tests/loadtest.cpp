/**
 * @file loadtest.cpp
 * @brief granular_loadtest: what stands between the disk, the loader's thread and the card (25.12.2026) -- closing and
 *        opening again while palettes load, a card that fails while playing, a palette whose recordings are missing, the
 *        player's own recordings, and the choice of a strand by the whole stretch it reads.
 *
 *     granular_loadtest [part]    only the tests whose name holds the part
 *
 * Built with GRANULAR_OLD_CORE against the library of 1.0.1 it holds the first test alone: the faults it was written for.
 * It writes a folder of generated sound files into the temp folder and takes it away again.
 * @author Rene Weller
 */
#include "granular/Catalog.h"
#include "granular/Corpus.h"
#include "granular/Dsp.h"
#include "granular/Engine.h"
#include "granular/Params.h"
#ifndef GRANULAR_OLD_CORE
#include "granular/Recordings.h"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <thread>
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
    std::fflush( stdout );
    if ( !ok ) ++g_failed;
}

/** @return seconds of a steady clock */
double now()
{
    return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch() ).count();
}

/**
 * @brief Plays as a host does, a block at a time in real time.
 * @param[in,out] e        the engine
 * @param[in]     seconds  how long
 * @param[in]     rate     its rate
 * @param[in]     block    the host's block
 * @return the loudest sample
 */
float host( Engine &e, double seconds, double rate, int block )
{
    std::vector<float> l( static_cast<size_t>( block ) ), r( static_cast<size_t>( block ) );
    const double       t0 = now();
    float              peak = 0.0f;
    for ( double t = 0.0; t < seconds; t += block / rate )
    {
        e.process( l.data(), r.data(), block );
        for ( const float v : l ) peak = std::max( peak, std::fabs( v ) );
        const double ahead = t0 + t - now();
        if ( ahead > 0.0 ) std::this_thread::sleep_for( std::chrono::duration<double>( ahead ) );
    }
    return peak;
}

/**
 * @brief Closing and opening while palettes load. The loader copies through the card's context while release() closes it
 *        (1.0.1: no order between them), a load that ends while a new device is opened must not count for it, and closing
 *        waits for nothing but the piece going up: until 25.12.2026 it waited up to 20 s for the last grains of a
 *        palette nobody rendered any more.
 */
void testLoader()
{
    if ( findLibrary().empty() )
    {
        std::printf( "skip  the library is not installed\n" );
        return;
    }
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_corpusBytes = 192u << 20;
    cfg.m_maxGrains = 65536;
    const double rates[] = { 44100.0, DefaultSampleRate, 96000.0 };
    const int    blocks[] = { 64, 256, 512, 1024 };
    {   // the last grains of a palette nobody renders any more
        auto e = std::make_unique<Engine>();
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::PALETTE, 0.0f );
        e->setParam( ParamIdE::PALETTE_CLIPS, 4.0f );
        cfg.m_sampleRate = DefaultSampleRate;
        cfg.m_maxHostBlock = 512;
        if ( !e->prepare( cfg, nullptr ) || !e->waitCorpus( 60.0 ) )
        {
            check( false, "an engine with a palette" );
            return;
        }
        e->noteOn( 57, 0.8f, 0 );
        e->noteOn( 64, 0.8f, 0 );
        host( *e, 1.5, cfg.m_sampleRate, 512 );
        e->setParam( ParamIdE::PALETTE, 1.0f );
        e->waitCorpus( 60.0 );
        host( *e, 0.3, cfg.m_sampleRate, 512 );   // the new one plays, the strands of the old one still sound
        e->setParam( ParamIdE::PALETTE, 2.0f );   // and the host stops
        for ( int k = 0; k < 40; ++k ) e->waitCorpus( 0.0 );
        const double t = now();
        e.reset();
        const double took = now() - t;
        check( took < 1.0, "closing while a third palette waits for the first one's grains: " + std::to_string( took ) + " s" );
    }
    double slowest = 0.0;
    int    silent = 0, opened = 0;
    Rng    dice;
    dice.seed( 25122026 );
    for ( int round = 0; round < 8; ++round )
    {
        auto e = std::make_unique<Engine>();
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::PALETTE_CLIPS, 12.0f );
        for ( int again = 0; again < 3; ++again )
        {
            cfg.m_sampleRate = rates[dice.next() % 3];
            cfg.m_maxHostBlock = blocks[dice.next() % 4];
            const double t = now();
            if ( !e->prepare( cfg, nullptr ) )
            {
                check( false, "the card opens again" );
                return;
            }
            ++opened;
            if ( again > 0 ) slowest = std::max( slowest, now() - t );
            e->noteOn( 57, 0.8f, 0 );
            // three presets one after the other, each while the one before is still read or going up
            for ( int p = 0; p < 3; ++p )
            {
                e->setParam( ParamIdE::PALETTE, static_cast<float>( dice.next() % static_cast<std::uint64_t>( NumPalettes ) ) );
                e->setParam( ParamIdE::PALETTE_SEED, static_cast<float>( dice.next() % 8 ) );
                host( *e, 0.02 + 0.2 * dice.uniform(), cfg.m_sampleRate, cfg.m_maxHostBlock );
            }
            // to the moment the palette goes up: the last clips are read, the loader is at the card
            for ( int wait = 0; wait < 400; ++wait )
            {
                const CorpusStatus s = e->corpusStatus();
                if ( s.m_state == CorpusStatus::StateE::LOADING && s.m_total > 0 && s.m_done >= s.m_total ) break;
                std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
            }
            std::this_thread::sleep_for( std::chrono::microseconds( dice.next() % 30000 ) );
        }
        if ( round % 3 == 0 )
        {   // what is said to be loaded is there: the chord sounds
            e->waitCorpus( 60.0 );
            e->noteOn( 60, 0.9f, 0 );
            if ( host( *e, 1.2, cfg.m_sampleRate, cfg.m_maxHostBlock ) < 1e-4f ) ++silent;
        }
        const double t = now();
        e.reset();
        slowest = std::max( slowest, now() - t );
    }
    std::printf( "  [probe] %d openings, the slowest closing (with opening again) %.2f s\n", opened, slowest );
    check( silent == 0, "every engine opened again while a palette loaded plays its palette (" + std::to_string( silent ) +
                            " silent)" );
    check( slowest < 1.5, "closing, or opening again, waits for no load: " + std::to_string( slowest ) + " s at most" );
}

#ifndef GRANULAR_OLD_CORE

/**
 * @brief Renders an engine offline.
 * @param[in,out] e        the engine
 * @param[in]     seconds  how long
 * @param[in,out] L        left, appended
 * @param[in,out] R        right, appended
 */
void run( Engine &e, double seconds, std::vector<float> &L, std::vector<float> &R )
{
    std::vector<float> l( 512 ), r( 512 );
    for ( int k = 0; k < static_cast<int>( seconds * DefaultSampleRate / 512 ); ++k )
    {
        e.process( l.data(), r.data(), 512 );
        L.insert( L.end(), l.begin(), l.end() );
        R.insert( R.end(), r.begin(), r.end() );
    }
}

/**
 * @brief A tone of eight partials, its ends faded over 20 ms.
 * @param[in]     hz    its pitch
 * @param[in]     rate  the rate
 * @param[in]     from  the first second it is added to
 * @param[in]     to    where it ends, seconds
 * @param[in]     gain  its level
 * @param[in,out] x     the signal (made longer when it ends before)
 */
void tone( double hz, double rate, double from, double to, double gain, std::vector<float> &x )
{
    const size_t a = static_cast<size_t>( from * rate ), b = static_cast<size_t>( to * rate );
    if ( x.size() < b ) x.resize( b, 0.0f );
    for ( int k = 1; k <= 8; ++k )
        for ( size_t i = a; i < b; ++i )
        {
            const double edge = std::min( 1.0, static_cast<double>( std::min( i - a, b - 1 - i ) ) / ( 0.02 * rate ) );
            x[i] += static_cast<float>( gain * edge / k * std::sin( TwoPiD * k * hz * static_cast<double>( i ) / rate ) );
        }
}

/**
 * @brief The level of a signal's part.
 * @param[in] x     the signal
 * @param[in] from  its first sample
 * @param[in] n     how many
 * @return dB
 */
double levelDb( const std::vector<float> &x, size_t from, size_t n )
{
    double p = 0.0;
    for ( size_t i = from; i < from + n && i < x.size(); ++i ) p += static_cast<double>( x[i] ) * x[i];
    return 10.0 * std::log10( p / static_cast<double>( n ) + 1e-30 );
}

/**
 * @brief The sharpest corner of a signal's part: its largest second difference. A click stands out in it.
 * @param[in] x     the signal
 * @param[in] from  its first sample
 * @param[in] to    the one after its last
 * @return it
 */
double corner( const std::vector<float> &x, size_t from, size_t to )
{
    double most = 0.0;
    for ( size_t i = std::max<size_t>( from, 2 ); i < std::min( to, x.size() ); ++i )
        most = std::max( most, std::fabs( static_cast<double>( x[i] ) - 2.0 * x[i - 1] + x[i - 2] ) );
    return most;
}

/** @brief The card fails while playing (Engine::failCard): the sound ends without a click, and nothing turns on. */
void testCardFails()
{
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 16u << 20;
    const auto corpus = []
    {
        CorpusData         c;
        std::vector<float> x;
        tone( 220.0, DefaultSampleRate, 0.0, 6.0, 0.2, x );
        addClip( c, x.data(), x.data(), static_cast<std::int64_t>( x.size() ), DefaultSampleRate, 57, false, "A3", -1, -1 );
        return c;
    };
    for ( const bool live : { false, true } )
    {
        auto e = std::make_unique<Engine>();
        for ( ParamIdE id : { ParamIdE::AUTO, ParamIdE::DROPS } ) e->setParam( id, 0.0f );
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( live ), !e->useCorpus( corpus() ) ) )
        {
            check( false, "an engine to break" );
            return;
        }
        e->noteOn( 57, 0.8f, 0 );
        if ( live )
        {
            const float before = host( *e, 1.5, cfg.m_sampleRate, 512 );
            e->failCard();
            host( *e, Engine::CardFadeSec + 1.5, cfg.m_sampleRate, 512 );
            const int   missed = e->stats().m_underruns;
            const float after = host( *e, 1.0, cfg.m_sampleRate, 512 );
            check( before > 1e-3f && after == 0.0f && !e->cardError().empty(),
                   "live: the sound has ended (" + std::to_string( before ) + " -> " + std::to_string( after ) + "), \"" +
                       e->cardError() + "\"" );
            check( e->stats().m_underruns == missed, "and silence is no underrun" );
        }
        else
        {
            std::vector<float> L, R;
            run( *e, 3.0, L, R );
            const size_t at = L.size();
            e->failCard();
            run( *e, Engine::CardFadeSec + 1.5, L, R );
            const size_t sec = static_cast<size_t>( DefaultSampleRate );
            const double was = corner( L, at - sec, at ), is = corner( L, at, L.size() );
            check( is < 2.0 * was, "the card failing makes no click (corner " + std::to_string( is ) + " after, " +
                                       std::to_string( was ) + " before)" );
            const double before = levelDb( L, at - sec, sec ), half = levelDb( L, at + sec / 2, sec ),
                         end = levelDb( L, L.size() - sec, sec );
            check( half > before - 12.0 && end < -200.0,
                   "the sound fades away: " + std::to_string( before ) + ", " + std::to_string( half ) + ", " +
                       std::to_string( end ) + " dB" );
            std::string why;
            const bool refused = !e->cardError().empty() && !e->prepare( cfg, &why ) && why == e->cardError();
            check( refused,
                   "the card is not opened again by this engine, and it says so: " + why );
        }
    }
    auto e = std::make_unique<Engine>();
    check( e->prepare( cfg, nullptr ), "(another engine still opens: the failure was played)" );
}

/** @brief A folder of generated files in the temp folder, gone when it goes. */
struct TempFolder
{
    std::filesystem::path m_dir;   ///< the folder

    /** @brief Makes it, empty. @param[in] name its name (always the same: the unit cache goes by it) */
    explicit TempFolder( const char8_t *name ) : m_dir( std::filesystem::temp_directory_path() / name )
    {
        std::error_code ec;
        std::filesystem::remove_all( m_dir, ec );
        std::filesystem::create_directories( m_dir );
    }
    ~TempFolder()
    {
        std::error_code ec;
        std::filesystem::remove_all( m_dir, ec );
    }
    TempFolder( const TempFolder & ) = delete;              ///< one owner
    TempFolder &operator=( const TempFolder & ) = delete;   ///< one owner
    /** @return its path, UTF-8 */
    std::string text() const { return text( m_dir ); }
    /** @brief A path as UTF-8. @param[in] p the path @return it */
    static std::string text( const std::filesystem::path &p )
    {
        const std::u8string u = p.generic_u8string();
        return std::string( u.begin(), u.end() );
    }
};

/** @brief How writeSound writes. */
enum class FormatE
{
    WAV8,      ///< RIFF, 8 bits
    WAV24,     ///< RIFF, 24 bits
    FLOAT32,   ///< RIFF, 32-bit float
    AIFF16     ///< AIFF, 16 bits, the highest byte first
};
/** @var FormatE::WAV8
 *  @brief RIFF, 8 bits. */
/** @var FormatE::WAV24
 *  @brief RIFF, 24 bits. */
/** @var FormatE::FLOAT32
 *  @brief RIFF, 32-bit float. */
/** @var FormatE::AIFF16
 *  @brief AIFF, 16 bits, the highest byte first. */

/**
 * @brief Writes a sound file.
 * @param[in] file      where
 * @param[in] format    how
 * @param[in] rate      its rate, a whole number
 * @param[in] channels  its channels, all the same signal
 * @param[in] x         the signal
 */
void writeSound( const std::filesystem::path &file, FormatE format, int rate, int channels, const std::vector<float> &x )
{
    const bool          aiff = format == FormatE::AIFF16;
    const int           bytes = format == FormatE::WAV8 ? 1 : aiff ? 2 : format == FormatE::WAV24 ? 3 : 4;
    std::vector<char>   out;
    const auto          put = [&]( std::int64_t v, int n )
    { for ( int i = 0; i < n; ++i ) out.push_back( static_cast<char>( v >> ( 8 * ( aiff ? n - 1 - i : i ) ) ) ); };
    const auto          tag = [&]( const char *t ) { out.insert( out.end(), t, t + 4 ); };
    const std::int64_t  frames = static_cast<std::int64_t>( x.size() ), data = frames * bytes * channels;
    if ( aiff )
    {
        tag( "FORM" );
        put( 46 + data, 4 );
        tag( "AIFF" );
        tag( "COMM" );
        put( 18, 4 );
        put( channels, 2 );
        put( frames, 4 );
        put( 16, 2 );
        int e = 0;
        while ( ( rate >> e ) > 1 ) ++e;   // the 80-bit number: its exponent, then 64 bits from the leading one down
        put( 16383 + e, 2 );
        put( static_cast<std::int64_t>( static_cast<std::uint64_t>( rate ) << ( 63 - e ) ), 8 );
        tag( "SSND" );
        put( 8 + data, 4 );
        put( 0, 8 );
    }
    else
    {
        tag( "RIFF" );
        put( 36 + data, 4 );
        tag( "WAVE" );
        tag( "fmt " );
        put( 16, 4 );
        put( format == FormatE::FLOAT32 ? 3 : 1, 2 );
        put( channels, 2 );
        put( rate, 4 );
        put( static_cast<std::int64_t>( rate ) * channels * bytes, 4 );
        put( channels * bytes, 2 );
        put( 8 * bytes, 2 );
        tag( "data" );
        put( data, 4 );
    }
    for ( const float v : x )
        for ( int c = 0; c < channels; ++c )
        {
            if ( format == FormatE::FLOAT32 )
            {
                std::int32_t w = 0;
                std::memcpy( &w, &v, 4 );
                put( w, 4 );
            }
            else if ( format == FormatE::WAV8 )
                put( std::llround( 128.0 + 127.0 * v ), 1 );
            else
                put( std::llround( v * ( format == FormatE::WAV24 ? 8388607.0 : 32767.0 ) ), bytes );
        }
    std::ofstream( file, std::ios::binary ).write( out.data(), static_cast<std::streamsize>( out.size() ) );
}

/** @brief An environment variable set while it lives. */
struct Env
{
    std::string m_name;   ///< its name
    std::string m_was;    ///< what it held
    /** @brief Sets it. @param[in] name its name @param[in] value what it holds now */
    Env( const char *name, const std::string &value ) : m_name( name )
    {
        if ( const char *w = std::getenv( name ) ) m_was = w;
        _putenv_s( name, value.c_str() );
    }
    ~Env() { _putenv_s( m_name.c_str(), m_was.c_str() ); }
    Env( const Env & ) = delete;              ///< one owner
    Env &operator=( const Env & ) = delete;   ///< one owner
};

/** @brief A palette whose recordings are not there: the engine says what is missing and what plays. */
void testMissing()
{
    CorpusStatus s;
    s.m_wanted = "Choirs";
    s.m_why = "its recordings are missing";
    s.m_palette = "Bowls & Bells";
    check( corpusNote( s ) == "Choirs: its recordings are missing; Bowls & Bells plays instead", "the panel's line: " + corpusNote( s ) );
    s = CorpusStatus();
    s.m_clips = 45;
    s.m_failed = 3;
    check( corpusNote( s ) == "3 of 48 recordings could not be used", "and for a few of them: " + corpusNote( s ) );
    check( corpusNote( CorpusStatus() ).empty(), "nothing missing, nothing said" );
    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 64u << 20;
    const std::string whole = findLibrary();   // before the folder below takes its place
    TempFolder        folder( u8"zodiacal_loadtest_part" );
    std::filesystem::create_directories( folder.m_dir / "Textures" );
    const Env lib( "ZODIACAL_LIBRARY", folder.m_dir.string() );
    {
        auto e = std::make_unique<Engine>();
        e->setParam( ParamIdE::PALETTE, 0.0f );
        if ( !e->prepare( cfg, nullptr ) ) return check( false, "an engine without recordings" );
        const bool loaded = e->waitCorpus( 20.0 );
        const auto at = e->corpusStatus();
        check( !loaded && at.m_wanted == PaletteNames[0] && corpusNote( at ).find( "there is nothing to play" ) != std::string::npos,
               "a library without its files: " + corpusNote( at ) );
    }
    if ( whole.empty() ) return;
    // a small edition: five clips of the first palette, copied; it plays with those, and the next palette is missing
    int have = 0;
    for ( const int i : paletteClips( 0, 5, 1 ) )
    {
        std::error_code ec;
        have += std::filesystem::copy_file( std::filesystem::path( whole ) / catalogClip( i ).m_rel,
                                            folder.m_dir / catalogClip( i ).m_rel, ec );
    }
    auto e = std::make_unique<Engine>();
    e->setParam( ParamIdE::PALETTE, 0.0f );
    e->setParam( ParamIdE::PALETTE_SEED, 6.0f );
    if ( !e->prepare( cfg, nullptr ) ) return check( false, "an engine for a small library" );
    e->setRealtime( false );
    bool loaded = e->waitCorpus( 60.0 );
    auto at = e->corpusStatus();
    check( loaded && at.m_clips == have && at.m_failed == 0,
           "a small library plays the clips it has (" + std::to_string( at.m_clips ) + " of " + std::to_string( have ) + ")" );
    e->setParam( ParamIdE::PALETTE, 14.0f );
    e->waitCorpus( 60.0 );
    at = e->corpusStatus();
    check( corpusNote( at ) == std::string( PaletteNames[14] ) + ": its recordings are missing; " + PaletteNames[0] + " plays instead",
           "and names the palette it has nothing of: " + corpusNote( at ) );
}

/** @brief The player's own recordings: files of every kind read, cut, analysed and played, with and without a library. */
void testRecordings()
{
    constexpr int CdRate = 44100, StudioRate = 96000, OldRate = 22050;   // constant: rates of files, not of the engine
    constexpr int OwnRate = static_cast<int>( DefaultSampleRate );
    TempFolder    folder( u8"zodiacal_loadtest T\u00F6ne" );
    std::filesystem::create_directories( folder.m_dir / u8"Gl\u00E4ser" );
    std::vector<float> x;
    for ( const double hz : { 220.0, 261.63, 329.63 } ) tone( hz, OwnRate, 0.0, 30.0, 0.15, x );
    writeSound( folder.m_dir / "chord.wav", FormatE::WAV24, OwnRate, 2, x );
    std::vector<float> scale;
    const int          steps[] = { 60, 62, 64, 65, 67, 69, 71, 72 };
    for ( int k = 0; k < 8; ++k ) tone( ConcertA * std::pow( 2.0, ( steps[k] - 69 ) / 12.0 ), CdRate, k, k + 1.0, 0.3, scale );
    writeSound( folder.m_dir / u8"Gl\u00E4ser" / "scale.aif", FormatE::AIFF16, CdRate, 1, scale );
    Rng rng;
    rng.seed( 3 );
    x.assign( 5 * StudioRate, 0.0f );
    for ( float &v : x ) v = 0.3f * rng.bipolar();
    writeSound( folder.m_dir / "noise.wav", FormatE::FLOAT32, StudioRate, 1, x );
    writeSound( folder.m_dir / "silence.wav", FormatE::WAV24, CdRate, 1, std::vector<float>( 4 * CdRate, 0.0f ) );
    x.clear();
    tone( ConcertA, OldRate, 0.0, 1.0, 0.4, x );
    writeSound( folder.m_dir / "second.wav", FormatE::WAV8, OldRate, 1, x );
    std::ofstream( folder.m_dir / "broken.wav", std::ios::binary ) << "RIFF, or so it says, and then nothing of the kind";
    std::ofstream( folder.m_dir / "notes.txt" ) << "no sound file";

    const std::vector<std::string> files = recordingFiles( { folder.text() } );
    check( files.size() == 6, "six sound files in the folder and the one in it (" + std::to_string( files.size() ) + ")" );
    RecordingInfo     info;
    const std::string inner = TempFolder::text( folder.m_dir / u8"Gl\u00E4ser" / "scale.aif" );
    const bool        head = recordingInfo( inner, info );
    check( head && info.m_channels == 1 && info.m_rate == CdRate && info.m_frames == 8 * CdRate,
           "an AIFF's head, its folder named with an umlaut (" + std::to_string( info.m_rate ) + " Hz)" );
    std::vector<float> L, R;
    double             rate = 0.0, off = 0.0;
    bool               read = readRecording( inner, CdRate / 2, 1000, L, R, rate ) && L.size() == 1000 && rate == CdRate;
    for ( size_t i = 0; read && i < L.size(); ++i )
        off = std::max( off, std::fabs( static_cast<double>( L[i] ) - scale[static_cast<size_t>( CdRate / 2 ) + i] ) );
    check( read && off < 1e-4 && L == R, "a stretch of it is the signal written (off by " + std::to_string( off ) + ")" );
    read = readRecording( TempFolder::text( folder.m_dir / "noise.wav" ), 0, StudioRate, L, R, rate );
    check( read && rate == StudioRate / 2 && L.size() == StudioRate / 2, "a file at 96 kHz is taken down to 48" );
    x.assign( StudioRate, 0.0f );
    for ( size_t i = 0; i < x.size(); ++i )
        x[i] = static_cast<float>( 0.5 * std::sin( TwoPiD * 30000.0 * static_cast<double>( i ) / StudioRate ) );
    writeSound( folder.m_dir / "high.tmp", FormatE::FLOAT32, StudioRate, 1, x );
    readRecording( TempFolder::text( folder.m_dir / "high.tmp" ), 0, StudioRate, L, R, rate );
    const double high = levelDb( L, 1000, 40000 );
    check( L.size() > 41000 && high < -65.0,
           "and what lies over it is gone, not folded down (30 kHz at " + std::to_string( high ) + " dB)" );
    std::filesystem::remove( folder.m_dir / "high.tmp" );

    CorpusProgress progress;
    CorpusData     c = loadRecordings( files, 8, 1, "mine", &progress, 4 );
    int            sounding = 0;
    for ( const CorpusClip &k : c.m_clips ) sounding += k.m_units > 0;
    check( c.m_failed == 2 && c.m_clips.size() == 4 && sounding == 4,
           "four can be played, the silence and the broken one cannot (" + std::to_string( c.m_clips.size() ) + " and " +
               std::to_string( c.m_failed ) + ")" );
    int right = 0, wrong = 0, chord = 0, chordOf = 0;
    for ( const CorpusUnit &u : c.m_units )
    {
        const std::string &name = c.m_clips[static_cast<size_t>( u.m_clip )].m_name;
        if ( name.find( "scale" ) != std::string::npos && u.m_midi >= 0 )
            ( std::find( std::begin( steps ), std::end( steps ), 60 + u.m_midi % 12 ) != std::end( steps ) ? right : wrong )++;
        if ( name.find( "chord" ) != std::string::npos && ( u.m_flags & UNIT_SILENT ) == 0 )
        {
            ++chordOf;
            const float *h = u.m_chroma;
            chord += h[9] * h[9] + h[0] * h[0] + h[4] * h[4] > 0.9f;
        }
    }
    check( right > 20 && wrong == 0, "the scale's places know their notes (" + std::to_string( right ) + " right, " +
                                         std::to_string( wrong ) + " wrong)" );
    check( chordOf > 0 && chord * 10 >= chordOf * 9, "the chord's hold A, C and E (" + std::to_string( chord ) + " of " +
                                                          std::to_string( chordOf ) + ")" );
    std::vector<std::string> longOne;
    for ( const std::string &f : files )
        if ( f.find( "chord" ) != std::string::npos ) longOne.push_back( f );
    const CorpusData    parts = loadRecordings( longOne, 8, 1, "mine", nullptr, 2, 5.0 );
    std::vector<double> begins;
    for ( const CorpusClip &k : parts.m_clips ) begins.push_back( std::atof( k.m_name.substr( k.m_name.rfind( ':' ) + 1 ).c_str() ) );
    std::sort( begins.begin(), begins.end() );
    bool apart = begins.size() == 6;
    for ( size_t i = 1; i < begins.size(); ++i ) apart = apart && begins[i] - begins[i - 1] >= 4.0;
    check( apart, "a long recording gives excerpts side by side (" + std::to_string( begins.size() ) + ")" );
    progress.m_cancel.store( true );
    check( loadRecordings( files, 8, 1, "mine", &progress, 4 ).m_units.empty(), "a cancelled load brings nothing" );
    if ( const std::string lib = findLibrary(); !lib.empty() )
    {
        const std::string flac = lib + "/" + catalogClip( 0 ).m_rel;
        check( recordingInfo( flac, info ) && readRecording( flac, info.m_frames / 2, 5000, L, R, rate ) && L.size() == 5000,
               "a FLAC's stretch (" + std::to_string( info.m_frames ) + " frames)" );
    }

    EngineConfig cfg;
    cfg.m_realtimeGpuClass = false;
    cfg.m_maxGrains = 65536;
    cfg.m_corpusBytes = 128u << 20;
    const auto listing = [&folder]
    {
        std::string all;
        for ( const auto &f : std::filesystem::recursive_directory_iterator( folder.m_dir ) )
            all += TempFolder::text( f.path() ) + std::to_string( f.is_directory() ? 0 : f.file_size() ) + "@" +
                   std::to_string( f.last_write_time().time_since_epoch().count() ) + "\n";
        return all;
    };
    const std::string before = listing();
    const std::string nowhere = ( std::filesystem::temp_directory_path() / "zodiacal_loadtest_nowhere" ).string();
    const bool        installed = !findLibrary().empty();
    for ( const bool library : { false, true } )
    {
        if ( library && !installed ) continue;
        std::vector<std::unique_ptr<Env>> env;
        if ( !library )
            for ( const char *name : { "ZODIACAL_LIBRARY", "AMBIENT_LIBRARY", "USERPROFILE", "ProgramData" } )
                env.push_back( std::make_unique<Env>( name, nowhere ) );
        const std::string with = library ? "with the library: " : "without a library: ";
        auto              e = std::make_unique<Engine>();
        e->setParam( ParamIdE::AUTO, 0.0f );
        e->setParam( ParamIdE::PALETTE, 0.0f );
        e->setParam( ParamIdE::PALETTE_CLIPS, 6.0f );
        e->setRecordings( { folder.text() } );
        if ( !e->prepare( cfg, nullptr ) ) return check( false, "an engine for the recordings" );
        e->setRealtime( false );
        const bool   loaded = e->waitCorpus( 60.0 );
        CorpusStatus s = e->corpusStatus();
        check( loaded && s.m_state == CorpusStatus::StateE::READY && s.m_palette == "My recordings" && s.m_failed == 2,
               with + s.m_palette + ", " + std::to_string( s.m_clips ) + " clips; " + corpusNote( s ) );
        e->noteOn( 57, 0.8f, 0 );
        e->noteOn( 64, 0.8f, 0 );
        L.clear();
        R.clear();
        run( *e, 4.0, L, R );
        const double loud = levelDb( L, L.size() / 2, L.size() / 2 );
        check( loud > -50.0, with + "they sound (" + std::to_string( loud ) + " dB)" );
        e->setRecordings( { folder.text() + "/moved away" } );
        const bool palette = e->waitCorpus( 60.0 );
        s = e->corpusStatus();
        check( palette && corpusNote( s ).find( "My recordings: \"moved away\" is not there" ) == 0 &&
                   ( !library || s.m_palette == PaletteNames[0] ),
               with + corpusNote( s ) );
        e->setRecordings( {} );
        e->waitCorpus( 60.0 );
        s = e->corpusStatus();
        check( library ? corpusNote( s ).empty() && s.m_palette == PaletteNames[0] : !corpusNote( s ).empty(),
               with + "the palette again" + ( library ? "" : ": " + corpusNote( s ) ) );
    }
    check( listing() == before, "nothing was written into the player's folder" );
}

/**
 * @brief A strand is chosen by the whole stretch it reads. The palette: a clip that goes from the note to the next
 *        semitone after three seconds, one that dies away, one that ends, one that holds the note. Chosen by the first
 *        place alone the strands read across the change, into the decay and past the end; by the stretch they do not.
 */
void testPathChoice()
{
    CorpusData         c;
    std::vector<float> x;
    const auto         add = [&c, &x]( const char *name )
    {
        addClip( c, x.data(), x.data(), static_cast<std::int64_t>( x.size() ), DefaultSampleRate, 57, false, name, -1, -1 );
        x.clear();
    };
    const double a3 = 0.5 * ConcertA, aSharp3 = a3 * std::pow( 2.0, 1.0 / 12.0 );
    tone( a3, DefaultSampleRate, 0.0, 3.0, 0.2, x );
    tone( aSharp3, DefaultSampleRate, 3.0, 14.0, 0.2, x );
    add( "leaves" );
    tone( a3, DefaultSampleRate, 0.0, 14.0, 0.2, x );
    for ( size_t i = 0; i < x.size(); ++i )
        x[i] *= static_cast<float>( std::exp( -static_cast<double>( i ) / ( 0.8 * DefaultSampleRate ) ) );
    add( "dies" );
    tone( a3, DefaultSampleRate, 0.0, 3.0, 0.2, x );
    add( "ends" );
    tone( a3, DefaultSampleRate, 0.0, 30.0, 0.2, x );
    add( "holds" );
    constexpr double Change = 3.0;   // seconds: where the first clip leaves the note and the third one ends
    double           wrong[2] = {};
    std::string      counts[2];
    for ( const bool path : { false, true } )
    {
        auto         e = std::make_unique<Engine>();
        EngineConfig cfg;
        cfg.m_realtimeGpuClass = false;
        cfg.m_maxGrains = 65536;
        cfg.m_corpusBytes = 32u << 20;
        for ( ParamIdE id : { ParamIdE::AUTO, ParamIdE::DROPS, ParamIdE::GROUND, ParamIdE::BED } ) e->setParam( id, 0.0f );
        e->setParam( ParamIdE::SCAN, 1.0f );
        e->setPathChoice( path );
        std::vector<StrandChoice> all;
        e->logStrands( &all );
        CorpusData mine = c;
        if ( !e->prepare( cfg, nullptr ) || ( e->setRealtime( false ), !e->useCorpus( std::move( mine ) ) ) )
            return check( false, "an engine for the strands" );
        e->noteOn( 57, 0.8f, 0 );
        std::vector<float> L, R;
        run( *e, 40.0, L, R );
        const auto info = e->corpusInfo();
        int        across = 0, dying = 0, past = 0, n = 0;
        for ( const StrandChoice &s : all )
        {
            if ( s.m_unit < 0 ) continue;
            const int    clip = info->m_units[static_cast<size_t>( s.m_unit )].m_clip;
            const int    first = info->m_clips[static_cast<size_t>( clip )].m_firstUnit;
            const double from = ( s.m_unit - first ) * UnitHop / DefaultSampleRate + s.m_from, to = from + s.m_way,
                         slack = 0.1 * std::fabs( s.m_way );   // its ends are faded
            ++n;
            if ( clip == 0 ) across += std::min( from, to ) < Change - slack && std::max( from, to ) > Change + slack;
            if ( clip == 1 ) ++dying;
            if ( clip == 2 ) past += std::max( from, to ) > Change + slack;
        }
        wrong[path] = ( across + dying + past ) / std::max( 1.0, static_cast<double>( n ) );
        counts[path] = std::to_string( across ) + " across the change, " + std::to_string( dying ) + " into the decay, " +
                       std::to_string( past ) + " past the end, of " + std::to_string( n );
    }
    check( wrong[0] > 0.15 && wrong[1] < 0.03, "strands by their first place: " + counts[0] + "; by the stretch: " + counts[1] );
}
#endif
}   // namespace

/**
 * @brief The tests.
 * @param[in] argc  1, or 2 with a part of a test's name
 * @param[in] argv  the program and that part
 * @return the number of failed checks
 */
int main( int argc, char **argv )
{
    const char *only = argc > 1 ? argv[1] : "";
    const std::pair<const char *, void ( * )()> tests[] = {
        { "Loader", testLoader },
#ifndef GRANULAR_OLD_CORE
        { "Missing", testMissing },       { "Recordings", testRecordings },
        { "PathChoice", testPathChoice }, { "CardFails", testCardFails },
#endif
    };
    for ( const auto &[name, test] : tests )
        if ( std::strstr( name, only ) ) test();
    std::printf( g_failed ? "\n%d checks failed\n" : "\nall checks passed\n", g_failed );
    return g_failed;
}
