/**
 * @file journeytest.cpp
 * @brief granular_journeytest: a journey's step in the instrument and in the renderers -- the same presets, the same
 *        key, the same guests, the same notes, the same level.
 *
 * The instrument's path is the plug-in's processor as a host runs it offline: its journey ticked with the time each
 * block lasts, the steps set through the host's parameters. The program's path is granular::JourneyRender, which
 * zodi_render --journey and Zodiacal Journeys use. Both play one journey of three steps with one seed for its dice and
 * the instrument's own for the notes; what sounds in every block is written down and compared, note by note. A third
 * run with other dice must differ, or the comparison would prove nothing.
 *
 * Before it, what the processor alone can show: undo and redo of a knob, a preset and the matrix (25.12.2026).
 *
 * The journeys need the card and the sample library; without either it says so and passes. Reads the player's settings (the
 * processor does) and writes none.
 * @author Rene Weller
 */
#include "PluginProcessor.h"
#include "granular/JourneyWalk.h"
#include "granular/Presets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace granular;

namespace
{
constexpr int      Block = 1024;          ///< samples a block, in both paths
constexpr double   StepSeconds = 14.0;    ///< what a step of the test's journey lasts, its glide in it
constexpr double   GlideSeconds = 5.0;    ///< the glide
constexpr double   LoadSeconds = 300.0;   ///< the longest wait for a palette
constexpr double   LevelDb = 0.1;         ///< a difference in level nobody hears: a tenth of what an ear can tell
const EngineConfig Instrument;            ///< the engine as the plug-in opens it (its seed)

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

/** @brief A voice's note and whose sound plays it (0 home, 1 .. 3 a guest). */
using Voice = std::pair<int, int>;

/** @brief What one path played. */
struct Log
{
    std::vector<std::vector<Voice>> m_blocks;        ///< the notes sounding after each block, sorted
    std::vector<int>                m_presets;       ///< the presets of the steps, in order
    std::vector<int>                m_roots;         ///< the key each was played in
    std::vector<float>              m_sound;         ///< the samples, left and right in turn

    /**
     * @brief The mean power of a stretch.
     * @param[in] from  its first sample pair
     * @param[in] to    the pair after its last
     * @return the power
     */
    double power( size_t from, size_t to ) const
    {
        double sum = 0.0;
        for ( size_t i = 2 * from; i < 2 * to && i < m_sound.size(); ++i )
            sum += static_cast<double>( m_sound[i] ) * m_sound[i];
        return sum / static_cast<double>( std::max<size_t>( 2 * ( to - from ), 1 ) );
    }

