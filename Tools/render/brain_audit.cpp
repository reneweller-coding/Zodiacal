/**
 * @file brain_audit.cpp
 * @brief granular_brain_audit: what the two conductors and the figures play, without the card -- an hour of a
 *        preset's notes in a few seconds (20.11.2026; after Empyrean's additiv_brain_audit and Noctuary's
 *        ambient_brain_audit).
 *
 *     granular_brain_audit [--preset NAME|N]... [--presets FILE] [--hours H (1)] [--seconds S] [--set key=value]...
 *                          [--seed N] [--dt S] [--arrive MASK]
 *     granular_brain_audit --list
 *
 * Prints, per preset, a line `# preset <number> <name>`, a line `A,<attack>,<figure attack>,<figure release>` (seconds,
 * as the preset sets them: what Tools/audit/music_audit.py measures "too short" and "still ringing" against), then
 * one line per note
 *
 *     E,<seconds>,<source>,<on 1|0>,<note>,<velocity>,<Hz>
 *
 * with the source as Engine::auditConductor numbers it (1 the first conductor, 2 the second, 3 a figure) and the pitch
 * as the tuning plays it; last, `F,<moved>,<left out>`: the figure notes moved off a pitch a figure still sounded and
 * those left out where nothing near was free (Engine::figureMoved).
 *
 * `--list` prints one line per factory preset, tab-separated: number, name, group, the conductor on (1|0), Chords (1|0),
 * the scale's number, Brain 2 on (1|0), the figures' count -- what music_audit.py draws its sample from.
 *
 * No audio is rendered and the GPU is never opened: Engine::seedConductors seeds the conductors as prepare() does with
 * the same seed, the preset's parameters are set as zodi_render sets them, the chord is asked to fill as zodi_render
 * asks, and Engine::auditConductor steps the engine's own conductor and figure code. What it cannot see: the
 * modulation matrix (the parameters are read as set, unmodulated; a render moves rate, density and the attack with
 * the preset's slow sources), and a figure note a render leaves out because all eight figure voices still sound.
 * The default step is 8 GPU blocks (21 ms), as Empyrean's music audit samples its bank.
 *
 * `--arrive MASK` sets the conductors' arrival repairs (Engine::setArriveMask; ClusterBrain BrainParams::m_arrive,
 * plan F1b): 0 the conductors as they were, 15 the four repairs; without it the engine's default.
 * @author Rene Weller
 */
#include "granular/Engine.h"
#include "granular/Params.h"
#include "granular/Presets.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace granular;

namespace
{

/**
 * @brief A preset by its name or its number.
 * @param[in] what  the name, or 0 .. numPresets() - 1
 * @return its index, -1 when there is none
 */
int presetIndex( const std::string &what )
{
    int index = findPreset( what );
    if ( index < 0 && !what.empty() && what.find_first_not_of( "0123456789" ) == std::string::npos )
        index = std::atoi( what.c_str() );
    return index >= 0 && index < numPresets() ? index : -1;
}

/**
 * @brief Prints the --list table.
 * @return 0
 */
int listPresets()
{
    for ( int i = 0; i < numPresets(); ++i )
    {
        ParamValues v;
        presetValues( i, v );
        std::printf( "%d\t%s\t%s\t%d\t%d\t%d\t%d\t%d\n", i, factoryPreset( i ).m_name, factoryPreset( i ).m_group,
                     v[ParamIdE::AUTO] >= 0.5f ? 1 : 0, v[ParamIdE::AUTO_MODE] >= 0.5f ? 1 : 0,
                     static_cast<int>( v[ParamIdE::SCALE] ), v[ParamIdE::BRAIN2_ON] >= 0.5f ? 1 : 0,
                     static_cast<int>( std::lround( v[ParamIdE::FIGURES] ) ) );
    }
    return 0;
}

}   // namespace

/**
 * @brief Reads the options and audits each preset asked for (the defaults when none), printing the lines the file
 *        header describes to stdout.
 * @param[in] argc  the arguments' count
 * @param[in] argv  the options in the file header
 * @return 0 when it ran, 2 for an unknown option, preset or parameter, or a file it cannot read
 */
