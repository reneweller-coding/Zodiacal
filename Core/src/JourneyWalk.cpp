/**
 * @file JourneyWalk.cpp
 * @brief A journey as the instrument plays it (JourneyWalk.h).
 * @author Rene Weller
 */
#include "granular/JourneyWalk.h"

#include "granular/Engine.h"
#include "granular/Presets.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace granular
{

void JourneyWalk::setNeverAgain( std::vector<std::string> names )
{
    m_never.assign( static_cast<size_t>( numPresets() ), false );
    for ( const std::string &n : names )
        if ( const int i = findPreset( n ); i >= 0 ) m_never[static_cast<size_t>( i )] = true;
    m_player.setSkip( std::move( names ) );
}

void JourneyWalk::start( const Journey &journey, std::uint64_t seed, int step )
{
    m_steps.clear();
    for ( const JourneyStep &s : journey.m_steps ) m_steps.push_back( s.m_preset );
    m_hops = 0;
    m_player.start( journey, seed, step );
}

bool JourneyWalk::advance( double seconds, int root, JourneyMove &move )
{
    JourneyStep step;
    double      glide = 0.0;
    if ( !m_player.advance( seconds, step, glide ) ) return false;
    const bool first = m_hops++ == 0;
    move = JourneyMove();
    move.m_index = m_player.step();
    move.m_glide = glide;
    move.m_preset = findPreset( step.m_preset );
    move.m_step = std::move( step );
    if ( move.m_preset < 0 ) return true;
    ParamValues v;
    presetValues( move.m_preset, v );
    if ( !first ) v[ParamIdE::ROOT] = static_cast<float>( journeyKey( root, static_cast<int>( v[ParamIdE::ROOT] ) ) );
    move.m_sound.set( v, factoryPreset( move.m_preset ).m_mod );
    move.m_guests = guests( move.m_preset, true );
    return true;
}

std::vector<CastGuest> JourneyWalk::guests( int home, bool journey ) const
{
    if ( home < 0 ) return {};
    int       idx[MaxGuests];
    const int n = journey && running() ? journeyCastPool( m_steps, m_player.step(), idx ) : mapCastPool( home, idx );
    int       kept = 0;
    for ( int k = 0; k < n; ++k )
        if ( !neverAgain( idx[k] ) ) idx[kept++] = idx[k];
    return castGuests( home, idx, kept );
}

void playMove( Engine &engine, const JourneyMove &move, bool atOnce )
{
    if ( move.m_preset < 0 ) return;
    if ( !atOnce ) engine.beginGlide( move.m_glide );
    for ( int i = 0; i < NumParams; ++i )
        if ( const auto id = static_cast<ParamIdE>( i ); !keptByPresets( id ) )
            engine.setParam( id, move.m_sound.m_values.m_v[i] );
    engine.setModText( move.m_sound.modText() );
    engine.setCastPool( move.m_guests );
    if ( atOnce ) engine.requestFill();
}

double journeyLength( const Journey &journey, std::uint64_t seed, int passes, const std::vector<std::string> &never )
{
    JourneyPlayer p;
    p.setSkip( never );
    p.start( journey, seed );
    p.setCyclic( passes > 1 );
    const int   steps = p.playedSteps() * std::max( passes, 1 );
    JourneyStep st;
    double      fade = 0.0, total = 0.0;
    if ( !p.advance( 0.0, st, fade ) ) return 0.0;
    for ( int k = 0; k < steps; ++k )
    {   // each step's dwell as the player draws it (its glide in it), the next begun when it is over
        total += p.remaining();
        if ( k + 1 < steps && !p.advance( p.remaining(), st, fade ) ) break;
    }
    return total;
}

JourneyRender::JourneyRender( const Journey &journey, const JourneyRenderSetup &setup, std::string &why )
    : m_engine( std::make_unique<Engine>() ),
      m_seconds( journeyLength( journey, setup.m_seed, setup.m_passes, setup.m_never ) )
{
    if ( !setup.m_cast ) m_engine->setParam( ParamIdE::CAST_ON, 0.0f );
    m_walk.setNeverAgain( setup.m_never );
    m_walk.start( journey, setup.m_seed );
    m_walk.setCyclic( journey.m_cyclic || setup.m_passes > 1 );
    if ( !m_walk.advance( 0.0, 0, m_move ) )
    {
        why = "the journey has no step";
        return;
    }
    if ( !setup.m_recordings.empty() ) m_engine->setRecordings( setup.m_recordings );
    playMove( *m_engine, m_move, true );
    EngineConfig c;
    c.m_maxHostBlock = setup.m_maxBlock;
    c.m_realtimeGpuClass = false;
    c.m_seed = setup.m_seed;
    if ( !m_engine->prepare( c, &why ) ) return;
    m_engine->setRealtime( false );
    if ( !m_engine->waitCorpus( setup.m_loadSeconds ) )
    {
        why = note();
        if ( why.empty() ) why = "the palette did not load: is Noctuary's sample library installed?";
        return;
    }
    m_ok = true;
}

JourneyRender::~JourneyRender() = default;

std::string JourneyRender::note() const
{
    const CorpusStatus s = m_engine->corpusStatus();
    return s.m_state == CorpusStatus::StateE::LOADING ? std::string() : corpusNote( s );
}

bool JourneyRender::render( float *left, float *right, int frames )
{
    const double dt = frames / DefaultSampleRate;
    const int    root = static_cast<int>( std::lround( m_engine->param( ParamIdE::ROOT ) ) );
    JourneyMove  next;
    const bool   began = m_walk.advance( dt, root, next ) && m_time + dt < m_seconds;
    if ( began )
    {
        m_move = std::move( next );
        playMove( *m_engine, m_move, false );
    }
    m_engine->setStay( m_walk.player().stay() );
    m_engine->process( left, right, frames );
    m_time += dt;
    return began;
}

}   // namespace granular
