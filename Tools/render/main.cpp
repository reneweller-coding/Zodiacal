/**
 * @file main.cpp
 * @brief zodi_render: the instrument offline -- a preset with its conductor, or a chord, into a 24-bit WAV; its
 *        loudness; the whole bank's levels for make_presets.py.
 *
 *     zodi_render --preset "Cloud Bowl" --seconds 90 --out cloud.wav --measure
 *     zodi_render --preset 12 --set density=2000 --set length=0.04 --out dust.wav
 *     zodi_render --notes 50,57,62 --seconds 30 --out chord.wav
 *     zodi_render --preset 3 --mod "lfo1>bright:0.3;random>density:-0.4"   (the preset's own matrix otherwise)
 *     zodi_render --measure-bank work/levels.json [--from 0 --to 255] [--warmup 20 --seconds 45] [--jobs 8]
 *         every preset as played, the ceiling off (a limited peak would read quieter than the level scales):
 *         name -> [loudest 3 s LUFS, centroid log2 Hz, moving, share under 141 Hz, under 56 Hz] (resumable);
 *         --jobs: that many engines at once in this process (21.11.2026: engines in processes of their own take
 *         the card by turns, and four of them render no more than one does with three idle cores beside it)
 *     zodi_render --preset 0 --trace         the voices sounding, the level and the floor's levels every 3 s
 *     zodi_render --preset 0 --trace-every 0.5   the same every half second
 *     zodi_render --preset 0 --arrive 0      the conductors' arrival repairs (Engine::setArriveMask; 0 none, 15 all four)
 *     zodi_render --preset 0 --cast auto     the cast (27.11.2026): guests by the preset map's rule (its 3rd, 8th and
 *         16th nearest); --cast "Name;Name;Name" by hand; --cast off (the default) none; --cast-only 2 every
 *         conductor's note on guest 2 (0 home), for the level check; --trace then shows each voice's sound
 *     zodi_render --preset 0 --strands       what the strands held over their lives (25.12.2026): power on foreign
 *         notes, the level's fall, strikes, the clip's end; --strand-log file.csv writes one line a strand.
 *         ZODIACAL_PATH=0 in the environment chooses them as until 1.0.1; --path-dice W: what chance counts among
 *         the stretches (Engine::setPathDice)
 *     zodi_render --preset 0 --recordings "D:/Field"   your own recordings in place of the palette (repeatable)
 *     zodi_render --journey "Glass & Ice - Night" --out night.wav   a journey as the instrument plays it
 *         (25.12.2026, JourneyWalk.h): a built-in one by its name or number, or a .journey file; --seed fixes its dwells, --passes N
 *         plays it N times over, --seconds renders only its beginning, --cast off plays it without guests,
 *         --never "Name;Name" passes those presets by, --recordings plays yours in every step. A step whose recordings
 *         are not here is named. Zodiacal Journeys (Tools/renderapp) writes FLAC and MP3 too.
 *     zodi_render --list | --library | --list-journeys
 *     zodi_render --dump-params   every parameter as JSON, its sentence with it (Tools/manual/make_manual.py)
 * @author Rene Weller
 */
#include "granular/Cast.h"
#include "granular/Catalog.h"
#include "granular/Engine.h"
#include "granular/Help.h"
#include "granular/JourneyWalk.h"
#include "granular/Loudness.h"
#include "granular/Presets.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace granular;