    /** @return how often the notes sounding changed */
    int changes() const
    {
        int n = 0;
        for ( size_t i = 1; i < m_blocks.size(); ++i ) n += m_blocks[i] != m_blocks[i - 1] ? 1 : 0;
        return n;
    }
};

/**
 * @brief The notes an engine sounds now.
 * @param[in] e  the engine
 * @return them, sorted
 */
std::vector<Voice> sounding( const Engine &e )
{
    int                notes[256], sounds[256];
    float              gains[256];
    const int          n = e.sounding( notes, gains, sounds );
    std::vector<Voice> v;
    for ( int i = 0; i < n && i < 256; ++i ) v.push_back( { notes[i], sounds[i] } );
    std::sort( v.begin(), v.end() );
    return v;
}

/**
 * @brief A journey of three steps out of the bank: each has near events or figures, and each later one's own key lies a
 *        semitone or a tritone from the key before, so that the key rule has to act.
 * @return the journey
 */
Journey testJourney()
{
    Journey j;
    j.m_name = "Test";
    j.m_cyclic = false;
    int root = -1;
    for ( int i = 0; i < numPresets() && j.m_steps.size() < 3; i += 37 )
    {
        ParamValues v;
        presetValues( i, v );
        const int own = static_cast<int>( v[ParamIdE::ROOT] );
        if ( v[ParamIdE::NEAR_KIND] < 0.5f && v[ParamIdE::FIGURES] < 0.5f ) continue;
        if ( root >= 0 && journeyKey( root, own ) == own ) continue;
        root = root < 0 ? own : journeyKey( root, own );
        JourneyStep s;
        s.m_preset = factoryPreset( i ).m_name;
        s.m_dwellLo = s.m_dwellHi = StepSeconds;
        // the first step stands at once in a file; in an instrument just opened its matrix would fade in with the glide
        s.m_fadeLo = s.m_fadeHi = j.m_steps.empty() ? 0.0 : GlideSeconds;
        j.m_steps.push_back( s );
    }
    return j;
}

/**
 * @brief The program's path.
 * @param[in]  j     the journey
 * @param[in]  seed  the dice
 * @param[out] log   receives what it played
 * @return false when it cannot render (no card, no library)
 */
bool program( const Journey &j, std::uint64_t seed, Log &log )
{
    JourneyRenderSetup s;
    s.m_seed = seed;
    s.m_maxBlock = Block;
    std::string   why;
    JourneyRender r( j, s, why );
    if ( !r.ok() )
    {
        std::printf( "no rendering: %s\n", why.c_str() );
        return false;
    }
    std::vector<float> l( Block ), rr( Block );
    const int          blocks = static_cast<int>( r.seconds() * DefaultSampleRate / Block );
    log.m_presets.push_back( r.move().m_preset );
    log.m_roots.push_back( static_cast<int>( std::lround( r.engine().param( ParamIdE::ROOT ) ) ) );
    for ( int b = 0; b < blocks; ++b )
    {
        if ( r.render( l.data(), rr.data(), Block ) )
        {
            log.m_presets.push_back( r.move().m_preset );
            log.m_roots.push_back( static_cast<int>( std::lround( r.engine().param( ParamIdE::ROOT ) ) ) );
        }
        log.m_blocks.push_back( sounding( r.engine() ) );
        for ( size_t i = 0; i < Block; ++i ) log.m_sound.insert( log.m_sound.end(), { l[i], rr[i] } );
    }
    return true;
}

/**
 * @brief The instrument's path: the processor, its first step's preset chosen and its chord filled, then the journey
 *        ticked block by block.
 * @param[in]  j       the journey
 * @param[in]  seed    the journey's dice (the notes' are the instrument's own)
 * @param[in]  blocks  how many blocks
 * @param[out] log     receives what it played
 * @return false when the engine did not open
 */
bool instrument( const Journey &j, std::uint64_t seed, int blocks, Log &log )
{
    auto proc = std::make_unique<ZodiacalProcessor>();
    proc->setNeverAgain( {} );   // the player's marks are not the test's
    proc->setNonRealtime( true );
    proc->setRateAndBufferSizeDetails( DefaultSampleRate, Block );
    proc->setCurrentProgram( findPreset( j.m_steps[0].m_preset ) );
    proc->playJourney( j, seed );
    proc->prepareToPlay( DefaultSampleRate, Block );
    proc->tick( 0.0, 0.0 );   // the first step begins
    if ( !proc->engine().waitCorpus( LoadSeconds ) )
    {
        std::printf( "no instrument: %s\n", proc->engineError().c_str() );
        return false;
    }
    juce::AudioBuffer<float> buffer( 2, Block );
    juce::MidiBuffer         midi;
    const double             dt = Block / DefaultSampleRate;
    int                      step = proc->journey().step();
    auto                     note = [&]()
    {
        log.m_presets.push_back( proc->getCurrentProgram() );
        log.m_roots.push_back( static_cast<int>( std::lround(
            proc->state().getRawParameterValue( ZodiacalProcessor::paramId( ParamIdE::ROOT ) )->load() ) ) );
    };
    note();
    for ( int b = 0; b < blocks; ++b )
    {
        proc->tick( 1000.0 * ( b + 1 ) * dt, dt );
        if ( proc->journey().step() != step )
        {
            step = proc->journey().step();
            note();
        }
        buffer.clear();
        proc->processBlock( buffer, midi );
        log.m_blocks.push_back( sounding( proc->engine() ) );
        for ( int i = 0; i < Block; ++i )
            log.m_sound.insert( log.m_sound.end(), { buffer.getSample( 0, i ), buffer.getSample( 1, i ) } );
    }
    proc->releaseResources();
    return true;
}

/**
 * @brief The share of blocks in which two paths sound the same notes with the same sounds.
 * @param[in]  a      one
 * @param[in]  b      the other
 * @param[out] first  receives the first block that differs, -1 none
 * @return 0 .. 1
 */
double same( const Log &a, const Log &b, int &first )
{
    const size_t n = std::min( a.m_blocks.size(), b.m_blocks.size() );
    size_t       k = 0;
    first = -1;
    for ( size_t i = 0; i < n; ++i )
    {
        if ( a.m_blocks[i] == b.m_blocks[i] )
            ++k;
        else if ( first < 0 )
            first = static_cast<int>( i );
    }
    return n > 0 ? static_cast<double>( k ) / static_cast<double>( n ) : 0.0;
}

/**
 * @brief Undo and redo in the processor: a knob, a preset with its matrix, a row of the matrix; and what is no step.
 */
void testUndo()
{
    ZodiacalProcessor p;
    auto              value = [&p]( ParamIdE id )
    { return p.state().getRawParameterValue( ZodiacalProcessor::paramId( id ) )->load(); };
    auto same = []( float a, float b ) { return std::fabs( a - b ) < 1e-4f; };
    p.setCurrentProgram( 0 );
    const float        dist = value( ParamIdE::DISTANCE );
    const float        moved = dist > 0.5f ? 0.1f : 0.9f;
    const juce::String mod = p.modText();
    p.setByHand( ParamIdE::DISTANCE, moved );
    check( same( value( ParamIdE::DISTANCE ), moved ) && p.undoName().isNotEmpty(), "a knob turned is a step" );
    check( p.undo() && same( value( ParamIdE::DISTANCE ), dist ), "undo turns it back" );
    check( p.redo() && same( value( ParamIdE::DISTANCE ), moved ), "redo turns it again" );
    p.setCurrentProgram( 700 );
    const juce::String mod2 = p.modText();
    const float        density = value( ParamIdE::DENSITY );
    check( p.undo() && p.getCurrentProgram() == 0 && p.modText() == mod && same( value( ParamIdE::DISTANCE ), moved ),
           "a preset is one step: undone, the one before is back as it was left, its matrix too" );
    check( p.redo() && p.getCurrentProgram() == 700 && p.modText() == mod2 &&
               same( value( ParamIdE::DENSITY ), density ),
           "and redone" );
    p.editModText( "lfo1>bright:0.25" );
    const juce::String row = p.modText();
    p.editModText( "lfo1>bright:0.5" );
    check( row != mod2 && p.undo() && p.modText() == mod2,
           "a depth dragged is one step, however many values it passes" );
    p.setByHand( ParamIdE::DISTANCE, 0.3f );
    check( p.redoName().isEmpty() && !p.redo(), "a new step ends what could be redone" );
    for ( int i = 0; i < 1000 && p.undo(); ++i )
    {
    }
    check( p.undoName().isEmpty() && p.getCurrentProgram() == 0, "undone to the first, there is nothing more" );
    p.setByHand( ParamIdE::DISTANCE, 0.4f );
    p.glideToPreset( 40, 3.0f );
    check( p.undo() && p.getCurrentProgram() == 0, "a preset glided to is a step" );
    juce::MemoryBlock state;
    p.getStateInformation( state );
    p.setByHand( ParamIdE::DISTANCE, 0.8f );
    p.setStateInformation( state.getData(), static_cast<int>( state.getSize() ) );
    check( p.undoName().isEmpty(), "a host's state is a new beginning" );
}
}   // namespace

