/**
 * @file main.cpp
 * @brief zodi_render: the instrument offline -- a preset with its conductor, or a chord, into a 24-bit WAV; its
 *        loudness; the whole bank's levels for make_presets.py.
 *
 *     zodi_render --preset "Cloud Bowl" --seconds 90 --out cloud.wav --measure
 *     zodi_render --preset 12 --set density=2000 --set length=0.04 --out dust.wav
 *     zodi_render --notes 50,57,62 --seconds 30 --out chord.wav
 *     zodi_render --preset 3 --mod "lfo1>bright:0.3;random>density:-0.4"   (the preset's own matrix otherwise)
 *     zodi_render --measure-bank work/levels.json [--from 0 --to 255] [--warmup 20 --seconds 45]
 *     zodi_render --list | --library
 * @author Rene Weller
 */
#include "granular/Catalog.h"
#include "granular/Engine.h"
#include "granular/Loudness.h"
#include "granular/Presets.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace granular;

namespace
{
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
    std::ofstream o( path, std::ios::binary );
    if ( !o ) return false;
    const std::uint32_t frames = static_cast<std::uint32_t>( L.size() ), data = frames * 6;
    auto u32 = [&o]( std::uint32_t v ) { o.write( reinterpret_cast<const char *>( &v ), 4 ); };
    auto u16 = [&o]( std::uint16_t v ) { o.write( reinterpret_cast<const char *>( &v ), 2 ); };
    o.write( "RIFF", 4 );
    u32( 36 + data );
    o.write( "WAVEfmt ", 8 );
    u32( 16 );
    u16( 1 );
    u16( 2 );
    u32( static_cast<std::uint32_t>( rate ) );
    u32( static_cast<std::uint32_t>( rate ) * 6 );
    u16( 6 );
    u16( 24 );
    o.write( "data", 4 );
    u32( data );
    std::vector<unsigned char> buf( static_cast<size_t>( data ) );
    for ( std::uint32_t i = 0; i < frames; ++i )
        for ( int c = 0; c < 2; ++c )
        {
            const float   x = std::max( -1.0f, std::min( 1.0f, c == 0 ? L[i] : R[i] ) );
            const int32_t v = static_cast<int32_t>( std::lrint( x * 8388607.0f ) );
            unsigned char *p = &buf[( static_cast<size_t>( i ) * 2 + c ) * 3];
            p[0] = static_cast<unsigned char>( v & 0xFF );
            p[1] = static_cast<unsigned char>( ( v >> 8 ) & 0xFF );
            p[2] = static_cast<unsigned char>( ( v >> 16 ) & 0xFF );
        }
    o.write( reinterpret_cast<const char *>( buf.data() ), static_cast<std::streamsize>( buf.size() ) );
    return static_cast<bool>( o );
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
};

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
    EngineConfig cfg;
    cfg.m_seed = o.m_seed;
    cfg.m_realtimeGpuClass = false;
    std::string error;
    engine->setParams( values );
    engine->setModText( mod );
    if ( !o.m_notes.empty() ) engine->setParam( ParamIdE::AUTO, 0.0f );
    if ( !engine->prepare( cfg, &error ) )
    {
        std::fprintf( stderr, "prepare failed: %s\n", error.c_str() );
        return false;
    }
    engine->setRealtime( false );
    if ( !engine->waitCorpus( 300.0 ) ) std::fprintf( stderr, "the corpus did not load\n" );
    status = engine->corpusStatus();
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
    for ( size_t done = 0; done < total; done += block )
    {
        const int n = static_cast<int>( std::min<size_t>( block, total - done ) );
        engine->process( l.data(), r.data(), n );
        L.insert( L.end(), l.begin(), l.begin() + n );
        R.insert( R.end(), r.begin(), r.begin() + n );
    }
    stats = engine->stats();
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
        else if ( a == "--seconds" ) o.m_seconds = std::atof( next().c_str() );
        else if ( a == "--warmup" ) o.m_warmup = std::atof( next().c_str() );
        else if ( a == "--out" ) o.m_out = next();
        else if ( a == "--seed" ) o.m_seed = std::strtoull( next().c_str(), nullptr, 0 );
        else if ( a == "--mod" )
        {
            o.m_mod = next();
            o.m_haveMod = true;
        }
        else if ( a == "--measure" ) o.m_measure = true;
        else if ( a == "--measure-bank" ) o.m_bank = next();
        else if ( a == "--from" ) o.m_from = std::atoi( next().c_str() );
        else if ( a == "--to" ) o.m_to = std::atoi( next().c_str() );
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

    if ( !o.m_bank.empty() )
    {   // every preset's loudest 3 s as played, resumable: what the file has is kept
        std::map<std::string, double> done;
        {
            std::ifstream in( o.m_bank );
            std::string   line;
            while ( std::getline( in, line ) )
            {
                const size_t q1 = line.find( '"' ), q2 = line.find( '"', q1 + 1 ), colon = line.find( ':', q2 );
                if ( q1 != std::string::npos && q2 != std::string::npos && colon != std::string::npos )
                    done[line.substr( q1 + 1, q2 - q1 - 1 )] = std::atof( line.c_str() + colon + 1 );
            }
        }
        if ( o.m_warmup <= 0.0 ) o.m_warmup = 20.0;
        if ( o.m_seconds == 60.0 ) o.m_seconds = 45.0;
        for ( int p = std::max( 0, o.m_from ); p < numPresets() && p <= o.m_to; ++p )
        {
            const std::string name = factoryPreset( p ).m_name;
            if ( done.count( name ) ) continue;
            ParamValues v;
            presetValues( p, v );
            v[ParamIdE::MASTER] = 0.0f;
            std::vector<float> L, R;
            EngineStats        st;
            CorpusStatus       cs;
            const auto         t0 = std::chrono::steady_clock::now();
            if ( !render( o, v, o.m_haveMod ? o.m_mod : factoryPreset( p ).m_mod, L, R, st, cs ) ) return 1;
            const LoudnessResult lr = measureLoudness( L.data(), R.data(), L.size(), DefaultSampleRate );
            done[name] = lr.m_loudest3s;
            const double secs = std::chrono::duration<double>( std::chrono::steady_clock::now() - t0 ).count();
            std::printf( "%3d %-26s %6.1f LUFS  peak %5.1f  live %6d  %5.1f s\n", p, name.c_str(), lr.m_loudest3s,
                         lr.m_peakDb, st.m_live, secs );
            std::fflush( stdout );
            std::ofstream out( o.m_bank );
            out << "{\n";
            size_t k = 0;
            for ( const auto &kv : done )
                out << "  \"" << kv.first << "\": " << kv.second << ( ++k < done.size() ? ",\n" : "\n" );
            out << "}\n";
        }
        return 0;
    }

    ParamValues values;
    if ( !valuesFor( o, values ) ) return 1;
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
                 cs.m_failed ? " (some unreadable)" : "" );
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