namespace
{
/** @brief A 24-bit stereo WAV written as it is rendered: a journey lasts hours. */
class WavFile
{
public:
    /** @brief What a WAV's 32-bit sizes can hold, frames (about four hours at 48 kHz). */
    static constexpr std::uint64_t MaxFrames = ( 0xFFFFFFFFull - 36 ) / 6;
    /**
     * @brief Opens the file.
     * @param[in] path  the file
     * @param[in] rate  sample rate
     */
    WavFile( const std::string &path, int rate ) : m_out( path, std::ios::binary ), m_rate( rate ) { header(); }
    /**
     * @brief Writes more of it.
     * @param[in] L  left
     * @param[in] R  right
     * @param[in] n  samples
     */
    void add( const float *L, const float *R, size_t n )
    {
        m_bytes.resize( n * 6 );
        for ( size_t i = 0; i < n; ++i )
            for ( size_t c = 0; c < 2; ++c )
            {
                const float    x = std::max( -1.0f, std::min( 1.0f, c == 0 ? L[i] : R[i] ) );
                const int32_t  v = static_cast<int32_t>( std::lrint( x * 8388607.0f ) );
                unsigned char *p = &m_bytes[( i * 2 + c ) * 3];
                p[0] = static_cast<unsigned char>( v & 0xFF );
                p[1] = static_cast<unsigned char>( ( v >> 8 ) & 0xFF );
                p[2] = static_cast<unsigned char>( ( v >> 16 ) & 0xFF );
            }
        m_out.write( reinterpret_cast<const char *>( m_bytes.data() ), static_cast<std::streamsize>( m_bytes.size() ) );
        m_frames += n;
    }
    /**
     * @brief Writes the sizes into the header.
     * @return true when all of it was written
     */
    bool close()
    {
        m_out.seekp( 0 );
        header();
        m_out.close();
        return !m_out.fail();
    }

private:
    /** @brief The 44 bytes before the samples, for the frames written so far. */
    void header()
    {
        const auto data = static_cast<std::uint32_t>( m_frames * 6 );
        auto       u32 = [this]( std::uint32_t v ) { m_out.write( reinterpret_cast<const char *>( &v ), 4 ); };
        auto       u16 = [this]( std::uint16_t v ) { m_out.write( reinterpret_cast<const char *>( &v ), 2 ); };
        m_out.write( "RIFF", 4 );
        u32( 36 + data );
        m_out.write( "WAVEfmt ", 8 );
        u32( 16 );
        u16( 1 );
        u16( 2 );
        u32( static_cast<std::uint32_t>( m_rate ) );
        u32( static_cast<std::uint32_t>( m_rate ) * 6 );
        u16( 6 );
        u16( 24 );
        m_out.write( "data", 4 );
        u32( data );
    }
    std::ofstream              m_out;          ///< the file
    int                        m_rate;         ///< its sample rate
    std::uint64_t              m_frames = 0;   ///< frames written
    std::vector<unsigned char> m_bytes;        ///< the samples as bytes
};

/**
 * @brief Writes a 24-bit stereo WAV.
 * @param[in] path  the file
 * @param[in] L     left
 * @param[in] R     right
 * @param[in] rate  sample rate
 * @return true when written
 */
bool writeWav( const std::string &path, const std::vector<float> &L, const std::vector<float> &R, int rate )
{
    WavFile w( path, rate );
    w.add( L.data(), R.data(), L.size() );
    return w.close();
}

/** @brief What a stretch sounds like, for the preset map (make_map.py). */
struct Descriptors
{
    double m_bright = 0.0;   ///< the spectral centroid, log2 Hz, weighted by the frames' power
    double m_moving = 0.0;   ///< how much the spectrum changes over a quarter of a second, a second and three, a share
    double m_low = 0.0;      ///< the share of the power under 141 Hz (the bass and the sub)
    double m_sub = 0.0;      ///< and under 56 Hz
};

/**
 * @brief An in-place radix-2 FFT.
 * @param[in,out] x  the samples, a power of two of them; receives the spectrum
 */
void fft( std::vector<std::complex<double>> &x )
{
    const size_t n = x.size();
    for ( size_t i = 1, j = 0; i < n; ++i )
    {
        size_t bit = n >> 1;
        for ( ; j & bit; bit >>= 1 ) j ^= bit;
        j ^= bit;
        if ( i < j ) std::swap( x[i], x[j] );
    }
    for ( size_t len = 2; len <= n; len <<= 1 )
    {
        const double               a = -TwoPiD / static_cast<double>( len );
        const std::complex<double> w( std::cos( a ), std::sin( a ) );
        for ( size_t i = 0; i < n; i += len )
        {
            std::complex<double> u( 1.0, 0.0 );
            for ( size_t k = 0; k < len / 2; ++k )
            {
                const std::complex<double> t = u * x[i + k + len / 2];
                x[i + k + len / 2] = x[i + k] - t;
                x[i + k] += t;
                u *= w;
            }
        }
    }
}

/**
 * @brief Describes a stretch for the map: frames of 4096 samples every 2048 (Hann) of both channels, their power summed
 *        (not the mono sum: the bass is mono and the highs are wide, so a sum of the two would weigh the bass double --
 *        the first night's measure, 12.11.2026, read Cloud Bowl's share under 141 Hz as 78 % against 51 %), their
 *        centroid, and the change of
 *        24 log bands (50 Hz .. 16 kHz) between frames a quarter of a second, a second and three seconds apart, as a
 *        share of the two frames' sum (Empyrean's measure, 13.10.2026: the stillest presets differ by little in it, and
 *        that little is heard; make_map.py takes its log).
 * @param[in] L     left
 * @param[in] R     right
 * @param[in] rate  the sample rate
 * @return the descriptors
 */
Descriptors describe( const std::vector<float> &L, const std::vector<float> &R, double rate )
{
    constexpr int N = 4096, Hop = 2048, Bands = 24;
    Descriptors   d;
    if ( L.size() < static_cast<size_t>( N ) ) return d;
    std::vector<std::complex<double>>      buf( N ), bufR( N );
    std::vector<std::array<double, Bands>> frames;
    double                                 cw = 0.0, cs = 0.0, all = 0.0, low = 0.0, sub = 0.0;
    const double                           binHz = rate / N;
    for ( size_t at = 0; at + N <= L.size(); at += Hop )
    {
        for ( int i = 0; i < N; ++i )
        {
            const double w = 0.5 - 0.5 * std::cos( TwoPiD * i / N );
            buf[static_cast<size_t>( i )] = { w * L[at + i], 0.0 };
            bufR[static_cast<size_t>( i )] = { w * R[at + i], 0.0 };
        }
        fft( buf );
        fft( bufR );
        std::array<double, Bands> b{};
        double                    p = 0.0, pf = 0.0;
        for ( int k = 1; k < N / 2; ++k )
        {
            const double f = k * binHz,
                         e = std::norm( buf[static_cast<size_t>( k )] ) + std::norm( bufR[static_cast<size_t>( k )] );
            all += e;
            if ( f < 141.0 ) low += e;
            if ( f < 56.0 ) sub += e;
            if ( f < 30.0 || f > 20000.0 ) continue;
            p += e;
            pf += e * f;
            if ( f >= 50.0 && f < 16000.0 )
            {
                const int band =
                    std::min( Bands - 1, static_cast<int>( std::log( f / 50.0 ) / std::log( 320.0 ) * Bands ) );
                b[static_cast<size_t>( band )] += e;
            }
        }
        if ( p > 1e-12 )
        {
            cw += p;
            cs += p * std::log2( pf / p );
        }
        frames.push_back( b );
    }
    d.m_bright = cw > 0.0 ? cs / cw : 0.0;
    d.m_low = all > 0.0 ? low / all : 0.0;
    d.m_sub = all > 0.0 ? sub / all : 0.0;
    const double hopSeconds = Hop / rate;
    double       sum = 0.0;
    int          used = 0;
    for ( double lagSeconds : { 0.25, 1.0, 3.0 } )
    {
        const size_t lag = std::max<size_t>( 1, static_cast<size_t>( std::lround( lagSeconds / hopSeconds ) ) );
        double       s = 0.0;
        int          n = 0;
        for ( size_t t = lag; t < frames.size(); ++t )
        {
            double diff = 0.0, both = 0.0;
            for ( int k = 0; k < Bands; ++k )
            {
                const double a = std::sqrt( frames[t][static_cast<size_t>( k )] ),
                             c = std::sqrt( frames[t - lag][static_cast<size_t>( k )] );
                diff += std::fabs( a - c );
                both += a + c;
            }
            if ( both > 1e-9 )
            {
                s += diff / both;
                ++n;
            }
        }
        if ( n > 0 )
        {
            sum += s / n;
            ++used;
        }
    }
    d.m_moving = used > 0 ? sum / used : 0.0;
    return d;
}

/** @brief What the command line asked for. */
struct Options
{
    std::string                                      m_preset;            ///< index or name, empty: the defaults
    std::vector<std::pair<std::string, std::string>> m_sets;              ///< --set key=value
    double                                           m_seconds = 60.0;    ///< seconds written
    double                                           m_warmup = 0.0;      ///< seconds rendered first and dropped
    std::string                                      m_out;               ///< the WAV, empty: none
    std::vector<int>                                 m_notes;             ///< --notes: a chord held, the conductor off
    std::uint64_t                                    m_seed = 0x5EEDu;    ///< the dice
    std::string                                      m_mod;               ///< --mod: the matrix (else the preset's)
    bool                                             m_haveMod = false;   ///< --mod was given
    bool                                             m_measure = false;   ///< print the loudness
    std::string                                      m_bank;              ///< --measure-bank: the JSON written
    int                                              m_from = 0;          ///< the bank's first preset
    int                                              m_to = 1 << 30;      ///< and its last
    int                                              m_jobs = 1;          ///< --jobs: the bank's engines at once
    bool                                             m_ceiling = true;    ///< the limiter on (--no-ceiling)
    bool                                             m_pedal = true;      ///< --old-ground switches it off: Engine::setGroundPedal()
    int                                              m_pieces = -1;       ///< --pieces deep|mystic|dark|light|auto: Engine::setPieces()
    int                                              m_figure = 0;        ///< --figure N: only this one
    bool                                             m_trace = false;     ///< --trace: voices and level every 3 s
    double                                           m_traceEvery = 3.0;   ///< --trace-every s: its step
    int                                              m_arrive = -1;   ///< --arrive: the arrival repairs, -1 the default
    std::string                                      m_cast = "off";   ///< --cast: auto, off or names by ";"
    int                                              m_castOnly = -1;  ///< --cast-only: every conductor's note on it
    int                                              m_home = -1;      ///< the preset's index (for --cast auto)
    bool                                             m_strands = false;   ///< --strands: what the strands held
    std::string                                      m_strandLog;         ///< --strand-log: one line a strand
    double                                           m_pathDice = -1.0;   ///< --path-dice: below 0 the instrument's
    std::vector<std::string>                         m_recordings;        ///< --recordings: files or folders
    std::string                                      m_journey;           ///< --journey: its name, number or file
    int                                              m_passes = 1;        ///< --passes: how many times the journey is played
    std::string                                      m_never;             ///< --never: presets passed by, by ";"
    bool                                             m_haveSeconds = false;   ///< --seconds was given
};

/**
 * @brief The names in a list parted by semicolons.
 * @param[in] text  the list
 * @return them
 */
std::vector<std::string> names( const std::string &text )
{
    std::vector<std::string> out;
    std::stringstream        ss( text );
    for ( std::string n; std::getline( ss, n, ';' ); )
        if ( !n.empty() ) out.push_back( n );
    return out;
}

/**
 * @brief The guests --cast names.
 * @param[in] o  the options
 * @return the guests (none for off)
 */
std::vector<CastGuest> castFor( const Options &o )
{
    int idx[MaxGuests], n = 0;
    if ( o.m_cast == "auto" )
        n = mapCastPool( o.m_home, idx );
    else if ( o.m_cast != "off" && !o.m_cast.empty() )
    {
        for ( const std::string &name : names( o.m_cast ) )
        {
            if ( n >= MaxGuests ) break;
            const int i = findPreset( name );
            if ( i >= 0 )
                idx[n++] = i;
            else
                std::fprintf( stderr, "no preset \"%s\" for the cast\n", name.c_str() );
        }
    }
    return castGuests( o.m_home, idx, n );
}

/** @brief What a strand held over its life (strandHeld). */
struct StrandHeld
{
    double m_foreign = 0.0;   ///< the share of its power on notes the template does not have
    double m_rub = 0.0;       ///< ... a semitone from one it has
    double m_fall = 0.0;      ///< its power against a strand that held its first level, dB
    double m_end = 0.0;       ///< the share of its window past its clip's end
    double m_strike = 0.0;    ///< the hardest strike on its way, 0 .. 1
    double m_level = 0.0;     ///< its power, dB
};

/**
 * @brief Follows a strand along the clip it read, 64 places weighed by its window and its level.
 * @param[in] c     the corpus
 * @param[in] s     the strand
 * @param[out] out  receives what it held
 * @return false for one that chose nothing
 */
bool strandHeld( const CorpusData &c, const StrandChoice &s, StrandHeld &out )
{
    constexpr int Places = 64;
    if ( s.m_unit < 0 || s.m_unit >= static_cast<int>( c.m_units.size() ) ) return false;
    const CorpusUnit &first = c.m_units[static_cast<size_t>( s.m_unit )];
    const CorpusClip &clip = c.m_clips[static_cast<size_t>( first.m_clip )];
    const int         moved = static_cast<int>( std::lround( s.m_semis + 0.01f * ( first.m_tune - s.m_cents ) ) );
    const int         turn = ( moved % 12 + 12 ) % 12;
    const double      perUnit = clip.m_rate / UnitHop;
    double            power = 0.0, foreign = 0.0, rub = 0.0, window = 0.0, past = 0.0, held = 0.0;
    const auto        level = [&]( size_t i )
    { return c.m_unitDb[i] + 20.0 * std::log10( std::min( c.m_units[i].m_gain, first.m_gain ) + 1e-9 ); };
    const double level0 = level( static_cast<size_t>( s.m_unit ) );
    for ( int k = 0; k < Places; ++k )
    {
        const double x = ( k + 0.5 ) / Places, w = std::pow( std::sin( PiD * ( s.m_begin + ( 1.0 - s.m_begin ) * x ) ), 2.0 );
        const double at = s.m_unit - clip.m_firstUnit + ( s.m_from + s.m_way * x ) * perUnit;
        int          i = static_cast<int>( std::floor( at + 0.5 ) );
        if ( clip.m_loop )
            i = ( i % clip.m_units + clip.m_units ) % clip.m_units;
        else
        {
            if ( at < 0.0 || at > clip.m_units - 1 ) past += w;
            i = std::clamp( i, 0, clip.m_units - 1 );
        }
        const size_t      u = static_cast<size_t>( clip.m_firstUnit + i );
        const CorpusUnit &unit = c.m_units[u];
        const double      db = ( unit.m_flags & UNIT_SILENT ) ? -90.0 : level( u );
        const double      p = w * std::pow( 10.0, 0.1 * db );
        window += w;
        held += w * std::pow( 10.0, 0.1 * ( db - level0 ) );
        power += p;
        out.m_strike = std::max( out.m_strike, w * unit.m_onset );
        for ( int j = 0; j < 12; ++j )
        {
            const int    note = ( j + turn ) % 12;
            const double share = p * ( 1.0 - unit.m_noise ) * unit.m_chroma[j] * unit.m_chroma[j];   // noise is no note
            if ( s.m_template[note] >= 0.05f ) continue;
            foreign += share;
            if ( s.m_template[( note + 1 ) % 12] >= 0.05f || s.m_template[( note + 11 ) % 12] >= 0.05f ) rub += share;
        }
    }
    out.m_foreign = foreign / std::max( power, 1e-30 );
    out.m_rub = rub / std::max( power, 1e-30 );
    out.m_fall = 10.0 * std::log10( held / window + 1e-12 );
    out.m_end = past / window;
    out.m_level = 10.0 * std::log10( power / Places + 1e-12 );
    return true;
}

/**
 * @brief Prints what the strands of a render held, and writes them down one by one.
 * @param[in] c     the corpus they read
 * @param[in] all   the strands
 * @param[in] path  the CSV, empty: none
 */
void reportStrands( const CorpusData &c, const std::vector<StrandChoice> &all, const std::string &path )
{
    std::ofstream out;
    if ( !path.empty() )
    {
        out.open( path );
        out << "at,voice,note,clip,unit,semis,begin,way,life,noise,foreign,rub,fall,end,strike,level\n";
    }
    std::vector<double> foreign, fall;
    int                 n = 0, wrong = 0, rubbed = 0, fell = 0, fell3 = 0, ended = 0, struck = 0;
    double              sum = 0.0, power = 0.0;
    for ( const StrandChoice &s : all )
    {
        StrandHeld h;
        if ( !strandHeld( c, s, h ) ) continue;
        ++n;
        sum += h.m_foreign;
        power += std::pow( 10.0, 0.1 * h.m_level );
        wrong += h.m_foreign > 0.25;
        rubbed += h.m_rub > 0.1;
        fell += h.m_fall < -6.0;
        fell3 += h.m_fall < -3.0;
        ended += h.m_end > 0.1;
        struck += h.m_strike > 0.5;
        if ( out )
            out << s.m_at << ',' << s.m_voice << ',' << s.m_note << ",\""
                << c.m_clips[static_cast<size_t>( c.m_units[static_cast<size_t>( s.m_unit )].m_clip )].m_name << "\","
                << s.m_unit << ',' << s.m_semis << ',' << s.m_begin << ',' << s.m_way << ',' << s.m_life << ','
                << s.m_noise << ',' << h.m_foreign << ',' << h.m_rub << ',' << h.m_fall << ',' << h.m_end << ','
                << h.m_strike << ',' << h.m_level << '\n';
    }
    const double d = std::max( n, 1 );
    std::printf( "strands %d: foreign power %.3f in the mean, over a quarter in %.1f %%, rubbing over a tenth %.1f %%, "
                 "falling over 6 dB %.1f %%, over 3 dB %.1f %%, a tenth past the clip's end %.1f %%, struck %.1f %%, "
                 "level %.2f dB\n",
                 n, sum / d, 100.0 * wrong / d, 100.0 * rubbed / d, 100.0 * fell / d, 100.0 * fell3 / d,
                 100.0 * ended / d, 100.0 * struck / d, 10.0 * std::log10( power / d + 1e-12 ) );
}

/**
 * @brief Renders one setting.
 * @param[in]  o        the options
 * @param[in]  values   the parameters
 * @param[in]  mod      the modulation matrix as text
 * @param[out] L        receives left
 * @param[out] R        receives right
 * @param[out] stats    receives how it ran
 * @param[out] status   receives where the corpus stood
 * @return false when the engine could not be prepared
 */
bool render( const Options &o, const ParamValues &values, const std::string &mod, std::vector<float> &L,
             std::vector<float> &R, EngineStats &stats, CorpusStatus &status )
{
    auto         engine = std::make_unique<Engine>();
    engine->setGroundPedal( o.m_pedal );
    engine->setPieces( o.m_pieces, o.m_figure );
    EngineConfig cfg;
    cfg.m_seed = o.m_seed;
    cfg.m_realtimeGpuClass = false;
    cfg.m_ceiling = o.m_ceiling;
    std::string error;
    engine->setParams( values );
    engine->setModText( mod );
    if ( o.m_arrive >= 0 ) engine->setArriveMask( o.m_arrive );
    std::vector<StrandChoice> strands;
    if ( o.m_strands ) engine->logStrands( &strands );
    if ( o.m_pathDice >= 0.0 ) engine->setPathDice( static_cast<float>( o.m_pathDice ) );
    if ( !o.m_recordings.empty() ) engine->setRecordings( o.m_recordings );
    const std::vector<CastGuest> guests = castFor( o );
    if ( !guests.empty() )
    {
        engine->setCastPool( guests );
        for ( size_t k = 0; k < guests.size(); ++k )
            std::printf( "guest %zu: %s (%+.1f dB)\n", k + 1, guests[k].m_name.c_str(), guests[k].m_levelDb );
    }
    engine->forceCast( o.m_castOnly );
    if ( !o.m_notes.empty() ) engine->setParam( ParamIdE::AUTO, 0.0f );
    if ( !engine->prepare( cfg, &error ) )
    {
        std::fprintf( stderr, "prepare failed: %s\n", error.c_str() );
        return false;
    }
    engine->setRealtime( false );
    if ( !engine->waitCorpus( 300.0 ) ) std::fprintf( stderr, "the corpus did not load\n" );
    status = engine->corpusStatus();
    if ( const std::string note = corpusNote( status ); !note.empty() ) std::printf( "%s\n", note.c_str() );
    for ( int note : o.m_notes ) engine->noteOn( note, 0.8f, 0 );
    if ( o.m_notes.empty() ) engine->requestFill();
    const int          block = 1024;
    std::vector<float> l( block ), r( block );
    const size_t       warm = static_cast<size_t>( o.m_warmup * cfg.m_sampleRate );
    const size_t       total = static_cast<size_t>( o.m_seconds * cfg.m_sampleRate );
    for ( size_t done = 0; done < warm; done += block ) engine->process( l.data(), r.data(), block );
    L.clear();
    R.clear();
    L.reserve( total );
    R.reserve( total );
    double traceSum = 0.0;
    size_t traceN = 0;
    for ( size_t done = 0; done < total; done += block )
    {
        const int n = static_cast<int>( std::min<size_t>( block, total - done ) );
        engine->process( l.data(), r.data(), n );
        L.insert( L.end(), l.begin(), l.begin() + n );
        R.insert( R.end(), r.begin(), r.begin() + n );
        if ( o.m_trace )
        {   // every 3 s: the voices sounding (note:gain) and the level of those 3 s
            for ( int i = 0; i < n; ++i ) traceSum += 0.5 * ( l[i] * l[i] + r[i] * r[i] );
            traceN += static_cast<size_t>( n );
            if ( traceN >= static_cast<size_t>( o.m_traceEvery * cfg.m_sampleRate ) )
            {
                int       notes[64], sounds[64];
                float     gains[64];
                const int k = engine->sounding( notes, gains, sounds );
                std::printf( "%6.1f s %6.1f dB  floor %+5.1f %+5.1f dB  ground %+5.1f %+5.1f dB  %d voices:",
                             static_cast<double>( done + n ) / cfg.m_sampleRate,
                             10.0 * std::log10( traceSum / traceN + 1e-20 ), engine->floorDb( 0 ), engine->floorDb( 1 ),
                             engine->groundGainDb( false ), engine->groundGainDb( true ), k );
                for ( int v = 0; v < k && v < 64; ++v )
                    if ( sounds[v] > 0 )
                        std::printf( " %d:%.2f/g%d", notes[v], gains[v], sounds[v] );   // a guest's note
                    else
                        std::printf( " %d:%.2f", notes[v], gains[v] );
                if ( !guests.empty() )
                {
                    const EngineStats now = engine->stats();
                    std::printf( "  cast A %d B %d", now.m_castA, now.m_castB );
                }
                std::putchar( '\n' );
                traceSum = 0.0;
                traceN = 0;
            }
        }
    }
    stats = engine->stats();
    if ( const std::string error = engine->cardError(); !error.empty() )
        std::fprintf( stderr, "the card stopped: %s\n", error.c_str() );
    if ( const std::shared_ptr<const CorpusData> c = engine->corpusInfo(); c && o.m_strands )
        reportStrands( *c, strands, o.m_strandLog );
    if ( !guests.empty() )
        std::printf( "cast: %d new casts, A %d B %d at the end\n", stats.m_castChanges, stats.m_castA, stats.m_castB );
    if ( !guests.empty() )
        std::printf( "guests trimmed: %d\n", engine->castTrimmed() );
    return true;
}

/**
 * @brief The values a preset and the --set options make.
 * @param[in]  o    the options
 * @param[out] out  receives the values
 * @return false when the preset is unknown
 */
bool valuesFor( const Options &o, ParamValues &out )
{
    out = ParamValues();
    if ( !o.m_preset.empty() )
    {
        const char *s = o.m_preset.c_str();
        char       *end = nullptr;
        const long  index = std::strtol( s, &end, 10 );
        const int   i = ( end && *end == 0 ) ? static_cast<int>( index ) : findPreset( o.m_preset );
        if ( !presetValues( i, out ) )
        {
            std::fprintf( stderr, "no preset \"%s\"\n", s );
            return false;
        }
    }
    std::string text;
    for ( const auto &kv : o.m_sets ) text += kv.first + "=" + kv.second + ";";
    parseValues( text, out );
    return true;
}

/**
 * @brief The journey --journey names: a built-in one by its name or number, else a file.
 * @param[in]  what  the name, the number or the path
 * @param[out] j     receives it
 * @return true when there is one
 */
bool findJourney( const std::string &what, Journey &j )
{
    char      *end = nullptr;
    const long number = std::strtol( what.c_str(), &end, 10 );
    if ( !what.empty() && *end == 0 && number >= 0 && number < numBuiltinJourneys() )
        return j.parse( builtinJourneyText( static_cast<int>( number ) ) );
    for ( int i = 0; i < numBuiltinJourneys(); ++i )
        if ( j.parse( builtinJourneyText( i ) ) && j.m_name == what ) return true;
    return j.load( what.c_str() ) && !j.m_steps.empty();
}

/**
 * @brief Renders a journey, as the instrument plays it (JourneyRender), straight into its file.
 * @param[in] o  the options
 * @return the program's exit code
 */
int renderJourney( const Options &o )
{
    Journey j;
    if ( !findJourney( o.m_journey, j ) )
    {
        std::fprintf( stderr, "no journey \"%s\" (--list-journeys names them)\n", o.m_journey.c_str() );
        return 1;
    }
    JourneyRenderSetup setup;
    setup.m_seed = o.m_seed;
    setup.m_passes = o.m_passes;
    setup.m_cast = o.m_cast != "off";
    setup.m_never = names( o.m_never );
    setup.m_recordings = o.m_recordings;
    std::string   why;
    JourneyRender r( j, setup, why );
    if ( !r.ok() )
    {
        std::fprintf( stderr, "%s\n", why.c_str() );
        return 1;
    }
    const double seconds = o.m_haveSeconds ? std::min( o.m_seconds, r.seconds() ) : r.seconds();
    const auto   frames = static_cast<std::uint64_t>( seconds * DefaultSampleRate );
    if ( !o.m_out.empty() && frames > WavFile::MaxFrames )
    {
        std::fprintf( stderr, "%s lasts %s, more than a WAV file holds (four hours): --seconds, or Zodiacal Journeys\n",
                      j.m_name.c_str(), Journey::timeText( seconds ).c_str() );
        return 1;
    }
    std::unique_ptr<WavFile> out;
    if ( !o.m_out.empty() ) out = std::make_unique<WavFile>( o.m_out, static_cast<int>( DefaultSampleRate ) );
    auto tell = [&]( double at )
    {
        const JourneyMove &m = r.move();
        std::string        with;
        for ( const CastGuest &g : m.m_guests ) with += ( with.empty() ? "  with " : ", " ) + g.m_name;
        std::printf( "%9s  %3d  %-28s key %2.0f  glide %5.1f s%s\n", Journey::timeText( at ).c_str(), m.m_index + 1,
                     m.m_step.m_preset.c_str(), m.m_sound.m_values[ParamIdE::ROOT], at > 0.0 ? m.m_glide : 0.0,
                     with.c_str() );
        std::fflush( stdout );
    };
    std::string missing;
    auto        note = [&]
    {   // a step whose recordings are not here plays the ones before: the file does not hide it
        std::string now = r.note();
        if ( now == missing ) return;
        missing = std::move( now );
        if ( !missing.empty() ) std::printf( "%9s       %s\n", "", missing.c_str() );
        std::fflush( stdout );
    };
    std::printf( "%s: %zu steps, %s\n", j.m_name.c_str(), j.m_steps.size(), Journey::timeText( seconds ).c_str() );
    tell( 0.0 );
    note();
    std::vector<float> l( static_cast<size_t>( setup.m_maxBlock ) ), rr( static_cast<size_t>( setup.m_maxBlock ) );
    for ( std::uint64_t done = 0; done < frames; )
    {
        const int n = static_cast<int>( std::min<std::uint64_t>( setup.m_maxBlock, frames - done ) );
        if ( r.render( l.data(), rr.data(), n ) ) tell( static_cast<double>( done ) / DefaultSampleRate );
        note();
        if ( out ) out->add( l.data(), rr.data(), static_cast<size_t>( n ) );
        done += static_cast<std::uint64_t>( n );
    }
    if ( out && !out->close() )
    {
        std::fprintf( stderr, "could not write %s\n", o.m_out.c_str() );
        return 1;
    }
    return 0;
}

/**
 * @brief A text as a JSON string.
 * @param[in] text  the text (ASCII or UTF-8)
 * @return it in quotes
 */
std::string json( const char *text )
{
    std::string s = "\"";
    for ( const char *p = text; *p; ++p )
    {
        if ( *p == '"' || *p == '\\' ) s += '\\';
        s += *p;
    }
    return s + "\"";
}

/** @brief Every parameter as JSON: what the manual's tables are made of. */
void dumpParams()
{
    std::printf( "[\n" );
    for ( int i = 0; i < NumParams; ++i )
    {
        const auto       id = static_cast<ParamIdE>( i );
        const ParamDesc &d = paramDesc( id );
        const char      *kind = d.m_kind == ParamKindE::CHOICE   ? "choice"
                                : d.m_kind == ParamKindE::TOGGLE ? "switch"
                                : d.m_integer                    ? "whole"
                                                                 : "number";
        std::printf( "  { \"key\": %s, \"name\": %s, \"host\": %s, \"section\": %s, \"kind\": \"%s\", \"min\": %g, "
                     "\"max\": %g, \"default\": %g, \"unit\": %s, \"kept\": %s, \"target\": %s, \"panel\": %s, \"choices\": [",
                     json( d.m_key ).c_str(), json( d.m_name ).c_str(), json( hostName( id ) ).c_str(),
                     json( d.m_group ).c_str(), kind, d.m_min, d.m_max, d.m_def, json( d.m_unit ).c_str(),
                     keptByPresets( id ) ? "true" : "false", isModTarget( id ) ? "true" : "false",
                     offPanel( id ) ? "false" : "true" );
        for ( int k = 0; k < d.m_numChoices; ++k ) std::printf( "%s%s", k ? ", " : "", json( d.m_choices[k] ).c_str() );
        std::printf( "], \"help\": %s }%s\n", json( paramHelp( id ) ).c_str(), i + 1 < NumParams ? "," : "" );
    }
    std::printf( "]\n" );
}
}   // namespace