/**
 * @brief The test.
 * @return the number of failed checks
 */
int main()
{
    const juce::ScopedJuceInitialiser_GUI gui;
    testUndo();
    const Journey j = testJourney();
    check( j.m_steps.size() == 3, "a journey of three steps that move the key" );
    if ( j.m_steps.size() != 3 ) return g_failed;
    for ( const JourneyStep &s : j.m_steps ) std::printf( "  %s\n", s.m_preset.c_str() );
    Log prog, inst, other;
    if ( !program( j, Instrument.m_seed, prog ) ) return g_failed;   // no card or no library: nothing to compare
    if ( !instrument( j, Instrument.m_seed, static_cast<int>( prog.m_blocks.size() ), inst ) )
    {
        check( false, "the instrument opens where the program does" );
        return g_failed;
    }
    check( prog.m_presets.size() == 3 && prog.m_presets == inst.m_presets, "both play the same presets" );
    check( prog.m_roots == inst.m_roots, "in the same keys" );
    int own = 0;
    for ( size_t k = 1; k < prog.m_presets.size(); ++k )
    {
        ParamValues v;
        presetValues( prog.m_presets[k], v );
        own += static_cast<int>( v[ParamIdE::ROOT] ) == prog.m_roots[k] ? 1 : 0;
    }
    check( own == 0, "none of them the preset's own (the rule of the semitone and the tritone)" );
    int          first = -1;
    const double share = same( prog, inst, first );
    check( share == 1.0 && prog.changes() >= 6,
           "both sound the same notes, voice for voice, in " + std::to_string( 100.0 * share ) + " % of " +
               std::to_string( prog.m_blocks.size() ) + " blocks, " + std::to_string( prog.changes() ) +
               " changes, the first difference at block " + std::to_string( first ) );
    // Second by second: each path draws its own places from the recordings (the least difference in a value parts them),
    // so the seconds differ either way; a wrong gain would lean one way. While both still play nearly the same places the
    // seconds hang together (up to 0.06 dB over the first 25, since the test exists), and their spread says nothing about
    // the mean's error: LevelDb stands beside it (01.01.2027: 0.026 dB with no later second apart was called a fault).
    const size_t second = static_cast<size_t>( DefaultSampleRate ), pairs = prog.m_sound.size() / 2;
    size_t       parted = 0;
    while ( parted < pairs && std::fabs( prog.m_sound[2 * parted] - inst.m_sound[2 * parted] ) < 1e-6f ) ++parted;
    std::printf( "  the samples part after %.2f s of %.2f; dB apart, second by second:",
                 static_cast<double>( parted ) / DefaultSampleRate, static_cast<double>( pairs ) / DefaultSampleRate );
    double sum = 0.0, squares = 0.0;
    int    n = 0;
    for ( size_t at = 0; at + second <= pairs; at += second, ++n )
    {
        const double db = 10.0 * std::log10( ( prog.power( at, at + second ) + 1e-20 ) /
                                             ( inst.power( at, at + second ) + 1e-20 ) );
        std::printf( " %.2f", db );
        sum += db;
        squares += db * db;
    }
    std::printf( "\n" );
    const double mean = sum / std::max( n, 1 );
    const double error = std::sqrt( std::max( squares / std::max( n, 1 ) - mean * mean, 0.0 ) / std::max( n, 1 ) );
    check( std::fabs( mean ) < 3.0 * error + LevelDb && error < 0.5,
           "at the same level (" + std::to_string( mean ) + " dB apart in the mean, its error " + std::to_string( error ) +
               ")" );
    if ( program( j, Instrument.m_seed + 1, other ) )
        check( same( prog, other, first ) < 0.9, "other dice play other notes (the comparison can tell)" );
    std::printf( g_failed ? "\n%d checks failed\n" : "\nall checks passed\n", g_failed );
    return g_failed;
}
