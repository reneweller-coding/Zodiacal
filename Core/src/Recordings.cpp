/**
 * @file Recordings.cpp
 * @brief The player's own recordings as files (Recordings.h): the folders, the heads of WAV and AIFF, FLAC, a stretch.
 * @author Rene Weller
 */
#include "granular/Recordings.h"

#include "granular/Constants.h"

#include "dr_flac.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>

namespace granular
{
namespace
{
namespace fs = std::filesystem;

/** @brief How a file's samples are written. */
enum class SampleE
{
    UNSIGNED8,   ///< a WAV of 8 bits
    INTEGER,     ///< whole numbers of 8 .. 32 bits, left-justified in their bytes
    FLOATING     ///< 32 or 64 bits
};
/** @var SampleE::UNSIGNED8
 *  @brief A WAV of 8 bits. */
/** @var SampleE::INTEGER
 *  @brief Whole numbers of 8 .. 32 bits, left-justified in their bytes. */
/** @var SampleE::FLOATING
 *  @brief 32 or 64 bits. */

/** @brief Where an uncompressed file's samples lie and how they are written. */
struct PcmLayout
{
    RecordingInfo m_info;                       ///< what it holds
    std::int64_t  m_data = 0;                   ///< the first sample's byte
    int           m_bytes = 0;                  ///< bytes a sample
    SampleE       m_kind = SampleE::INTEGER;    ///< how they are written
    bool          m_big = false;                ///< the highest byte first (AIFF)
};

/**
 * @brief A UTF-8 path as the file system takes it.
 * @param[in] s  the path
 * @return it
 */
fs::path pathOf( const std::string &s )
{
    try
    {
        return fs::path( std::u8string( s.begin(), s.end() ) );
    }
    catch ( const std::exception & )
    {
        return {};   // no UTF-8: a path to nowhere
    }
}

/**
 * @brief A path as UTF-8.
 * @param[in] p  the path
 * @return it, with forward slashes; empty for a name that is no text
 */
std::string textOf( const fs::path &p )
{
    try
    {
        const std::u8string u = p.generic_u8string();
        return std::string( u.begin(), u.end() );
    }
    catch ( const std::exception & )
    {
        return {};
    }
}

/**
 * @brief A path's extension in small letters.
 * @param[in] p  the path
 * @return ".wav"
 */
std::string extensionOf( const fs::path &p )
{
    std::string e = textOf( p.extension() );
    for ( char &c : e ) c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    return e;
}

/**
 * @brief Whether a file's name says it is one this reads.
 * @param[in] p  the file
 * @return true for WAV, AIFF and FLAC
 */
bool soundName( const fs::path &p )
{
    const std::string e = extensionOf( p );
    if ( e != ".wav" && e != ".wave" && e != ".flac" && e != ".aif" && e != ".aiff" && e != ".aifc" ) return false;
    return textOf( p.filename() ).rfind( "._", 0 ) != 0;   // a Mac's notes on a file, not the file
}

/**
 * @brief A whole number from a file's bytes.
 * @param[in] b      the bytes
 * @param[in] n      how many, 1 .. 8
 * @param[in] big    the highest first
 * @return it, unsigned
 */
std::uint64_t whole( const unsigned char *b, int n, bool big )
{
    std::uint64_t v = 0;
    for ( int i = 0; i < n; ++i ) v = ( v << 8 ) | b[big ? i : n - 1 - i];
    return v;
}

/**
 * @brief The 80-bit number AIFF writes its rate as.
 * @param[in] b  its ten bytes
 * @return it
 */
double extended( const unsigned char *b )
{
    const int exponent = ( ( b[0] & 0x7F ) << 8 | b[1] ) - 16383 - 63;
    return std::ldexp( static_cast<double>( whole( b + 2, 8, true ) ), exponent );
}

/**
 * @brief Reads the head of a WAV or an AIFF.
 * @param[in,out] in   the file, opened
 * @param[in]     size its length, bytes
 * @param[out]    out  receives the layout
 * @return false when it is neither, broken, or compressed
 */
bool readHead( std::ifstream &in, std::int64_t size, PcmLayout &out )
{
    unsigned char h[64];
    if ( !in.read( reinterpret_cast<char *>( h ), 12 ) ) return false;
    const bool wide = std::memcmp( h, "RF64", 4 ) == 0 || std::memcmp( h, "BW64", 4 ) == 0;   // over 4 GB
    const bool wav = ( wide || std::memcmp( h, "RIFF", 4 ) == 0 ) && std::memcmp( h + 8, "WAVE", 4 ) == 0;
    const bool aifc = std::memcmp( h, "FORM", 4 ) == 0 && std::memcmp( h + 8, "AIFC", 4 ) == 0;
    const bool aiff = aifc || ( std::memcmp( h, "FORM", 4 ) == 0 && std::memcmp( h + 8, "AIFF", 4 ) == 0 );
    if ( !wav && !aiff ) return false;
    std::int64_t dataLen = 0, wideLen = 0;
    int          bits = 0;
    bool         known = false;
    out.m_big = aiff;
    for ( std::int64_t at = 12; at + 8 <= size && !( known && out.m_data > 0 ); )
    {
        in.clear();
        in.seekg( at );
        if ( !in.read( reinterpret_cast<char *>( h ), 8 ) ) break;
        const std::int64_t len = static_cast<std::int64_t>( whole( h + 4, 4, aiff ) );
        const auto         named = [&h]( const char *id ) { return std::memcmp( h, id, 4 ) == 0; };
        const bool         isData = named( wav ? "data" : "SSND" ), isHead = named( wav ? "fmt " : "COMM" );
        if ( named( "ds64" ) && wav && len >= 24 && in.read( reinterpret_cast<char *>( h ), 24 ) )
            wideLen = static_cast<std::int64_t>( whole( h + 8, 8, false ) );
        else if ( isHead )
        {
            const int want = static_cast<int>( std::min<std::int64_t>( len, 40 ) );
            if ( want < ( wav ? 16 : 18 ) || !in.read( reinterpret_cast<char *>( h ), want ) ) return false;
            if ( wav )
            {
                int tag = static_cast<int>( whole( h, 2, false ) );
                if ( tag == 0xFFFE && want >= 26 ) tag = static_cast<int>( whole( h + 24, 2, false ) );
                out.m_info.m_channels = static_cast<int>( whole( h + 2, 2, false ) );
                out.m_info.m_rate = static_cast<double>( whole( h + 4, 4, false ) );
                bits = static_cast<int>( whole( h + 14, 2, false ) );
                if ( tag != 1 && tag != 3 ) return false;   // compressed
                out.m_kind = tag == 3 ? SampleE::FLOATING : bits <= 8 ? SampleE::UNSIGNED8 : SampleE::INTEGER;
            }
            else
            {
                out.m_info.m_channels = static_cast<int>( whole( h, 2, true ) );
                bits = static_cast<int>( whole( h + 6, 2, true ) );
                out.m_info.m_rate = extended( h + 8 );
                if ( aifc && want >= 22 )
                {
                    const auto coded = [&h]( const char *id ) { return std::memcmp( h + 18, id, 4 ) == 0; };
                    if ( coded( "sowt" ) )
                        out.m_big = false;
                    else if ( coded( "fl32" ) || coded( "FL32" ) || coded( "fl64" ) || coded( "FL64" ) )
                        out.m_kind = SampleE::FLOATING;
                    else if ( !coded( "NONE" ) && !coded( "twos" ) )
                        return false;   // compressed
                }
            }
            known = true;
        }
        else if ( isData )
        {
            std::int64_t skip = 0;
            if ( aiff )
            {
                if ( !in.read( reinterpret_cast<char *>( h ), 8 ) ) return false;
                skip = 8 + static_cast<std::int64_t>( whole( h, 4, true ) );
            }
            out.m_data = at + 8 + skip;
            // a recorder that was cut off left no length, or one past the end: what is there counts
            const std::int64_t rest = size - out.m_data;
            const bool         inWide = wide && wideLen > 0;
            const std::int64_t told = inWide ? wideLen : len - skip;
            dataLen = told > 0 && ( inWide || len != 0xFFFFFFFFll ) ? std::min( told, rest ) : rest;
            if ( rest <= 0 ) return false;
            if ( inWide )
            {
                at += 8 + skip + wideLen + ( wideLen & 1 );
                continue;
            }
        }
        at += 8 + len + ( len & 1 );
    }
    out.m_bytes = ( bits + 7 ) / 8;
    const bool sized = out.m_kind == SampleE::FLOATING ? out.m_bytes == 4 || out.m_bytes == 8
                                                       : out.m_bytes >= 1 && out.m_bytes <= 4;
    if ( !known || out.m_data <= 0 || !sized || out.m_info.m_channels < 1 || out.m_info.m_channels > 256 ||
         !( out.m_info.m_rate >= 4000.0 && out.m_info.m_rate <= 1.0e6 ) )
        return false;
    out.m_info.m_frames = dataLen / ( static_cast<std::int64_t>( out.m_bytes ) * out.m_info.m_channels );
    return out.m_info.m_frames > 0;
}

/**
 * @brief One sample of an uncompressed file.
 * @param[in] b  its bytes
 * @param[in] p  how the file writes them
 * @return -1 .. 1 (a float as it stands, 0 for one that is no number)
 */
float sampleOf( const unsigned char *b, const PcmLayout &p )
{
    if ( p.m_kind == SampleE::UNSIGNED8 ) return ( static_cast<float>( b[0] ) - 128.0f ) / 128.0f;
    const std::uint64_t v = whole( b, p.m_bytes, p.m_big );
    if ( p.m_kind == SampleE::INTEGER )
        return static_cast<float>( static_cast<std::int32_t>( static_cast<std::uint32_t>( v ) << ( 32 - 8 * p.m_bytes ) ) ) /
               2147483648.0f;
    double x = 0.0;
    if ( p.m_bytes == 4 )
    {
        const auto word = static_cast<std::uint32_t>( v );
        float      f = 0.0f;
        std::memcpy( &f, &word, 4 );
        x = f;
    }
    else
        std::memcpy( &x, &v, 8 );
    return std::isfinite( x ) ? static_cast<float>( std::clamp( x, -1.0e6, 1.0e6 ) ) : 0.0f;
}

/**
 * @brief Takes a signal down to a lower rate: a Blackman-windowed sinc, then every m-th sample.
 * @param[in,out] x  the signal
 * @param[in]     m  by how much, 2 and up
 */
void takeDown( std::vector<float> &x, int m )
{
    const int          half = 24 * m;   // the transition ends at the new half rate
    std::vector<float> h( static_cast<size_t>( 2 * half + 1 ) );
    const double       cut = 0.45 / m;   // cycles a sample
    double             sum = 0.0;
    for ( int i = -half; i <= half; ++i )
    {
        const double w = 0.42 + 0.5 * std::cos( PiD * i / ( half + 1 ) ) + 0.08 * std::cos( TwoPiD * i / ( half + 1 ) );
        const double s = i == 0 ? 2.0 * cut : std::sin( TwoPiD * cut * i ) / ( PiD * i );
        h[static_cast<size_t>( i + half )] = static_cast<float>( s * w );
        sum += s * w;
    }
    for ( float &v : h ) v = static_cast<float>( v / sum );
    const std::int64_t n = static_cast<std::int64_t>( x.size() );
    std::vector<float> y( static_cast<size_t>( n / m ) );
    for ( std::int64_t k = 0; k < n / m; ++k )
    {
        const std::int64_t at = k * m, lo = std::max<std::int64_t>( -half, -at ),
                           hi = std::min<std::int64_t>( half, n - 1 - at );
        float              s = 0.0f;
        for ( std::int64_t i = lo; i <= hi; ++i )
            s += h[static_cast<size_t>( i + half )] * x[static_cast<size_t>( at + i )];
        y[static_cast<size_t>( k )] = s;
    }
    x.swap( y );
}
}   // namespace

std::vector<std::string> recordingFiles( const std::vector<std::string> &paths, const std::atomic<bool> *cancel )
{
    std::vector<std::string> out;
    int                      seen = 0;
    const auto               goOn = [&] { return seen < RecordingFilesMost && !( cancel != nullptr && cancel->load() ); };
    for ( const std::string &s : paths )
    {
        const fs::path  p = pathOf( s );
        std::error_code ec;
        if ( fs::is_regular_file( p, ec ) )
        {
            if ( soundName( p ) ) out.push_back( textOf( p ) );
            continue;
        }
        if ( !fs::is_directory( p, ec ) ) continue;
        fs::recursive_directory_iterator it( p, fs::directory_options::skip_permission_denied, ec );
        for ( const fs::recursive_directory_iterator end; !ec && it != end && goOn(); it.increment( ec ), ++seen )
        {
            std::error_code one;
            if ( it.depth() >= RecordingDepth ) it.disable_recursion_pending();
            if ( soundName( it->path() ) && it->is_regular_file( one ) ) out.push_back( textOf( it->path() ) );
        }
    }
    std::sort( out.begin(), out.end() );
    out.erase( std::unique( out.begin(), out.end() ), out.end() );
    return out;
}

std::string recordingsMissing( const std::vector<std::string> &paths )
{
    if ( paths.empty() ) return "no folder was chosen";
    fs::path p = pathOf( paths.front() );
    if ( !p.has_filename() ) p = p.parent_path();   // "D:/Field/"
    std::error_code   ec;
    const std::string name = "\"" + textOf( p.has_filename() ? p.filename() : p ) + "\"";
    return fs::exists( p, ec ) ? "no sound file in " + name : name + " is not there";
}

bool recordingInfo( const std::string &file, RecordingInfo &out )
{
    out = {};
    const fs::path p = pathOf( file );
    if ( extensionOf( p ) == ".flac" )
    {
        drflac *f = drflac_open_file_w( p.c_str(), nullptr );
        if ( f == nullptr ) return false;
        out = { static_cast<int>( f->channels ), static_cast<double>( f->sampleRate ),
                static_cast<std::int64_t>( f->totalPCMFrameCount ) };
        drflac_close( f );
        return out.m_channels > 0 && out.m_rate >= 4000.0 && out.m_frames > 0;
    }
    std::error_code ec;
    const auto      size = static_cast<std::int64_t>( fs::file_size( p, ec ) );
    std::ifstream   in( p, std::ios::binary );
    PcmLayout       l;
    if ( ec || !in || !readHead( in, size, l ) ) return false;
    out = l.m_info;
    return true;
}

bool readRecording( const std::string &file, std::int64_t from, std::int64_t frames, std::vector<float> &L,
                    std::vector<float> &R, double &rate )
{
    L.clear();
    R.clear();
    if ( from < 0 || frames <= 0 ) return false;
    const fs::path p = pathOf( file );
    int            channels = 0;
    if ( extensionOf( p ) == ".flac" )
    {
        drflac *f = drflac_open_file_w( p.c_str(), nullptr );
        if ( f == nullptr ) return false;
        channels = static_cast<int>( f->channels );
        rate = f->sampleRate;
        std::vector<float> pcm;
        std::int64_t       got = 0;
        if ( channels > 0 && ( from == 0 || drflac_seek_to_pcm_frame( f, static_cast<drflac_uint64>( from ) ) ) )
        {
            if ( f->totalPCMFrameCount > 0 )
                frames = std::min( frames, static_cast<std::int64_t>( f->totalPCMFrameCount ) - from );
            pcm.resize( static_cast<size_t>( std::max<std::int64_t>( frames, 0 ) * channels ) );
            got = static_cast<std::int64_t>(
                drflac_read_pcm_frames_f32( f, static_cast<drflac_uint64>( std::max<std::int64_t>( frames, 0 ) ), pcm.data() ) );
        }
        drflac_close( f );
        for ( std::int64_t i = 0; i < got; ++i )
        {
            L.push_back( pcm[static_cast<size_t>( i * channels )] );
            R.push_back( pcm[static_cast<size_t>( i * channels + ( channels > 1 ? 1 : 0 ) )] );
        }
    }
    else
    {
        std::error_code ec;
        const auto      size = static_cast<std::int64_t>( fs::file_size( p, ec ) );
        std::ifstream   in( p, std::ios::binary );
        PcmLayout       l;
        if ( ec || !in || !readHead( in, size, l ) || from >= l.m_info.m_frames ) return false;
        channels = l.m_info.m_channels;
        rate = l.m_info.m_rate;
        frames = std::min( frames, l.m_info.m_frames - from );
        const std::int64_t         stride = static_cast<std::int64_t>( l.m_bytes ) * channels;
        std::vector<unsigned char> raw( static_cast<size_t>( frames * stride ) );
        in.clear();
        in.seekg( l.m_data + from * stride );
        in.read( reinterpret_cast<char *>( raw.data() ), static_cast<std::streamsize>( raw.size() ) );
        const std::int64_t got = static_cast<std::int64_t>( in.gcount() ) / stride;
        L.reserve( static_cast<size_t>( got ) );
        R.reserve( static_cast<size_t>( got ) );
        for ( std::int64_t i = 0; i < got; ++i )
        {
            const unsigned char *b = raw.data() + i * stride;
            L.push_back( sampleOf( b, l ) );
            R.push_back( channels > 1 ? sampleOf( b + l.m_bytes, l ) : L.back() );
        }
    }
    if ( L.empty() ) return false;
    if ( const int m = static_cast<int>( std::ceil( rate / RecordingRateMost ) ); m > 1 )
    {
        takeDown( L, m );
        takeDown( R, m );
        rate /= m;
    }
    return !L.empty();
}

}   // namespace granular