int main( int argc, char **argv )
{
    double                   seconds = 3600.0, dt = 8.0 * 128.0 / DefaultSampleRate;
    std::uint64_t            seed = EngineConfig{}.m_seed;
    std::vector<std::string> names, sets;
    int                      arrive = -1;
    for ( int i = 1; i < argc; ++i )
    {
        const std::string a = argv[i];
        const bool        has = i + 1 < argc;
        if ( a == "--list" ) return listPresets();
        if ( a == "--preset" && has )
            names.push_back( argv[++i] );
        else if ( a == "--presets" && has )
        {
            std::ifstream in( argv[++i] );
            if ( !in )
            {
                std::fprintf( stderr, "granular_brain_audit: cannot read %s\n", argv[i] );
                return 2;
            }
            for ( std::string line; std::getline( in, line ); )
            {
                while ( !line.empty() && ( line.back() == '\r' || line.back() == '\n' ) ) line.pop_back();
                if ( !line.empty() ) names.push_back( line );
            }
        }
        else if ( a == "--hours" && has )
            seconds = 3600.0 * std::atof( argv[++i] );
        else if ( a == "--seconds" && has )
            seconds = std::atof( argv[++i] );
        else if ( a == "--dt" && has )
            dt = std::atof( argv[++i] );
        else if ( a == "--seed" && has )
            seed = std::strtoull( argv[++i], nullptr, 0 );
        else if ( a == "--set" && has )
            sets.push_back( argv[++i] );
        else if ( a == "--arrive" && has )
            arrive = std::atoi( argv[++i] );
        else
        {
            std::fprintf( stderr, "granular_brain_audit [--preset NAME|N]... [--presets FILE] [--hours H] [--seconds S] "
                                  "[--set key=value]... [--seed N] [--dt S] [--arrive MASK] | --list\n" );
            return 2;
        }
    }
    if ( seconds <= 0.0 || dt <= 0.0 )
    {
        std::fprintf( stderr, "granular_brain_audit: --hours, --seconds and --dt must be positive\n" );
        return 2;
    }
    std::vector<int> indices;
    for ( const std::string &n : names )
    {
        const int index = presetIndex( n );
        if ( index < 0 )
        {
            std::fprintf( stderr, "granular_brain_audit: no preset %s\n", n.c_str() );
            return 2;
        }
        indices.push_back( index );
    }
    if ( indices.empty() ) indices.push_back( -1 );   // none: the defaults
    std::vector<char> out( 1 << 20 );
    std::setvbuf( stdout, out.data(), _IOFBF, out.size() );
    for ( const int index : indices )
    {
        ParamValues values;
        if ( index >= 0 ) presetValues( index, values );
        std::string text;
        for ( const std::string &s : sets ) text += s + ";";
        if ( !sets.empty() && parseValues( text, values ) < static_cast<int>( sets.size() ) )
        {
            std::fprintf( stderr, "granular_brain_audit: an unknown key in --set\n" );
            return 2;
        }
        auto e = std::make_unique<Engine>();   // a fresh one each: an Engine is large, the heap and not the stack
        e->setParams( values );
        if ( arrive >= 0 ) e->setArriveMask( arrive );
        e->seedConductors( seed );
        if ( values[ParamIdE::AUTO] >= 0.5f ) e->requestFill();   // as zodi_render asks
        std::printf( "# preset %d %s\n", index, index >= 0 ? factoryPreset( index ).m_name : "(defaults)" );
        std::printf( "A,%.4f,%.4f,%.4f\n", static_cast<double>( values[ParamIdE::ATTACK] ),
                     static_cast<double>( values[ParamIdE::FIGURE_ATTACK] ),
                     static_cast<double>( values[ParamIdE::FIGURE_RELEASE] ) );
        Engine *eng = e.get();
        e->auditConductor( seconds, dt,
                           [&]( double t, int source, const BrainEvent &ev )
                           {
                               const bool on = ev.m_type == BrainEvent::TypeE::NOTE_ON;
                               std::printf( "E,%.4f,%d,%d,%d,%.3f,%.3f\n", t, source, on ? 1 : 0, ev.m_note,
                                            static_cast<double>( ev.m_velocity ), eng->frequencyOf( ev.m_note ) );
                           } );
        int       left = 0;
        const int moved = e->figureMoved( left );
        std::printf( "F,%d,%d\n", moved, left );
    }
    std::fflush( stdout );
    return 0;
}