/**
 * @brief The tool.
 * @param[in] argc  argument count
 * @param[in] argv  arguments
 * @return 0 on success
 */
int main( int argc, char **argv )
{
    Options o;
    bool    castNamed = false;   // --cast was given
    for ( int i = 1; i < argc; ++i )
    {
        const std::string a = argv[i];
        auto              next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if ( a == "--preset" ) o.m_preset = next();
        else if ( a == "--set" )
        {
            const std::string kv = next();
            const size_t      eq = kv.find( '=' );
            if ( eq != std::string::npos ) o.m_sets.push_back( { kv.substr( 0, eq ), kv.substr( eq + 1 ) } );
        }
        else if ( a == "--seconds" )
        {
            o.m_seconds = std::atof( next().c_str() );
            o.m_haveSeconds = true;
        }
        else if ( a == "--journey" )
        {
            o.m_journey = next();
            if ( o.m_cast == "off" && !castNamed ) o.m_cast = "auto";   // a journey has its cast unless told otherwise
        }
        else if ( a == "--passes" )
            o.m_passes = std::max( 1, std::atoi( next().c_str() ) );
        else if ( a == "--never" )
            o.m_never = next();
        else if ( a == "--warmup" ) o.m_warmup = std::atof( next().c_str() );
        else if ( a == "--out" ) o.m_out = next();
        else if ( a == "--seed" ) o.m_seed = std::strtoull( next().c_str(), nullptr, 0 );
        else if ( a == "--mod" )
        {
            o.m_mod = next();
            o.m_haveMod = true;
        }
        else if ( a == "--measure" ) o.m_measure = true;
        else if ( a == "--trace" )
            o.m_trace = true;
        else if ( a == "--old-ground" )
            o.m_pedal = false;
        else if ( a == "--pieces" || a == "--figure" )
        {
            const std::string v = next();
            ( a == "--figure" ? o.m_figure : o.m_pieces ) = v == "deep" ? 1 : v == "mystic" ? 2 : v == "dark" ? 3 : v == "light" ? 4 : v == "auto" ? 5 : std::atoi( v.c_str() );
        }
        else if ( a == "--arrive" )
            o.m_arrive = std::atoi( next().c_str() );
        else if ( a == "--trace-every" )
        {
            o.m_trace = true;
            o.m_traceEvery = std::max( 0.1, std::atof( next().c_str() ) );
        }
        else if ( a == "--cast" )
        {
            o.m_cast = next();
            castNamed = true;
        }
        else if ( a == "--cast-only" )
            o.m_castOnly = std::atoi( next().c_str() );
        else if ( a == "--strands" )
            o.m_strands = true;
        else if ( a == "--strand-log" )
        {
            o.m_strands = true;
            o.m_strandLog = next();
        }
        else if ( a == "--path-dice" )
            o.m_pathDice = std::atof( next().c_str() );
        else if ( a == "--recordings" )
            o.m_recordings.push_back( next() );
        else if ( a == "--no-ceiling" )
            o.m_ceiling = false;
        else if ( a == "--measure-bank" ) o.m_bank = next();
        else if ( a == "--from" ) o.m_from = std::atoi( next().c_str() );
        else if ( a == "--to" ) o.m_to = std::atoi( next().c_str() );
        else if ( a == "--jobs" )
            o.m_jobs = std::clamp( std::atoi( next().c_str() ), 1, 32 );
        else if ( a == "--notes" )
        {
            std::stringstream ss( next() );
            for ( std::string t; std::getline( ss, t, ',' ); ) o.m_notes.push_back( std::atoi( t.c_str() ) );
        }
        else if ( a == "--list" )
        {
            for ( int p = 0; p < numPresets(); ++p ) std::printf( "%3d  %-28s %s\n", p, factoryPreset( p ).m_name, factoryPreset( p ).m_group );
            return 0;
        }
        else if ( a == "--list-journeys" )
        {
            for ( int k = 0; k < numBuiltinJourneys(); ++k )
                if ( Journey j; j.parse( builtinJourneyText( k ) ) )
                    std::printf( "%3d  %-34s %2zu steps, about %s\n", k, j.m_name.c_str(), j.m_steps.size(),
                                 Journey::timeText( j.meanLength() ).c_str() );
            return 0;
        }
        else if ( a == "--dump-params" )
        {
            dumpParams();
            return 0;
        }
        else if ( a == "--library" )
        {
            const std::string lib = findLibrary();
            std::printf( "library: %s\n", lib.empty() ? "(not found)" : lib.c_str() );
            for ( int p = 0; p < NumPalettes; ++p )
                std::printf( "  %2d %-18s %4zu clips\n", p, PaletteNames[p], paletteClips( p, 100000, 0 ).size() );
            return 0;
        }
        else
        {
            std::fprintf( stderr, "unknown option %s (see the file comment)\n", a.c_str() );
            return 2;
        }
    }

    if ( !o.m_journey.empty() ) return renderJourney( o );

    if ( !o.m_bank.empty() )
    {                                              // every preset as played, resumable: what the file has is kept
        std::map<std::string, std::string> done;   // name -> its value as written
        {
            std::ifstream in( o.m_bank );
            std::string   line;
            while ( std::getline( in, line ) )
            {
                const size_t q1 = line.find( '"' ), q2 = line.find( '"', q1 + 1 ), colon = line.find( ':', q2 );
                if ( q1 == std::string::npos || q2 == std::string::npos || colon == std::string::npos ) continue;
                std::string v = line.substr( colon + 1 );
                while ( !v.empty() && ( v.back() == ',' || v.back() == ' ' || v.back() == '\r' ) ) v.pop_back();
                while ( !v.empty() && v.front() == ' ' ) v.erase( v.begin() );
                if ( !v.empty() && v.front() == '[' )
                    done[line.substr( q1 + 1, q2 - q1 - 1 )] = v;   // old files: levels only, measured again
            }
        }
        if ( o.m_warmup <= 0.0 ) o.m_warmup = 20.0;
        if ( o.m_seconds == 60.0 ) o.m_seconds = 45.0;
        o.m_ceiling = false;
        std::vector<int> todo;
        for ( int p = std::max( 0, o.m_from ); p < numPresets() && p <= o.m_to; ++p )
            if ( !done.count( factoryPreset( p ).m_name ) ) todo.push_back( p );
        // --jobs engines at once, each on a thread of its own with its own streams on the card (one context: the
        // kernels of one engine run while another one's chain is on the CPU)
        std::atomic<size_t> next{ 0 };
        std::atomic<bool>   failed{ false };
        std::mutex          lock;
        auto                work = [&]()
        {
            for ( ;; )
            {
                const size_t k = next++;
                if ( k >= todo.size() || failed ) return;
                const int         p = todo[k];
                const std::string name = factoryPreset( p ).m_name;
                ParamValues       v;
                presetValues( p, v );
                v[ParamIdE::MASTER] = 0.0f;
                std::vector<float> L, R;
                EngineStats        st;
                CorpusStatus       cs;
                const auto         t0 = std::chrono::steady_clock::now();
                if ( !render( o, v, o.m_haveMod ? o.m_mod : factoryPreset( p ).m_mod, L, R, st, cs ) )
                {
                    failed = true;
                    return;
                }
                const LoudnessResult lr = measureLoudness( L.data(), R.data(), L.size(), DefaultSampleRate );
                const Descriptors    d = describe( L, R, DefaultSampleRate );
                char                 value[160];
                std::snprintf( value, sizeof( value ), "[%.2f, %.4f, %.5f, %.4f, %.4f]", lr.m_loudest3s, d.m_bright,
                               d.m_moving, d.m_low, d.m_sub );
                const double secs = std::chrono::duration<double>( std::chrono::steady_clock::now() - t0 ).count();
                const std::lock_guard<std::mutex> hold( lock );
                done[name] = value;
                std::printf( "%5d %-30s %6.1f LUFS  peak %5.1f  bright %5.2f  moving %.3f  low %4.2f  %5.1f s\n", p,
                             name.c_str(), lr.m_loudest3s, lr.m_peakDb, d.m_bright, d.m_moving, d.m_low, secs );
                std::fflush( stdout );
                const std::string tmp = o.m_bank + ".tmp";
                {
                    std::ofstream out( tmp );
                    out << "{\n";
                    size_t n = 0;
                    for ( const auto &kv : done )
                        out << "  \"" << kv.first << "\": " << kv.second << ( ++n < done.size() ? ",\n" : "\n" );
                    out << "}\n";
                }
                std::remove( o.m_bank.c_str() );
                std::rename( tmp.c_str(), o.m_bank.c_str() );   // a stop never leaves half a file
            }
        };
        std::vector<std::thread> pool;
        for ( int j = 0; j < std::min<int>( o.m_jobs, static_cast<int>( todo.size() ) ); ++j )
            pool.emplace_back( work );
        for ( std::thread &th : pool ) th.join();
        return failed ? 1 : 0;
    }

    ParamValues values;
    if ( !valuesFor( o, values ) ) return 1;
    if ( !o.m_preset.empty() )
    {
        char      *end = nullptr;
        const long index = std::strtol( o.m_preset.c_str(), &end, 10 );
        o.m_home = ( end && *end == 0 ) ? static_cast<int>( index ) : findPreset( o.m_preset );
    }
    std::string mod = o.m_mod;
    if ( !o.m_haveMod && !o.m_preset.empty() )
    {
        char      *end = nullptr;
        const long index = std::strtol( o.m_preset.c_str(), &end, 10 );
        const int  i = ( end && *end == 0 ) ? static_cast<int>( index ) : findPreset( o.m_preset );
        if ( i >= 0 && i < numPresets() ) mod = factoryPreset( i ).m_mod;
    }
    std::vector<float> L, R;
    EngineStats        st;
    CorpusStatus       cs;
    const auto         t0 = std::chrono::steady_clock::now();
    if ( !render( o, values, mod, L, R, st, cs ) ) return 1;
    const double secs = std::chrono::duration<double>( std::chrono::steady_clock::now() - t0 ).count();
    std::printf( "corpus: %s -- %d clips, %.0f s, %d units%s\n", cs.m_key.c_str(), cs.m_clips, cs.m_seconds, cs.m_units,
                 cs.m_failed ? " (some could not be used)" : "" );
    std::printf( "rendered %.1f s in %.1f s (%.1fx), live grains %d, births %.0f/s, GPU %.3f ms/block, dropped %d\n",
                 o.m_seconds + o.m_warmup, secs, ( o.m_seconds + o.m_warmup ) / std::max( secs, 1e-3 ), st.m_live,
                 st.m_birthsPerSecond, st.m_gpuMs, st.m_dropped );
    if ( o.m_measure )
    {
        const LoudnessResult lr = measureLoudness( L.data(), R.data(), L.size(), DefaultSampleRate );
        std::printf( "loudest 3 s %.1f LUFS, integrated %.1f LUFS, peak %.1f dBFS\n", lr.m_loudest3s, lr.m_integrated,
                     lr.m_peakDb );
    }
    if ( !o.m_out.empty() && !writeWav( o.m_out, L, R, static_cast<int>( DefaultSampleRate ) ) )
    {
        std::fprintf( stderr, "could not write %s\n", o.m_out.c_str() );
        return 1;
    }
    return 0;
}
