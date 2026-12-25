/**
 * @file Corpus.cpp
 * @brief Decoding, analysing and caching the corpus (Corpus.h).
 * @author Rene Weller
 */
#include "granular/Corpus.h"

#include "granular/Blur.h"
#include "granular/Catalog.h"
#include "granular/Dsp.h"
#include "granular/Recordings.h"

#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <numeric>
#include <thread>

#if defined( _WIN32 )
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace granular
{
namespace
{
constexpr int          Half = UnitWindow / 2;   ///< bins of the spectrum used
constexpr std::uint32_t CacheMagic = 0x494E555Au;   ///< "ZUNI"
constexpr std::uint32_t CacheVersion = 7;           ///< bumped whenever the analysis changes (7: the sieve, 7.2)
constexpr float         Partial = 0.5f;   ///< how far a unit's own level is levelled (0 the clip's only .. 1 fully)
// the harmonic sieve (Phase 7.2, 19.11.2026)
constexpr double SieveLow = 30.0;       ///< the lowest peak it reads, Hz
constexpr double SieveHigh = 5000.0;    ///< the highest, Hz
constexpr int    SievePeaks = 60;       ///< the strongest peaks it keeps
constexpr int    SieveSeeds = 8;        ///< peaks whose frequency, half and third are candidate fundamentals
constexpr int    SieveHarmonics = 12;   ///< multiples of a candidate it looks for
constexpr double SieveCents = 25.0;     ///< how near a peak must be to a multiple
constexpr double SieveOctaveUp = 0.9;   ///< a higher candidate wins when it explains this much of the best's power
constexpr double SieveLeast = 0.08;     ///< a series explaining less of the band's power is not a note
constexpr int    SieveNotes = 3;        ///< fundamentals at most
constexpr double SieveLoose = 0.5;      ///< the weight of peaks no series explains, in the chroma
constexpr double SureFrom = 0.25;       ///< the explained share at which the tuning starts to count
constexpr double SureSpan = 0.35;       ///< and over which it comes to count fully
constexpr float  QuietPeak = 1e-4f;     ///< a recording that never comes over this (-80 dB) holds nothing
constexpr int    OwnNote = -2;          ///< join(): the units keep the notes heard in them

/** @brief The FFT's tables for UnitWindow points, made once. */
struct FftTables
{
    std::vector<std::complex<float>> m_twiddle;   ///< e^{-2 pi i k / N}, k < N/2
    std::vector<int>                 m_rev;       ///< the bit reversal
    std::vector<float>               m_hann;      ///< the analysis window

    FftTables() : m_twiddle( Half ), m_rev( UnitWindow ), m_hann( UnitWindow )
    {
        for ( int k = 0; k < Half; ++k )
            m_twiddle[k] = std::polar( 1.0f, static_cast<float>( -TwoPiD * k / UnitWindow ) );
        int bits = 0;
        while ( ( 1 << bits ) < UnitWindow ) ++bits;
        for ( int i = 0; i < UnitWindow; ++i )
        {
            int r = 0;
            for ( int b = 0; b < bits; ++b )
                if ( i & ( 1 << b ) ) r |= 1 << ( bits - 1 - b );
            m_rev[i] = r;
        }
        for ( int i = 0; i < UnitWindow; ++i )
            m_hann[i] = static_cast<float>( 0.5 - 0.5 * std::cos( TwoPiD * i / UnitWindow ) );
    }
};

/** @return the tables */
const FftTables &fftTables()
{
    static const FftTables t;
    return t;
}

/**
 * @brief An in-place radix-2 FFT of UnitWindow points.
 * @param[in,out] x  the signal in, the spectrum out
 */
void fft( std::vector<std::complex<float>> &x )
{
    const FftTables &t = fftTables();
    for ( int i = 0; i < UnitWindow; ++i )
        if ( i < t.m_rev[i] ) std::swap( x[i], x[t.m_rev[i]] );
    for ( int len = 2; len <= UnitWindow; len <<= 1 )
    {
        const int step = UnitWindow / len;
        for ( int i = 0; i < UnitWindow; i += len )
            for ( int k = 0; k < len / 2; ++k )
            {
                const std::complex<float> w = t.m_twiddle[k * step];
                const std::complex<float> a = x[i + k], b = x[i + k + len / 2] * w;
                x[i + k] = a + b;
                x[i + k + len / 2] = a - b;
            }
    }
}

/** @brief The units of one clip as the cache keeps them. */
struct CachedUnits
{
    float                   m_loudDb = -20.0f;   ///< the clip's RMS after normalisation
    std::vector<CorpusUnit> m_units;             ///< its units (m_clip 0)
    std::vector<float>      m_unitDb;            ///< their RMS
};

/**
 * @brief Where a clip's units are cached.
 * @param[in] rel  the clip's path in the library
 * @return the cache file, empty when there is no place for one
 */
std::filesystem::path cachePath( const std::string &rel )
{
    const char *local = std::getenv( "LOCALAPPDATA" );
    if ( local == nullptr ) return {};
    std::string name = rel;
    for ( char &c : name )
        if ( c == '/' || c == '\\' || c == ':' ) c = '_';
    return std::filesystem::path( local ) / "Zodiacal" / "Units" / ( name + ".units" );
}

/**
 * @brief The stamp of a file: its size and time, so that a changed clip is analysed again.
 * @param[in] file  the file
 * @return size xor time, 0 when it cannot be read
 */
std::uint64_t stampOf( const std::filesystem::path &file )
{
    std::error_code ec;
    const auto      size = std::filesystem::file_size( file, ec );
    if ( ec ) return 0;
    const auto t = std::filesystem::last_write_time( file, ec );
    if ( ec ) return 0;
    return static_cast<std::uint64_t>( size ) * 0x9E3779B97F4A7C15ull ^
           static_cast<std::uint64_t>( t.time_since_epoch().count() );
}

/**
 * @brief Reads a clip's units from the cache.
 * @param[in]  file   the cache file
 * @param[in]  stamp  the clip's stamp
 * @param[out] out    receives the units
 * @return true when the cache had them for this stamp
 */
bool readCache( const std::filesystem::path &file, std::uint64_t stamp, CachedUnits &out )
{
    std::ifstream in( file, std::ios::binary );
    if ( !in ) return false;
    std::uint32_t magic = 0, version = 0, count = 0;
    std::uint64_t st = 0;
    in.read( reinterpret_cast<char *>( &magic ), 4 );
    in.read( reinterpret_cast<char *>( &version ), 4 );
    in.read( reinterpret_cast<char *>( &st ), 8 );
    in.read( reinterpret_cast<char *>( &count ), 4 );
    in.read( reinterpret_cast<char *>( &out.m_loudDb ), 4 );
    if ( !in || magic != CacheMagic || version != CacheVersion || st != stamp || count > 1000000 ) return false;
    out.m_units.resize( count );
    out.m_unitDb.resize( count );
    in.read( reinterpret_cast<char *>( out.m_units.data() ), static_cast<std::streamsize>( count * sizeof( CorpusUnit ) ) );
    in.read( reinterpret_cast<char *>( out.m_unitDb.data() ), static_cast<std::streamsize>( count * sizeof( float ) ) );
    return static_cast<bool>( in );
}

/**
 * @brief Writes a clip's units into the cache (through a temporary file, so a reader never sees half of one).
 * @param[in] file   the cache file
 * @param[in] stamp  the clip's stamp
 * @param[in] u      the units
 */
void writeCache( const std::filesystem::path &file, std::uint64_t stamp, const CachedUnits &u )
{
    std::error_code ec;
    std::filesystem::create_directories( file.parent_path(), ec );
    const std::filesystem::path tmp = file.string() + ".tmp" + std::to_string( GetCurrentThreadId() );
    {
        std::ofstream o( tmp, std::ios::binary );
        if ( !o ) return;
        const std::uint32_t magic = CacheMagic, version = CacheVersion,
                            count = static_cast<std::uint32_t>( u.m_units.size() );
        o.write( reinterpret_cast<const char *>( &magic ), 4 );
        o.write( reinterpret_cast<const char *>( &version ), 4 );
        o.write( reinterpret_cast<const char *>( &stamp ), 8 );
        o.write( reinterpret_cast<const char *>( &count ), 4 );
        o.write( reinterpret_cast<const char *>( &u.m_loudDb ), 4 );
        o.write( reinterpret_cast<const char *>( u.m_units.data() ),
                 static_cast<std::streamsize>( count * sizeof( CorpusUnit ) ) );
        o.write( reinterpret_cast<const char *>( u.m_unitDb.data() ), static_cast<std::streamsize>( count * sizeof( float ) ) );
    }
    std::filesystem::rename( tmp, file, ec );
    if ( ec ) std::filesystem::remove( tmp, ec );
}

/** @brief One clip, decoded and analysed, waiting to be joined to the corpus. */
struct Loaded
{
    bool                      m_ok = false;   ///< it could be read
    std::vector<std::int16_t> m_audio;        ///< interleaved stereo, normalised
    double                    m_rate = 44100.0;   ///< its rate
    CachedUnits               m_units;        ///< its units
    std::int64_t              m_offset = 0;   ///< where the excerpt begins in the file, frames
    bool                      m_whole = true; ///< the excerpt is the whole clip
};

/**
 * @brief Normalises float stereo to 16 bits.
 * @param[in]  L       left
 * @param[in]  R       right
 * @param[in]  frames  length
 * @param[in]  rate    its sample rate
 * @param[out] out     receives interleaved 16-bit stereo
 * @param[out] mono    receives the normalised mono sum
 * @return false when the clip is silent
 */
bool normalise( const float *L, const float *R, std::int64_t frames, double rate, std::vector<std::int16_t> &out,
                std::vector<float> &mono )
{
    // the offset and the rumble under 20 Hz out first (some recordings carry a DC offset that every grain would turn
    // into a thump): the mean, then a DC blocker
    double ml = 0.0, mr = 0.0;
    for ( std::int64_t i = 0; i < frames; ++i )
    {
        ml += L[i];
        mr += R[i];
    }
    ml /= static_cast<double>( frames );
    mr /= static_cast<double>( frames );
    std::vector<float> l( static_cast<size_t>( frames ) ), r( static_cast<size_t>( frames ) );
    const float        pole = static_cast<float>( 1.0 - TwoPiD * 20.0 / rate );
    float              xl = 0.0f, xr = 0.0f, yl = 0.0f, yr = 0.0f;
    float              peak = 0.0f;
    for ( std::int64_t i = 0; i < frames; ++i )
    {
        const float a = L[i] - static_cast<float>( ml ), b = R[i] - static_cast<float>( mr );
        yl = a - xl + pole * yl;
        yr = b - xr + pole * yr;
        xl = a;
        xr = b;
        l[static_cast<size_t>( i )] = yl;
        r[static_cast<size_t>( i )] = yr;
        peak = std::max( { peak, std::fabs( yl ), std::fabs( yr ) } );
    }
    if ( !( peak > 1e-6f ) ) return false;
    const float g = 0.98f / peak;
    out.resize( static_cast<size_t>( frames ) * 2 );
    mono.resize( static_cast<size_t>( frames ) );
    for ( std::int64_t i = 0; i < frames; ++i )
    {
        const float lv = l[static_cast<size_t>( i )] * g, rv = r[static_cast<size_t>( i )] * g;
        out[static_cast<size_t>( 2 * i )] = static_cast<std::int16_t>( std::lrint( lv * 32767.0f ) );
        out[static_cast<size_t>( 2 * i + 1 )] = static_cast<std::int16_t>( std::lrint( rv * 32767.0f ) );
        mono[static_cast<size_t>( i )] = 0.5f * ( lv + rv );
    }
    return true;
}

/**
 * @brief The RMS of a signal, dB.
 * @param[in] x  the signal
 * @param[in] n  its length
 * @return dB, -120 for silence
 */
float rmsDb( const float *x, std::int64_t n )
{
    double s = 0.0;
    for ( std::int64_t i = 0; i < n; ++i ) s += static_cast<double>( x[i] ) * x[i];
    return n > 0 && s > 0.0 ? static_cast<float>( 10.0 * std::log10( s / static_cast<double>( n ) ) ) : -120.0f;
}

/**
 * @brief Sets the units' gains from their level and the clip's.
 * @param[in,out] u  the clip's units
 */
void levelUnits( CachedUnits &u )
{
    for ( size_t i = 0; i < u.m_units.size(); ++i )
    {
        // a silent unit keeps the clip's own gain: lifting a fade's floor by 24 dB would only lift its noise
        const float own = ( u.m_units[i].m_flags & UNIT_SILENT )
                              ? u.m_loudDb
                              : u.m_loudDb + Partial * ( u.m_unitDb[i] - u.m_loudDb );
        u.m_units[i].m_gain = dbToGain( std::clamp( UnitLevelDb - own, -30.0f, 24.0f ) );
    }
}

/**
 * @brief Lowers the calling thread's priority while it lives (the loader must not stutter the audio or the desktop).
 */
struct BelowNormal
{
#if defined( _WIN32 )
    int m_was = GetThreadPriority( GetCurrentThread() );   ///< the priority it had
    BelowNormal() { SetThreadPriority( GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL ); }   ///< lowers it
    ~BelowNormal() { SetThreadPriority( GetCurrentThread(), m_was ); }                          ///< restores it
#endif
    BelowNormal( const BelowNormal & ) = delete;              ///< one per scope
    BelowNormal &operator=( const BelowNormal & ) = delete;   ///< one per scope
};

/**
 * @brief Decodes and analyses one clip of the catalogue (an excerpt of it).
 * @param[in] library      the library's folder
 * @param[in] index        the clip's index in the catalogue
 * @param[in] seed         where the excerpt lies (the palette's draw)
 * @param[in] clipSeconds  the excerpt's length, seconds; 0 the whole clip
 * @param[in] cancel       ends the analysis early (may be null)
 * @return the clip, m_ok false when it could not be read or was cancelled
 */
Loaded loadOne( const std::string &library, int index, std::uint32_t seed, double clipSeconds,
                const std::atomic<bool> *cancel )
{
    Loaded                      out;
    const CatalogClip          &c = catalogClip( index );
    const std::filesystem::path file = std::filesystem::path( library ) / c.m_rel;
    drflac                     *f = drflac_open_file( file.string().c_str(), nullptr );
    if ( f == nullptr ) return out;
    const unsigned int  channels = f->channels, rate = f->sampleRate;
    const drflac_uint64 total = f->totalPCMFrameCount;
    // the excerpt: clipSeconds of the clip, from a place the draw decides (the whole clip when it is shorter)
    drflac_uint64 want = total;
    if ( clipSeconds > 0.0 ) want = std::min<drflac_uint64>( total, static_cast<drflac_uint64>( clipSeconds * rate ) );
    drflac_uint64 offset = 0;
    if ( total > want )
    {
        std::uint64_t h =
            ( static_cast<std::uint64_t>( seed ) << 32 ) ^ static_cast<std::uint64_t>( index ) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 29;
        h *= 0xBF58476D1CE4E5B9ull;
        h ^= h >> 32;
        offset = h % ( total - want );
        if ( !drflac_seek_to_pcm_frame( f, offset ) ) offset = 0;
    }
    std::vector<float>  pcm( static_cast<size_t>( want ) * std::max( 1u, channels ) );
    const drflac_uint64 frames = channels > 0 ? drflac_read_pcm_frames_f32( f, want, pcm.data() ) : 0;
    drflac_close( f );
    if ( frames < static_cast<drflac_uint64>( UnitWindow ) || channels < 1 ) return out;
    out.m_offset = static_cast<std::int64_t>( offset );
    out.m_whole = frames >= total;
    const std::int64_t n = static_cast<std::int64_t>( frames );
    std::vector<float> L( static_cast<size_t>( n ) ), R( static_cast<size_t>( n ) );
    for ( std::int64_t i = 0; i < n; ++i )
    {
        L[static_cast<size_t>( i )] = pcm[static_cast<size_t>( i ) * channels];
        R[static_cast<size_t>( i )] = pcm[static_cast<size_t>( i ) * channels + ( channels > 1 ? 1 : 0 )];
    }
    std::vector<float> mono;
    if ( !normalise( L.data(), R.data(), n, rate, out.m_audio, mono ) ) return out;
    out.m_rate = rate;
    const std::filesystem::path cache =
        cachePath( std::string( c.m_rel ) + "@" + std::to_string( offset ) + "+" + std::to_string( frames ) );
    const std::uint64_t         stamp = stampOf( file );
    if ( cache.empty() || !readCache( cache, stamp, out.m_units ) )
    {
        out.m_units = {};
        out.m_units.m_loudDb = rmsDb( mono.data(), n );
        // the clip's note is a prior for single notes only: a chord's or a scale's other notes are not its root
        const int prior = std::strcmp( catalogHarmony( c.m_harmony ), "single note" ) == 0 ? c.m_midi : -1;
        analyseUnits( mono.data(), n, rate, c.m_kind == 1 && out.m_whole, prior, out.m_units.m_units,
                      out.m_units.m_unitDb, cancel );
        if ( cancel != nullptr && cancel->load() ) return out;   // incomplete: not for the cache
        levelUnits( out.m_units );
        if ( !cache.empty() ) writeCache( cache, stamp, out.m_units );
    }
    out.m_ok = true;
    return out;
}

/** @brief An excerpt of one of the player's recordings. */
struct Excerpt
{
    std::string  m_file;       ///< the file, UTF-8
    double       m_rate = 0;   ///< its rate, Hz
    std::int64_t m_from = 0;   ///< the excerpt's first frame in it
    std::int64_t m_frames = 0;   ///< and its length
};

/**
 * @brief Reads and analyses an excerpt of a recording.
 * @param[in] e       which
 * @param[in] cancel  ends the analysis early (may be null)
 * @return it, m_ok false when it could not be read, holds nothing, or was cancelled
 */
Loaded loadExcerpt( const Excerpt &e, const std::atomic<bool> *cancel )
{
    Loaded             out;
    std::vector<float> L, R, mono;
    double             rate = 0.0;
    if ( !readRecording( e.m_file, e.m_from, e.m_frames, L, R, rate ) ) return out;
    const std::int64_t n = static_cast<std::int64_t>( L.size() );
    float              peak = 0.0f;
    for ( std::int64_t i = 0; i < n; ++i )
        peak = std::max( { peak, std::fabs( L[static_cast<size_t>( i )] ), std::fabs( R[static_cast<size_t>( i )] ) } );
    if ( n < UnitWindow || peak < QuietPeak || !normalise( L.data(), R.data(), n, rate, out.m_audio, mono ) ) return out;
    out.m_rate = rate;
    out.m_offset = static_cast<std::int64_t>( static_cast<double>( e.m_from ) / e.m_rate * rate );
    out.m_whole = false;   // its name says where it lies
    // cached beside the library's units, under the hash of its path: a folder is another file's namesake's
    std::uint64_t h = 14695981039346656037ull;
    for ( const char c : e.m_file ) h = ( h ^ static_cast<unsigned char>( c ) ) * 1099511628211ull;
    char name[96];
    std::snprintf( name, sizeof( name ), "own_%016llx@%lld+%lld", static_cast<unsigned long long>( h ),
                   static_cast<long long>( e.m_from ), static_cast<long long>( n ) );
    const std::filesystem::path cache = cachePath( name );
    const std::uint64_t         stamp = stampOf( std::filesystem::path( std::u8string( e.m_file.begin(), e.m_file.end() ) ) );
    if ( cache.empty() || !readCache( cache, stamp, out.m_units ) )
    {
        out.m_units = {};
        out.m_units.m_loudDb = rmsDb( mono.data(), n );
        analyseUnits( mono.data(), n, rate, false, -1, out.m_units.m_units, out.m_units.m_unitDb, cancel );
        if ( cancel != nullptr && cancel->load() ) return out;
        levelUnits( out.m_units );
        if ( !cache.empty() ) writeCache( cache, stamp, out.m_units );
    }
    out.m_ok = !out.m_units.m_units.empty();
    return out;
}

/**
 * @brief Loads clips on several threads below the normal priority.
 * @param[in]     n         how many
 * @param[in]     threads   how many at once
 * @param[in,out] progress  how far it has come (may be null); its cancel ends it
 * @param[in]     one       loads the i-th
 * @return the clips
 */
std::vector<Loaded> loadMany( int n, int threads, CorpusProgress *progress, const std::function<Loaded( int )> &one )
{
    if ( progress )
    {
        progress->m_done.store( 0 );
        progress->m_total.store( n );
    }
    std::vector<Loaded> loaded( static_cast<size_t>( n ) );
    std::atomic<int>    next{ 0 };
    auto                work = [&]
    {
        BelowNormal low;
        for ( int i; ( i = next.fetch_add( 1 ) ) < n; )
        {
            if ( progress && progress->m_cancel.load() ) break;
            loaded[static_cast<size_t>( i )] = one( i );
            if ( progress ) progress->m_done.fetch_add( 1 );
        }
    };
    std::vector<std::thread> pool;
    for ( int t = 1; t < std::clamp( threads, 1, 16 ); ++t ) pool.emplace_back( work );
    work();
    for ( auto &t : pool ) t.join();
    return loaded;
}

/**
 * @brief Where an excerpt lies, for its name.
 * @param[in] l  the clip
 * @return " @ 1:05"
 */
std::string placeOf( const Loaded &l )
{
    const int at = static_cast<int>( static_cast<double>( l.m_offset ) / l.m_rate );
    return " @ " + std::to_string( at / 60 ) + ":" + ( at % 60 < 10 ? "0" : "" ) + std::to_string( at % 60 );
}

/**
 * @brief Joins a decoded clip to the corpus.
 * @param[in,out] corpus    the corpus
 * @param[in,out] l         the clip (its audio is moved out)
 * @param[in]     name      its name
 * @param[in]     midi      its note, -1 none, OwnNote: its units keep what the sieve heard
 * @param[in]     loop      a seamless loop
 * @param[in]     catalog   its catalogue index
 * @param[in]     category  its category
 */
void join( CorpusData &corpus, Loaded &l, const std::string &name, int midi, bool loop, int catalog, int category )
{
    CorpusClip clip;
    clip.m_catalog = catalog;
    clip.m_name = name;
    clip.m_category = category;
    clip.m_midi = midi == OwnNote ? -1 : midi;
    clip.m_rate = l.m_rate;
    clip.m_offset = corpus.frames();
    clip.m_frames = static_cast<std::int64_t>( l.m_audio.size() / 2 );
    clip.m_loop = loop;
    clip.m_loudDb = l.m_units.m_loudDb;
    clip.m_firstUnit = static_cast<int>( corpus.m_units.size() );
    clip.m_units = static_cast<int>( l.m_units.m_units.size() );
    const int index = static_cast<int>( corpus.m_clips.size() );
    corpus.m_audio.insert( corpus.m_audio.end(), l.m_audio.begin(), l.m_audio.end() );
    std::vector<std::int16_t>().swap( l.m_audio );
    for ( size_t i = 0; i < l.m_units.m_units.size(); ++i )
    {
        CorpusUnit u = l.m_units.m_units[i];
        u.m_clip = index;
        if ( midi != OwnNote ) u.m_midi = midi;
        u.m_flags = ( u.m_flags & UNIT_SILENT ) | ( loop ? UNIT_LOOP : 0 );
        u.m_level = l.m_units.m_unitDb[i];   // (the cache keeps it beside the units)
        corpus.m_units.push_back( u );
        corpus.m_unitDb.push_back( l.m_units.m_unitDb[i] );
    }
    corpus.m_clips.push_back( std::move( clip ) );
}
}   // namespace

double CorpusData::seconds() const
{
    double s = 0.0;
    for ( const CorpusClip &c : m_clips ) s += static_cast<double>( c.m_frames ) / c.m_rate;
    return s;
}

namespace
{
/** @brief A spectral peak the sieve reads. */
struct Peak
{
    double m_hz;            ///< its frequency, parabolically interpolated
    double m_pow;           ///< its power (the main lobe's five bins)
    int    m_series = -1;   ///< the fundamental that explains it, -1 none yet
    int    m_n = 0;         ///< as which multiple
};

/** @brief What the sieve reads from one spectrum. */
struct PitchRead
{
    double m_power[12] = {};   ///< power per pitch class: the fundamentals, the loose peaks at half weight
    double m_tune = 0.0;       ///< cents from equal temperament (from the prior's note when it was taken)
    double m_pitch = 0.0;      ///< the strongest series' share of the band's power
    int    m_midi = -1;        ///< its fundamental's note, -1 none
    double m_sure = 0.0;       ///< every series' share
};

/**
 * @brief A frequency's pitch class.
 * @param[in] hz  the frequency
 * @return 0 (C) .. 11 (B), equal temperament at 440 Hz
 */
int pitchClassOf( double hz )
{
    return ( ( static_cast<int>( std::lround( 69.0 + 12.0 * std::log2( hz / ConcertA ) ) ) % 12 ) + 12 ) % 12;
}

/**
 * @brief How much of the peaks left a candidate fundamental explains.
 * @param[in] peaks  the peaks (those of a series already found are skipped)
 * @param[in] f0     the candidate, Hz
 * @return the power of the peaks within SieveCents of its multiples, halved when it has no fundamental of its own (a
 *         virtual pitch under two real notes, C3 under C4 and G4, must lose to them)
 */
double sieveScore( const std::vector<Peak> &peaks, double f0 )
{
    double s = 0.0, top = 0.0, own = 0.0;
    for ( const Peak &q : peaks )
    {
        if ( q.m_series >= 0 ) continue;
        const long n = std::lround( q.m_hz / f0 );
        if ( n < 1 || n > SieveHarmonics ) continue;
        if ( std::fabs( 1200.0 * std::log2( q.m_hz / ( static_cast<double>( n ) * f0 ) ) ) >= SieveCents ) continue;
        s += q.m_pow;
        top = std::max( top, q.m_pow );
        if ( n == 1 ) own = std::max( own, q.m_pow );
    }
    return own >= 0.01 * top ? s : 0.5 * s;
}

/**
 * @brief Reads the notes of one power spectrum by a harmonic sieve.
 * @param[in] pw     the power spectrum, PitchWindow / 2 bins
 * @param[in] binHz  Hz a bin
 * @param[in] prior  the note the clip was made at, -1 none
 * @return the read
 */
PitchRead readPitch( const std::vector<float> &pw, double binHz, int prior )
{
    PitchRead out;
    const int lo = std::max( 2, static_cast<int>( std::ceil( SieveLow / binHz ) ) );
    const int hi = std::min( static_cast<int>( pw.size() ) - 3, static_cast<int>( SieveHigh / binHz ) );
    double    band = 0.0, top = 0.0;
    for ( int k = lo; k <= hi; ++k )
    {
        band += pw[k];
        top = std::max( top, static_cast<double>( pw[k] ) );
    }
    if ( !( band > 0.0 ) ) return out;
    std::vector<Peak> peaks;
    for ( int k = lo; k <= hi; ++k )
    {
        if ( !( pw[k] > pw[k - 1] && pw[k] >= pw[k + 1] && pw[k] > top * 1e-5 ) ) continue;
        const double a = std::log( pw[k - 1] + 1e-30 ), b = std::log( pw[k] + 1e-30 ),
                     c = std::log( pw[k + 1] + 1e-30 );
        const double den = a - 2.0 * b + c;
        const double d = den < 0.0 ? std::clamp( 0.5 * ( a - c ) / den, -0.5, 0.5 ) : 0.0;
        double       p = 0.0;
        for ( int j = k - 2; j <= k + 2; ++j ) p += pw[j];
        peaks.push_back( { ( k + d ) * binHz, p } );
    }
    std::sort( peaks.begin(), peaks.end(), []( const Peak &x, const Peak &y ) { return x.m_pow > y.m_pow; } );
    if ( static_cast<int>( peaks.size() ) > SievePeaks ) peaks.resize( SievePeaks );
    double f0s[SieveNotes] = {}, got[SieveNotes] = {};
    int    notes = 0;
    while ( notes < SieveNotes )
    {
        std::vector<double> cands;
        int                 seeds = 0;
        for ( const Peak &q : peaks )
        {
            if ( q.m_series >= 0 ) continue;
            for ( int d = 1; d <= 3; ++d )
                if ( q.m_hz / d >= 0.9 * SieveLow ) cands.push_back( q.m_hz / d );
            if ( ++seeds == SieveSeeds ) break;
        }
        if ( cands.empty() ) break;
        std::vector<double> score( cands.size() );
        double              best = 0.0;
        for ( size_t i = 0; i < cands.size(); ++i )
        {
            score[i] = sieveScore( peaks, cands[i] );
            best = std::max( best, score[i] );
        }
        // the highest candidate that explains nearly as much: the note, not the octave under it
        double f0 = 0.0, s = 0.0;
        for ( size_t i = 0; i < cands.size(); ++i )
            if ( score[i] >= SieveOctaveUp * best && cands[i] > f0 )
            {
                f0 = cands[i];
                s = score[i];
            }
        if ( s < SieveLeast * band ) break;
        for ( Peak &q : peaks )
        {
            if ( q.m_series >= 0 ) continue;
            const long n = std::lround( q.m_hz / f0 );
            if ( n < 1 || n > SieveHarmonics ) continue;
            if ( std::fabs( 1200.0 * std::log2( q.m_hz / ( static_cast<double>( n ) * f0 ) ) ) >= SieveCents ) continue;
            q.m_series = notes;
            q.m_n = static_cast<int>( n );
        }
        f0s[notes] = f0;
        got[notes] = s;
        ++notes;
    }
    // the tuning: the circular mean (period 100 cents) of the fundamentals the explained peaks imply, by power
    double re = 0.0, im = 0.0;
    for ( const Peak &q : peaks )
    {
        if ( q.m_series < 0 ) continue;
        const double cents = 1200.0 * std::log2( q.m_hz / q.m_n / ConcertA );
        re += q.m_pow * std::cos( TwoPiD * cents / 100.0 );
        im += q.m_pow * std::sin( TwoPiD * cents / 100.0 );
    }
    if ( notes > 0 && ( re != 0.0 || im != 0.0 ) )
        out.m_tune = std::atan2( im, re ) / ( TwoPiD ) * 100.0;
    for ( int i = 0; i < notes; ++i )
    {
        int pc = pitchClassOf( f0s[i] );
        if ( i == 0 && prior >= 0 )
        {   // the clip's note decides between the two neighbours a unit far off stands between
            double rel = std::fmod( 1200.0 * std::log2( f0s[0] / ConcertA ) - 100.0 * ( prior - 69 ), 1200.0 );
            if ( rel > 600.0 ) rel -= 1200.0;
            if ( rel <= -600.0 ) rel += 1200.0;
            if ( std::fabs( rel ) < 100.0 )
            {
                pc = ( ( prior % 12 ) + 12 ) % 12;
                out.m_tune += 100.0 * std::lround( ( rel - out.m_tune ) / 100.0 );
            }
        }
        out.m_power[pc] += got[i];
    }
    for ( const Peak &q : peaks )
        if ( q.m_series < 0 ) out.m_power[pitchClassOf( q.m_hz )] += SieveLoose * q.m_pow;
    if ( notes > 0 && got[0] >= SureFrom * band )
        out.m_midi = std::clamp( static_cast<int>( std::lround( 69.0 + 12.0 * std::log2( f0s[0] / ConcertA ) ) ), 0, 127 );
    double all = 0.0;
    for ( int i = 0; i < notes; ++i ) all += got[i];
    out.m_pitch = notes > 0 ? std::min( 1.0, got[0] / band ) : 0.0;
    out.m_sure = std::min( 1.0, all / band );
    return out;
}

/**
 * @brief The Hann window of PitchWindow points, made once.
 * @return the window
 */
const std::vector<float> &pitchHann()
{
    static const std::vector<float> w = []
    {
        std::vector<float> h( PitchWindow );
        for ( int i = 0; i < PitchWindow; ++i )
            h[static_cast<size_t>( i )] =
                static_cast<float>( 0.5 - 0.5 * std::cos( TwoPiD * i / PitchWindow ) );
        return h;
    }();
    return w;
}

}   // namespace

void analyseUnits( const float *mono, std::int64_t frames, double rate, bool loop, int prior,
                   std::vector<CorpusUnit> &units, std::vector<float> &unitDb, const std::atomic<bool> *cancel )
{
    (void)loop;
    const FftTables                 &t = fftTables();
    static const RealFft             pitchFft( PitchWindow );   // forward() keeps no state: shared by the loaders
    const std::vector<float>        &hann = pitchHann();
    std::vector<std::complex<float>> x( UnitWindow );
    std::vector<float>               mag( Half ), prev( Half, 0.0f ), flux;
    std::vector<float>               px( PitchWindow ), pre( PitchWindow ), pim( PitchWindow ), ppw( PitchWindow / 2 );
    const double                     binHz = rate / UnitWindow;
    int                              lo = 1, hi = Half - 1, flatLo = 1, flatHi = Half - 1, presLo = Half, presHi = 0;
    for ( int k = 1; k < Half; ++k )
    {
        const double f = k * binHz;
        if ( f < 100.0 ) flatLo = k + 1;
        if ( f <= 10000.0 ) flatHi = k;
        if ( f >= 1425.0 && f < 5700.0 )
        {
            presLo = std::min( presLo, k );
            presHi = std::max( presHi, k );
        }
    }
    const size_t first = units.size();
    bool         havePrev = false;
    for ( std::int64_t s = 0; s + UnitWindow <= frames; s += UnitHop )
    {
        if ( cancel != nullptr && cancel->load( std::memory_order_relaxed ) ) return;
        const float *w = mono + s;
        const float  db = rmsDb( w, UnitWindow );
        for ( int i = 0; i < UnitWindow; ++i ) x[i] = { w[i] * t.m_hann[i], 0.0f };
        fft( x );
        double pSum = 0.0, fSum = 0.0, magSum = 0.0, fluxSum = 0.0, logSum = 0.0, linSum = 0.0, presSum = 0.0;
        for ( int k = lo; k <= hi; ++k )
        {
            const float p = std::norm( x[k] );
            mag[k] = std::sqrt( p );
            pSum += p;
            fSum += p * ( k * binHz );
            magSum += mag[k];
            if ( havePrev ) fluxSum += std::max( 0.0f, mag[k] - prev[k] );
            if ( k >= presLo && k <= presHi ) presSum += p;
            if ( k >= flatLo && k <= flatHi )
            {
                logSum += std::log( p + 1e-12 );
                linSum += p + 1e-12;
            }
        }
        std::swap( mag, prev );
        havePrev = true;
        CorpusUnit u{};
        const bool silent = db < -70.0f || !( pSum > 0.0 );
        // the pitches over PitchWindow frames centred on the unit (zeros past the clip's ends)
        const std::int64_t at = s + UnitWindow / 2 - PitchWindow / 2;
        for ( int i = 0; i < PitchWindow; ++i )
        {
            const std::int64_t j = at + i;
            px[static_cast<size_t>( i )] = j >= 0 && j < frames ? mono[j] * hann[static_cast<size_t>( i )] : 0.0f;
        }
        pitchFft.forward( px.data(), pre.data(), pim.data() );
        for ( int k = 0; k < PitchWindow / 2; ++k )
            ppw[static_cast<size_t>( k )] = pre[static_cast<size_t>( k )] * pre[static_cast<size_t>( k )] +
                                            pim[static_cast<size_t>( k )] * pim[static_cast<size_t>( k )];
        const PitchRead pr = silent ? PitchRead{} : readPitch( ppw, rate / PitchWindow, prior );
        double          norm = 0.0;
        for ( double c : pr.m_power ) norm += c;
        for ( int k = 0; k < 12; ++k )
            u.m_chroma[k] = norm > 0.0 ? static_cast<float>( std::sqrt( pr.m_power[k] / norm ) ) : 0.0f;
        const double sure = std::clamp( ( pr.m_sure - SureFrom ) / SureSpan, 0.0, 1.0 );
        u.m_tune = static_cast<float>( pr.m_tune * sure );
        u.m_pitch = static_cast<float>( pr.m_pitch );
        u.m_pres = pSum > 0.0
                       ? std::clamp( static_cast<float>( 1.0 + std::log10( std::max( presSum / pSum, 1e-9 ) ) / 4.0 ),
                                     0.0f, 1.0f )
                       : 0.0f;
        const double centroid = pSum > 0.0 ? fSum / pSum : 100.0;
        u.m_bright = std::clamp( static_cast<float>( std::log2( std::max( centroid, 1.0 ) / 100.0 ) / std::log2( 100.0 ) ),
                                 0.0f, 1.0f );
        const int    nf = std::max( 1, flatHi - flatLo + 1 );
        const double flat = linSum > 0.0 ? std::exp( logSum / nf ) / ( linSum / nf ) : 1.0;
        // four decades of flatness: 1e-4 (a clean tone) 0, 1e-3 0.25, 1e-2 0.5, 0.1 0.75, white noise 1
        u.m_noise = std::clamp( static_cast<float>( 1.0 + std::log10( std::max( flat, 1e-9 ) ) / 4.0 ), 0.0f, 1.0f );
        u.m_onset = static_cast<float>( magSum > 0.0 ? fluxSum / magSum : 0.0 );
        u.m_gain = 1.0f;
        u.m_frame = static_cast<std::int32_t>( s );
        u.m_midi = pr.m_midi;
        u.m_clip = 0;
        u.m_flags = silent ? UNIT_SILENT : 0;
        units.push_back( u );
        unitDb.push_back( db );
    }
    // The flux relative to what is usual for this clip: noise always changes, a held tone never does; an onset is
    // more change than the clip's median.
    for ( size_t i = first; i < units.size(); ++i ) flux.push_back( units[i].m_onset );
    if ( !flux.empty() )
    {
        std::nth_element( flux.begin(), flux.begin() + static_cast<std::ptrdiff_t>( flux.size() / 2 ), flux.end() );
        const float median = flux[flux.size() / 2];
        for ( size_t i = first; i < units.size(); ++i )
            units[i].m_onset = std::clamp( ( units[i].m_onset - median ) / 0.4f, 0.0f, 1.0f );
    }
}

bool addClip( CorpusData &corpus, const float *L, const float *R, std::int64_t frames, double rate, int midi, bool loop,
              const std::string &name, int catalog, int category )
{
    Loaded             l;
    std::vector<float> mono;
    if ( frames < UnitWindow || !normalise( L, R, frames, rate, l.m_audio, mono ) ) return false;
    l.m_rate = rate;
    l.m_units.m_loudDb = rmsDb( mono.data(), frames );
    analyseUnits( mono.data(), frames, rate, loop, midi, l.m_units.m_units, l.m_units.m_unitDb );
    levelUnits( l.m_units );
    if ( l.m_units.m_units.empty() ) return false;
    l.m_ok = true;
    join( corpus, l, name, midi, loop, catalog, category );
    return true;
}

CorpusData loadCorpus( const std::vector<int> &clips, const std::string &library, const std::string &key,
                       CorpusProgress *progress, int threads, std::uint32_t seed, double clipSeconds )
{
    CorpusData corpus;
    corpus.m_key = key;
    const int           n = static_cast<int>( clips.size() );
    std::vector<Loaded> loaded = loadMany( n, threads, progress,
                                           [&]( int i )
                                           {
                                               return loadOne( library, clips[static_cast<size_t>( i )], seed, clipSeconds,
                                                               progress ? &progress->m_cancel : nullptr );
                                           } );
    if ( progress && progress->m_cancel.load() ) return corpus;   // nobody wants it any more
    size_t bytes = 0;
    for ( const Loaded &l : loaded ) bytes += l.m_audio.size();
    corpus.m_audio.reserve( bytes );
    for ( int i = 0; i < n; ++i )
    {
        Loaded &l = loaded[static_cast<size_t>( i )];
        if ( !l.m_ok )
        {
            ++corpus.m_failed;
            continue;
        }
        const CatalogClip &c = catalogClip( clips[static_cast<size_t>( i )] );
        std::string        name = std::filesystem::path( c.m_rel ).filename().string();
        if ( !l.m_whole ) name += placeOf( l );
        // an excerpt of a loop is no loop any more: its end does not meet its start
        join( corpus, l, name, c.m_midi, c.m_kind == 1 && l.m_whole, clips[static_cast<size_t>( i )], c.m_category );
    }
    return corpus;
}

CorpusData loadRecordings( const std::vector<std::string> &files, int excerpts, std::uint32_t seed, const std::string &key,
                           CorpusProgress *progress, int threads, double clipSeconds )
{
    CorpusData corpus;
    corpus.m_key = key;
    const std::atomic<bool> *cancel = progress ? &progress->m_cancel : nullptr;
    std::vector<std::string> order = files;
    Rng                      rng;
    rng.seed( 0x0E11C11Bull ^ ( static_cast<std::uint64_t>( seed ) * 0x9E3779B97F4A7C15ull ) );
    for ( size_t i = order.size(); i > 1; --i ) std::swap( order[i - 1], order[rng.next() % i] );
    /** @brief A file whose head could be read, cut into places an excerpt can lie at. */
    struct Source
    {
        std::string   m_file;     ///< the file
        RecordingInfo m_info;     ///< what it holds
        int           m_places;   ///< excerpts it has room for side by side, one at least
        int           m_first;    ///< the first place taken ...
        int           m_step;     ///< ... and how far on the next lies (no common divisor with m_places)
        double        m_slack;    ///< where in the room left over they begin, 0 .. 1
    };
    std::vector<Source> sources;
    if ( progress )
    {
        progress->m_done.store( 0 );
        progress->m_total.store( std::min( excerpts, static_cast<int>( order.size() ) ) );
    }
    for ( const std::string &file : order )
    {
        if ( static_cast<int>( sources.size() ) >= excerpts ) break;
        if ( cancel != nullptr && cancel->load() ) return corpus;
        RecordingInfo info;
        if ( !recordingInfo( file, info ) )
        {
            ++corpus.m_failed;
            continue;
        }
        const int places = static_cast<int>( std::clamp( static_cast<double>( info.m_frames ) / info.m_rate / clipSeconds, 1.0, 1.0e6 ) );
        int       step = std::max( 1, static_cast<int>( std::lround( 0.618 * places ) ) );
        while ( std::gcd( step, places ) != 1 ) ++step;
        sources.push_back( { file, info, places, static_cast<int>( rng.next() % static_cast<std::uint64_t>( places ) ), step,
                             static_cast<double>( rng.uniform() ) } );
    }
    std::vector<Excerpt> list;
    for ( int round = 0;; ++round )
    {
        bool any = false;
        for ( const Source &s : sources )
        {
            if ( round >= s.m_places || static_cast<int>( list.size() ) >= excerpts ) continue;
            any = true;
            const auto         len = static_cast<std::int64_t>( clipSeconds * s.m_info.m_rate );
            const std::int64_t place = ( s.m_first + static_cast<std::int64_t>( round ) * s.m_step ) % s.m_places;
            const std::int64_t spare = std::max<std::int64_t>( 0, s.m_info.m_frames - len * s.m_places );
            const std::int64_t from =
                s.m_info.m_frames <= len ? 0 : place * len + static_cast<std::int64_t>( s.m_slack * static_cast<double>( spare ) );
            list.push_back( { s.m_file, s.m_info.m_rate, from, std::min( len, s.m_info.m_frames - from ) } );
        }
        if ( !any ) break;
    }
    std::vector<Loaded> loaded =
        loadMany( static_cast<int>( list.size() ), threads, progress,
                  [&]( int i ) { return loadExcerpt( list[static_cast<size_t>( i )], cancel ); } );
    if ( cancel != nullptr && cancel->load() ) return corpus;
    for ( size_t i = 0; i < loaded.size(); ++i )
    {
        if ( !loaded[i].m_ok )
        {
            ++corpus.m_failed;
            continue;
        }
        const std::string &file = list[i].m_file;
        join( corpus, loaded[i], file.substr( file.find_last_of( '/' ) + 1 ) + placeOf( loaded[i] ), OwnNote, false, -1, -1 );
    }
    return corpus;
}

}   // namespace granular
