/**
 * @file Engine.cpp
 * @brief The instrument (Engine.h).
 * @author Rene Weller
 */
#include "granular/Engine.h"

#include "granular/Catalog.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <avrt.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <immintrin.h>

namespace granular
{
namespace
{
constexpr float  VoiceLevel = 0.5f;        ///< a voice's grains at full envelope, before the density's levelling
constexpr float  DropGain = 0.6f;          ///< a drop at Drop Level 1 against a voice
constexpr float  BurstTau = 0.2f;          ///< seconds a burst's excitation lasts
constexpr int    MaxBirthsPerVoice = 1024; ///< births one voice may have in a block
constexpr int    DotsKept = 8192;          ///< grains the panel can be shown
constexpr int    DotsPerBlock = 256;       ///< grains of one block the panel is told about at most
constexpr float  HallPreDelayMs = 25.0f;   ///< the hall's pre-delay
constexpr float  FarDry = 0.12f;           ///< how much of the far grains is heard dry, beside the hall

/**
 * @brief Denormals off while it lives (flush to zero, denormals are zero): the hall's and the echo's tails decay
 *        into numbers the CPU takes a hundred times longer over.
 */
struct NoDenormals
{
    unsigned int m_csr = _mm_getcsr();                        ///< the mode it found
    NoDenormals() { _mm_setcsr( m_csr | 0x8040u ); }          ///< FTZ and DAZ on
    ~NoDenormals() { _mm_setcsr( m_csr ); }                   ///< the mode back
    NoDenormals( const NoDenormals & ) = delete;              ///< one per scope
    NoDenormals &operator=( const NoDenormals & ) = delete;   ///< one per scope
};

/** @brief Registers the calling thread with MMCSS as "Pro Audio" while it lives. */
struct ProAudioThread
{
    HANDLE m_task = nullptr;   ///< the registration, null when it failed

    /** @brief Registers the thread at high priority within Pro Audio. */
    ProAudioThread()
    {
        DWORD index = 0;
        m_task = AvSetMmThreadCharacteristicsW( L"Pro Audio", &index );
        if ( m_task ) AvSetMmThreadPriority( m_task, AVRT_PRIORITY_HIGH );
    }
    ~ProAudioThread()
    {
        if ( m_task ) AvRevertMmThreadCharacteristics( m_task );
    }
    ProAudioThread( const ProAudioThread & ) = delete;              ///< one registration per thread
    ProAudioThread &operator=( const ProAudioThread & ) = delete;   ///< one registration per thread
};

/**
 * @brief The smallest power of two at least x.
 * @param[in] x  a positive number
 * @return the power
 */
std::int64_t nextPow2( std::int64_t x )
{
    std::int64_t p = 1;
    while ( p < x ) p <<= 1;
    return p;
}

/**
 * @brief One step of an Ornstein-Uhlenbeck walk with unit variance.
 * @param[in,out] x     the walk
 * @param[in]     rate  how fast it forgets, Hz
 * @param[in]     dt    seconds
 * @param[in,out] rng   the dice
 */
void walk( float &x, float rate, float dt, Rng &rng )
{
    const float a = std::exp( -rate * dt );
    // a Gaussian from two uniforms (Box-Muller, one half)
    const float u1 = std::max( rng.uniform(), 1e-7f ), u2 = rng.uniform();
    const float g = std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( 6.2831853f * u2 );
    x = a * x + std::sqrt( std::max( 0.0f, 1.0f - a * a ) ) * g;
}

/**
 * @brief The palette's key: what a corpus is made from.
 * @param[in] palette  the palette
 * @param[in] clips    its clip count
 * @param[in] seed     its draw
 * @return the key
 */
std::string corpusKey( int palette, int clips, int seed )
{
    return std::string( PaletteNames[std::clamp( palette, 0, NumPalettes - 1 )] ) + ", " + std::to_string( clips ) +
           " clips, draw " + std::to_string( seed );
}
}   // namespace

long raiseGpuClass()
{
    using SetClassT = long( APIENTRY * )( HANDLE, int );
    HMODULE gdi = GetModuleHandleW( L"gdi32.dll" );
    if ( !gdi ) gdi = LoadLibraryW( L"gdi32.dll" );
    const auto fn = gdi ? reinterpret_cast<SetClassT>( reinterpret_cast<void *>(
                              GetProcAddress( gdi, "D3DKMTSetProcessSchedulingPriorityClass" ) ) )
                        : nullptr;
    return fn ? fn( GetCurrentProcess(), 5 ) : -1;
}

Engine::Engine()
{
    const ParamValues defaults;
    for ( int i = 0; i < NumParams; ++i ) m_params[i].store( defaults.m_v[i] );
    for ( int i = 0; i < NumParams; ++i ) m_played[i].store( paramToNorm( static_cast<ParamIdE>( i ), defaults.m_v[i] ) );
    for ( auto &s : m_sourceView ) s.store( 0.0f );
    m_cur = defaults;
    m_genLive[0].store( 0 );
    m_genLive[1].store( 0 );
    m_loader = std::thread( [this] { loaderLoop(); } );
}

Engine::~Engine()
{
    release();
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_loaderQuit = true;
        m_progress.m_cancel.store( true );
    }
    m_loadCv.notify_all();
    if ( m_loader.joinable() ) m_loader.join();
}

bool Engine::prepare( const EngineConfig &config, std::string *error )
{
    release();
    m_cfg = config;
    GrainConfig g;
    g.sampleRate = config.m_sampleRate;
    g.blockSize = config.m_gpuBlock;
    g.maxGrains = config.m_maxGrains;
    g.maxRequests = config.m_maxRequests;
    g.maxStreams = Streams;
    g.corpusBytes = config.m_corpusBytes;
    if ( config.m_realtimeGpuClass ) raiseGpuClass();
    if ( !m_gpu.open( g, error ) ) return false;
    const int n = config.m_gpuBlock;
    m_latency = static_cast<int>( std::ceil( ( 2.0 * config.m_maxHostBlock + config.m_lookaheadMs * 0.001 * config.m_sampleRate ) /
                                             n ) ) * n;
    const std::int64_t frames = nextPow2( m_latency + 2 * config.m_maxHostBlock + 4 * n );
    m_ring.assign( static_cast<size_t>( frames ) * 2, 0.0f );
    m_ringMask = frames - 1;
    m_renderPos.store( 0 );
    m_outPos.store( 0 );
    m_requests.reserve( static_cast<size_t>( config.m_maxRequests ) );
    m_born.reserve( static_cast<size_t>( config.m_maxRequests ) );
    m_gpuOut.assign( static_cast<size_t>( OutChannels * n ), 0.0f );
    for ( auto &v : m_fx ) v.assign( static_cast<size_t>( n ), 0.0f );
    m_free = {};
    m_lives = {};
    const int slots = m_gpu.config().maxGrains;
    std::vector<int> all( static_cast<size_t>( slots ) );
    for ( int i = 0; i < slots; ++i ) all[static_cast<size_t>( i )] = i;
    m_free = std::priority_queue<int, std::vector<int>, std::greater<int>>( std::greater<int>(), std::move( all ) );
    m_used.assign( static_cast<size_t>( slots ), 0 );
    m_highWater = 0;
    m_genLive[0].store( 0 );
    m_genLive[1].store( 0 );
    m_rng.seed( config.m_seed );
    m_brain.reset( m_rng.fork(), 48 + std::clamp( static_cast<int>( m_cur[ParamIdE::ROOT] ), 0, 11 ) );
    for ( auto &v : m_voices ) v = Voice{};
    for ( float &w : m_globalWalk ) w = 0.0f;
    m_dropUntil = 0.0;
    m_scaleIndex = -1;
    m_rootPc = -1;
    m_mods.reset( config.m_seed );
    for ( auto &voice : m_res )
        for ( auto &r : voice ) r = Resonator{};
    for ( auto &b : m_resOut ) b.assign( static_cast<size_t>( n ), 0.0f );
    m_resIn = m_resPow = m_resMix = 0.0f;
    m_chordHash = 0;
    m_heardDb = -120.0f;
    m_heardBright = m_heardLp = 0.0f;
    m_hall.prepare( config.m_sampleRate );
    m_hall.setMode( 2 );
    m_hall.setSendLowcut( 150.0f );
    m_echo.prepare( config.m_sampleRate );
    m_limiter.prepare( config.m_sampleRate );
    m_limiter.set( -1.0f, 120.0f );
    m_master = dbToGain( m_cur[ParamIdE::MASTER] );
    {
        std::lock_guard<std::mutex> lock( m_dotMutex );
        m_dots.assign( DotsKept, GrainDot{} );
        m_dotHead = 0;
    }
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_library = findLibrary();
        m_readyKey.clear();
        m_wantKey.clear();
        m_corpusInfo.reset();
    }
    m_currentGen.store( -1 );
    m_readyGen.store( -1 );
    m_prepared = true;
    if ( m_realtime ) startWorker();
    return true;
}

void Engine::release()
{
    stopWorker();
    m_gpu.close();
    m_prepared = false;
}

void Engine::setRealtime( bool realtime )
{
    if ( realtime == m_realtime ) return;
    if ( !realtime ) stopWorker();
    m_realtime = realtime;
    if ( m_realtime && m_prepared ) startWorker();
}

int Engine::latencySamples() const
{
    return ( m_realtime ? m_latency : 0 ) + m_limiter.latency();
}

void Engine::setParam( ParamIdE id, float value )
{
    const int i = static_cast<int>( id );
    if ( i < 0 || i >= NumParams ) return;
    m_params[i].store( clampParam( id, value ), std::memory_order_relaxed );
}

float Engine::param( ParamIdE id ) const
{
    const int i = static_cast<int>( id );
    return i >= 0 && i < NumParams ? m_params[i].load( std::memory_order_relaxed ) : 0.0f;
}

void Engine::setParams( const ParamValues &values )
{
    for ( int i = 0; i < NumParams; ++i ) setParam( static_cast<ParamIdE>( i ), values.m_v[i] );
}

/** @brief Starts the worker that renders ahead. */
void Engine::startWorker()
{
    if ( m_worker.joinable() ) return;
    m_running.store( true );
    m_worker = std::thread( [this] { workerLoop(); } );
}

/** @brief Stops the worker. */
void Engine::stopWorker()
{
    if ( !m_worker.joinable() ) return;
    m_running.store( false );
    m_worker.join();
}

/** @brief The worker: keeps the ring filled the latency ahead of what process() has taken. */
void Engine::workerLoop()
{
    ProAudioThread pro;
    HANDLE timer = CreateWaitableTimerExW( nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS );
    const int G = m_cfg.m_gpuBlock;
    while ( m_running.load( std::memory_order_relaxed ) )
    {
        const std::int64_t out = m_outPos.load( std::memory_order_acquire );
        std::int64_t       r = m_renderPos.load( std::memory_order_relaxed );
        if ( r < out )
        {
            r = out;
            m_renderPos.store( r, std::memory_order_release );
        }
        if ( r + G <= out + m_latency )
        {
            renderBlock();
            continue;
        }
        if ( timer )
        {
            LARGE_INTEGER due;
            due.QuadPart = -5000;   // 0.5 ms
            if ( SetWaitableTimerEx( timer, &due, 0, nullptr, nullptr, nullptr, 0 ) )
            {
                WaitForSingleObject( timer, 5 );
                continue;
            }
        }
        Sleep( 1 );
    }
    if ( timer ) CloseHandle( timer );
}

std::int64_t Engine::stampFor( int offset ) const
{
    return m_outPos.load( std::memory_order_relaxed ) + std::max( 0, offset ) + ( m_realtime ? m_latency : 0 );
}

void Engine::noteOn( int note, float velocity, int offset )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 0, note, std::clamp( velocity, 0.0f, 1.0f ), stampFor( offset ) };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::noteOff( int note, int offset )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 1, note, 0.0f, stampFor( offset ) };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::allNotesOff()
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 2, 0, 0.0f, stampFor( 0 ) };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::panic()
{
    m_panicAsked.store( true );
}

void Engine::process( float *L, float *R, int n )
{
    if ( !m_prepared )
    {
        std::fill( L, L + n, 0.0f );
        std::fill( R, R + n, 0.0f );
        return;
    }
    for ( int done = 0; done < n; )
    {
        const int          len = std::min( n - done, m_cfg.m_maxHostBlock );
        const std::int64_t out = m_outPos.load( std::memory_order_relaxed );
        if ( !m_realtime )
            while ( m_renderPos.load( std::memory_order_relaxed ) < out + len ) renderBlock();
        const std::int64_t have = m_renderPos.load( std::memory_order_acquire ) - out;
        const int          take = static_cast<int>( std::clamp<std::int64_t>( have, 0, len ) );
        for ( int i = 0; i < take; ++i )
        {
            const size_t at = static_cast<size_t>( ( out + i ) & m_ringMask ) * 2;
            L[done + i] = m_ring[at];
            R[done + i] = m_ring[at + 1];
        }
        if ( take < len )
        {
            std::fill( L + done + take, L + done + len, 0.0f );
            std::fill( R + done + take, R + done + len, 0.0f );
            m_underruns.fetch_add( 1, std::memory_order_relaxed );
        }
        m_outPos.store( out + len, std::memory_order_release );
        done += len;
    }
}

/**
 * @brief Applies the events due before a timeline sample.
 * @param[in] until  the first sample after this block
 */
void Engine::applyEvents( std::int64_t until )
{
    std::uint32_t       tail = m_qTail.load( std::memory_order_relaxed );
    const std::uint32_t head = m_qHead.load( std::memory_order_acquire );
    while ( tail != head && m_pending.size() < QueueSize ) m_pending.push_back( m_queue[tail++ & ( QueueSize - 1 )] );
    m_qTail.store( tail, std::memory_order_release );
    size_t keep = 0;
    for ( size_t i = 0; i < m_pending.size(); ++i )
    {
        const Event &e = m_pending[i];
        if ( e.m_stamp >= until )
        {
            m_pending[keep++] = e;
            continue;
        }
        if ( e.m_type == 0 )
            startVoice( e.m_note, e.m_vel, 0 );
        else if ( e.m_type == 1 )
            stopVoice( e.m_note, 0 );
        else
            for ( auto &v : m_voices )
                if ( v.m_note >= 0 && v.m_source == 0 ) v.m_releasing = true;
    }
    m_pending.resize( keep );
}

/**
 * @brief Starts a voice: a free one, else the quietest releasing one, else the oldest.
 * @param[in] note    MIDI note
 * @param[in] vel     velocity
 * @param[in] source  0 played, 1 the conductor
 */
void Engine::startVoice( int note, float vel, int source )
{
    int best = -1;
    for ( int i = 0; i < MaxVoices && best < 0; ++i )
        if ( m_voices[i].m_note < 0 ) best = i;
    if ( best < 0 )
    {
        float quietest = 2.0f;
        for ( int i = 0; i < MaxVoices; ++i )
            if ( m_voices[i].m_releasing && m_voices[i].m_env < quietest )
            {
                quietest = m_voices[i].m_env;
                best = i;
            }
    }
    if ( best < 0 )
    {
        std::uint32_t oldest = ~0u;
        for ( int i = 0; i < MaxVoices; ++i )
            if ( m_voices[i].m_age < oldest )
            {
                oldest = m_voices[i].m_age;
                best = i;
            }
    }
    bool silent = true;
    for ( const auto &o : m_voices )
        if ( o.m_note >= 0 ) silent = false;
    m_phraseStart = m_phraseStart || silent;
    m_lastVelocity = vel;
    Voice &v = m_voices[best];
    v = Voice{};
    v.m_note = note;
    v.m_source = source;
    v.m_vel = vel;
    v.m_age = ++m_voiceClock;
    // low notes near the middle, high ones wider
    const float spread = std::clamp( ( note - 36 ) / 48.0f, 0.15f, 1.0f );
    v.m_pan = spread * m_rng.bipolar() * 0.6f;
    v.m_untilNext = m_rng.uniform() * m_cfg.m_gpuBlock;
    for ( float &w : v.m_walk ) w = m_rng.bipolar();
}

/**
 * @brief Lets go of a voice.
 * @param[in] note    MIDI note
 * @param[in] source  0 played, 1 the conductor
 */
void Engine::stopVoice( int note, int source )
{
    for ( auto &v : m_voices )
        if ( v.m_note == note && v.m_source == source && !v.m_releasing ) v.m_releasing = true;
}

/** @brief Remakes the scale when Scale or Root changed. */
void Engine::refreshTuning()
{
    const int scale = static_cast<int>( m_cur[ParamIdE::SCALE] );
    const int root = static_cast<int>( m_cur[ParamIdE::ROOT] );
    if ( scale == m_scaleIndex && root == m_rootPc ) return;
    m_scaleIndex = scale;
    m_rootPc = root;
    if ( !makeBuiltinScale( scale, m_scale ) ) makeBuiltinScale( 0, m_scale );
}

float Engine::centsOf( int note ) const
{
    const double f = scaleFrequency( m_scale, note, 60 + m_rootPc, 440.0 );
    const double et = 440.0 * std::pow( 2.0, ( note - 69 ) / 12.0 );
    return f > 0.0 ? static_cast<float>( 1200.0 * std::log2( f / et ) ) : 0.0f;
}

/** @brief Asks the loader for the corpus the parameters name, when it differs from the one asked for. */
void Engine::requestCorpus()
{
    const int palette = static_cast<int>( param( ParamIdE::PALETTE ) );
    const int clips = static_cast<int>( param( ParamIdE::PALETTE_CLIPS ) );
    const int seed = static_cast<int>( param( ParamIdE::PALETTE_SEED ) );
    const std::string key = corpusKey( palette, clips, seed );
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        if ( m_external || key == m_wantKey ) return;
        m_wantKey = key;
        m_wantPalette = palette;
        m_wantClips = clips;
        m_wantSeed = seed;
        if ( !m_loadingKey.empty() && m_loadingKey != key ) m_progress.m_cancel.store( true );
    }
    m_loadCv.notify_all();
}

/** @brief The loader: reads the corpus asked for and uploads it into the generation no grain reads. */
void Engine::loaderLoop()
{
    for ( ;; )
    {
        int         palette = 0, clips = 0, seed = 0;
        std::string key, library;
        {
            std::unique_lock<std::mutex> lock( m_loadMutex );
            m_loadCv.wait( lock, [this] { return m_loaderQuit || ( !m_wantKey.empty() && m_wantKey != m_readyKey ); } );
            if ( m_loaderQuit ) return;
            key = m_wantKey;
            palette = m_wantPalette;
            clips = m_wantClips;
            seed = m_wantSeed;
            library = m_library;
            m_loadingKey = key;
            m_progress.m_cancel.store( false );
        }
        if ( library.empty() )
        {
            m_loadFailed.store( true );
            std::unique_lock<std::mutex> lock( m_loadMutex );
            m_loadingKey.clear();
            m_readyKey = key;   // nothing to load; do not ask again
            continue;
        }
        const std::vector<int> picked = paletteClips( palette, clips, static_cast<std::uint32_t>( seed ) );
        CorpusData corpus = loadCorpus( picked, library, key, &m_progress, m_cfg.m_loaderThreads,
                                        static_cast<std::uint32_t>( seed ), ClipSeconds );
        {
            std::lock_guard<std::mutex> lock( m_loadMutex );
            if ( m_loaderQuit ) return;
            if ( m_progress.m_cancel.load() || m_wantKey != key )
            {
                m_loadingKey.clear();
                continue;   // a newer palette was asked for meanwhile
            }
        }
        // trim to what the card holds
        const size_t cap = m_cfg.m_corpusBytes / sizeof( std::int16_t );
        while ( corpus.m_audio.size() > cap && !corpus.m_clips.empty() )
        {
            const CorpusClip &last = corpus.m_clips.back();
            corpus.m_audio.resize( static_cast<size_t>( last.m_offset ) * 2 );
            corpus.m_units.resize( static_cast<size_t>( last.m_firstUnit ) );
            corpus.m_unitDb.resize( static_cast<size_t>( last.m_firstUnit ) );
            corpus.m_clips.pop_back();
        }
        if ( !m_prepared || corpus.m_units.empty() )
        {
            m_loadFailed.store( corpus.m_units.empty() );
            std::lock_guard<std::mutex> lock( m_loadMutex );
            m_loadingKey.clear();
            m_readyKey = key;
            continue;
        }
        // the generation no grain reads (nor will: one filled before and not taken yet counts as playing): wait for
        // its last grains to end
        int cur = m_readyGen.load();
        if ( cur < 0 ) cur = m_currentGen.load();
        const int target = cur == 0 ? 1 : 0;
        m_loaderWaits.store( true );
        for ( int waited = 0; m_genLive[target].load() > 0 && waited < 20000; ++waited ) Sleep( 1 );
        m_loaderWaits.store( false );
        std::string error;
        if ( !m_gpu.isOpen() || !m_gpu.upload( corpus, target, &error ) )
        {
            m_loadFailed.store( true );
            std::lock_guard<std::mutex> lock( m_loadMutex );
            m_loadingKey.clear();
            m_readyKey = key;
            continue;
        }
        auto info = std::make_shared<CorpusData>();
        info->m_clips = std::move( corpus.m_clips );
        info->m_units = std::move( corpus.m_units );
        info->m_unitDb = std::move( corpus.m_unitDb );
        info->m_key = key;
        info->m_failed = corpus.m_failed;
        {
            std::lock_guard<std::mutex> lock( m_loadMutex );
            m_corpusInfo = std::move( info );
            m_corpusVersion.fetch_add( 1 );
            m_loadingKey.clear();
            m_readyKey = key;
        }
        m_loadFailed.store( false );
        m_readyGen.store( target );
        m_loadCv.notify_all();
    }
}

bool Engine::waitCorpus( double seconds )
{
    requestCorpus();
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds( static_cast<int>( seconds * 1000 ) );
    for ( ;; )
    {
        {
            std::unique_lock<std::mutex> lock( m_loadMutex );
            if ( m_external || ( m_readyKey == m_wantKey && m_loadingKey.empty() ) )
                return m_external || m_readyGen.load() >= 0 || m_currentGen.load() >= 0;
            m_loadCv.wait_for( lock, std::chrono::milliseconds( 50 ) );
        }
        if ( std::chrono::steady_clock::now() > end ) return false;
    }
}

bool Engine::useCorpus( CorpusData &&corpus )
{
    if ( !m_prepared ) return false;
    if ( corpus.m_units.empty() )
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_external = false;
        m_wantKey.clear();
        m_readyKey.clear();
        return true;
    }
    const int cur = m_currentGen.load();
    const int target = cur == 0 ? 1 : 0;
    for ( int waited = 0; m_genLive[target].load() > 0 && waited < 20000; ++waited ) Sleep( 1 );
    if ( !m_gpu.upload( corpus, target, nullptr ) ) return false;
    auto info = std::make_shared<CorpusData>();
    info->m_clips = std::move( corpus.m_clips );
    info->m_units = std::move( corpus.m_units );
    info->m_unitDb = std::move( corpus.m_unitDb );
    info->m_key = corpus.m_key.empty() ? std::string( "made in memory" ) : corpus.m_key;
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_external = true;
        m_corpusInfo = std::move( info );
        m_corpusVersion.fetch_add( 1 );
        m_readyKey = m_wantKey;
    }
    m_readyGen.store( target );
    if ( !m_realtime ) m_currentGen.store( target );
    return true;
}

CorpusStatus Engine::corpusStatus() const
{
    CorpusStatus s;
    std::lock_guard<std::mutex> lock( m_loadMutex );
    s.m_library = m_library;
    if ( m_corpusInfo )
    {
        s.m_clips = static_cast<int>( m_corpusInfo->m_clips.size() );
        s.m_units = static_cast<int>( m_corpusInfo->m_units.size() );
        s.m_seconds = m_corpusInfo->seconds();
        s.m_failed = m_corpusInfo->m_failed;
        s.m_key = m_corpusInfo->m_key;
    }
    if ( !m_loadingKey.empty() )
    {
        s.m_state = CorpusStatus::StateE::LOADING;
        s.m_done = m_progress.m_done.load();
        s.m_total = m_progress.m_total.load();
    }
    else if ( m_library.empty() && !m_external )
        s.m_state = CorpusStatus::StateE::NO_LIBRARY;
    else if ( m_corpusInfo )
        s.m_state = CorpusStatus::StateE::READY;
    return s;
}

bool Engine::corpusMap( CorpusMap &out ) const
{
    std::shared_ptr<const CorpusData> info;
    std::uint64_t                     version;
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        info = m_corpusInfo;
        version = m_corpusVersion.load();
    }
    if ( version == out.m_version ) return false;
    out = CorpusMap{};
    out.m_version = version;
    if ( !info ) return true;
    const size_t n = info->m_units.size();
    out.m_bright.resize( n );
    out.m_noise.resize( n );
    out.m_category.resize( n );
    out.m_clipOf.resize( n );
    for ( size_t i = 0; i < n; ++i )
    {
        const CorpusUnit &u = info->m_units[i];
        out.m_bright[i] = ( u.m_flags & UNIT_SILENT ) ? -1.0f : u.m_bright;   // the map leaves them out
        out.m_noise[i] = u.m_noise;
        out.m_clipOf[i] = u.m_clip;
        out.m_category[i] = u.m_clip >= 0 && u.m_clip < static_cast<int>( info->m_clips.size() )
                                ? info->m_clips[static_cast<size_t>( u.m_clip )].m_category
                                : -1;
    }
    for ( const CorpusClip &c : info->m_clips ) out.m_clipNames.push_back( c.m_name );
    return true;
}

double Engine::grainDots( std::vector<GrainDot> &out, double since ) const
{
    std::lock_guard<std::mutex> lock( m_dotMutex );
    for ( size_t k = 0; k < m_dots.size(); ++k )
    {
        const GrainDot &d = m_dots[( m_dotHead + k ) % m_dots.size()];
        if ( d.m_length > 0.0f && d.m_born > since ) out.push_back( d );
    }
    return m_nowView.load();
}

EngineStats Engine::stats() const
{
    EngineStats s;
    s.m_live = m_liveView.load();
    s.m_birthsPerSecond = m_birthRate.load();
    s.m_gpuMs = m_gpuMs.load();
    s.m_underruns = m_underruns.load();
    s.m_dropped = m_dropped.load();
    int voices = 0;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 ) ++voices;
    s.m_voices = voices;
    return s;
}

int Engine::sounding( int *notes, float *gains ) const
{
    int n = 0;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 && n < MaxVoices )
        {
            notes[n] = v.m_note;
            gains[n] = v.m_env;
            ++n;
        }
    return n;
}

/**
 * @brief Frees the slots of the grains that have ended.
 * @param[in] now  the timeline sample this block starts at
 */
void Engine::freeLives( std::int64_t now )
{
    while ( !m_lives.empty() && m_lives.top().m_end <= now )
    {
        const Life l = m_lives.top();
        m_lives.pop();
        m_used[static_cast<size_t>( l.m_slot )] = 0;
        m_free.push( l.m_slot );
        m_genLive[l.m_gen].fetch_sub( 1, std::memory_order_relaxed );
    }
    while ( m_highWater > 0 && !m_used[static_cast<size_t>( m_highWater - 1 )] ) --m_highWater;
}

/** @brief Takes the lowest free slot. @return the slot, -1 when none is free */
int Engine::takeSlot()
{
    if ( m_free.empty() ) return -1;
    const int s = m_free.top();
    m_free.pop();
    m_used[static_cast<size_t>( s )] = 1;
    m_highWater = std::max( m_highWater, s + 1 );
    return s;
}

/** @brief The chord sounding: the voices' pitch classes weighted by their envelopes. */
void Engine::buildChord()
{
    std::fill( std::begin( m_chord ), std::end( m_chord ), 0.0f );
    float top = 0.0f;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 )
        {
            float &c = m_chord[( ( v.m_note % 12 ) + 12 ) % 12];
            c += std::max( v.m_env, 0.05f );
            top = std::max( top, c );
        }
    if ( top <= 0.0f )
    {   // nothing sounds: the root's triad of the scale's key
        m_chord[m_rootPc] = 1.0f;
        m_chord[( m_rootPc + 7 ) % 12] = 0.6f;
        return;
    }
    for ( float &c : m_chord ) c /= top;
    std::uint32_t h = 2166136261u;
    for ( float c : m_chord ) h = ( h ^ static_cast<std::uint32_t>( c > 0.3f ? 1 : 0 ) ) * 16777619u;
    if ( h != m_chordHash ) m_chordChanged = true;
    m_chordHash = h;
}

/**
 * @brief The pitch-class template a voice's grains should fit.
 * @param[in]  note        the voice's note
 * @param[in]  chordShare  0 its own note (with a little of its fifth) .. 1 the whole chord
 * @param[out] out         receives 12 weights, unit length
 */
void Engine::makeTemplate( int note, float chordShare, float *out ) const
{
    const int pc = ( ( note % 12 ) + 12 ) % 12;
    float     own[12] = {};
    own[pc] = 1.0f;
    own[( pc + 7 ) % 12] = 0.25f;
    double norm = 0.0;
    for ( int k = 0; k < 12; ++k )
    {
        out[k] = ( 1.0f - chordShare ) * own[k] + chordShare * m_chord[k];
        norm += static_cast<double>( out[k] ) * out[k];
    }
    const float inv = norm > 0.0 ? static_cast<float>( 1.0 / std::sqrt( norm ) ) : 0.0f;
    for ( int k = 0; k < 12; ++k ) out[k] *= inv;
}

/**
 * @brief Adds a birth to the block and notes it for the panel.
 * @param[in] r       the request (its slot taken here)
 * @param[in] gen     the generation it chooses from
 * @param[in] voice   its voice, DropStream for a drop
 * @param[in] pan     its place
 * @param[in] centre  the note it sounds near
 * @param[in] length  its length, seconds
 * @param[in] gain    its level
 */
void Engine::pushRequest( const GrainRequest &r, int gen, int voice, float pan, float centre, float length, float gain )
{
    if ( static_cast<int>( m_requests.size() ) >= m_cfg.m_maxRequests )
    {
        m_dropped.fetch_add( 1, std::memory_order_relaxed );
        return;
    }
    const int slot = takeSlot();
    if ( slot < 0 )
    {
        m_dropped.fetch_add( 1, std::memory_order_relaxed );
        return;
    }
    GrainRequest q = r;
    q.m_slot = slot;
    m_requests.push_back( q );
    const std::int64_t now = m_renderPos.load( std::memory_order_relaxed );
    m_lives.push( { now + q.m_onsetSample + static_cast<std::int64_t>( q.m_length ) + m_cfg.m_gpuBlock, slot, gen } );
    m_genLive[gen].fetch_add( 1, std::memory_order_relaxed );
    GrainDot d;
    d.m_pan = pan;
    d.m_pitch = centre;
    d.m_length = length;
    d.m_gain = gain;
    d.m_far = q.m_far;
    d.m_born = static_cast<double>( now + q.m_onsetSample ) / m_cfg.m_sampleRate;
    d.m_voice = voice;
    m_born.push_back( d );
}

/**
 * @brief Moves a voice by a block and schedules its grains' births in it.
 * @param[in]     index  the voice's index (its stream on the GPU)
 * @param[in,out] v      the voice
 * @param[in]     n      samples in the block
 * @param[in]     dt     seconds in the block
 */
void Engine::scheduleVoice( int index, Voice &v, int n, double dt )
{
    const ParamValues &p = m_cur;
    const float        fdt = static_cast<float>( dt );
    // the envelope: linear rise, exponential fall (-60 dB over Release)
    if ( v.m_releasing )
        v.m_env *= std::exp( -6.9f * fdt / std::max( p[ParamIdE::RELEASE], 0.01f ) );
    else
        v.m_env = std::min( 1.0f, v.m_env + fdt / std::max( p[ParamIdE::ATTACK], 0.005f ) );
    if ( v.m_releasing && v.m_env < 0.001f )
    {
        v.m_note = -1;
        return;
    }
    // the swarm: the voice's own walk, half shared with every voice
    const float swarm = p[ParamIdE::SWARM], rate = p[ParamIdE::SWARM_RATE];
    for ( float &w : v.m_walk ) walk( w, rate, fdt, m_rng );
    float sw[4];
    for ( int k = 0; k < 4; ++k ) sw[k] = 0.7071f * ( v.m_walk[k] + m_globalWalk[k] );
    const float panOff = swarm * 0.8f * sw[0];
    const float brightOff = swarm * 0.25f * sw[1];
    const float centsOff = swarm * 40.0f * sw[2];
    const float densFactor = std::exp( swarm * 0.7f * sw[3] );

    const float density = p[ParamIdE::DENSITY] * densFactor * std::max( v.m_env, 0.05f );
    const float length = p[ParamIdE::LENGTH];
    const float overlap = std::max( 1.0f, p[ParamIdE::DENSITY] * densFactor * length );
    const float velGain = 1.0f - p[ParamIdE::VELOCITY] + p[ParamIdE::VELOCITY] * v.m_vel;
    const float level = VoiceLevel * velGain * std::sqrt( v.m_env ) / std::sqrt( overlap );

    float tmpl[12];
    makeTemplate( v.m_note, p[ParamIdE::CHORD], tmpl );
    std::uint32_t h = 2166136261u;
    for ( float t : tmpl ) h = ( h ^ static_cast<std::uint32_t>( std::lround( t * 64.0f ) ) ) * 16777619u;
    const bool newChord = h != v.m_tmplHash;
    v.m_tmplHash = h;

    const float pulse = p[ParamIdE::PULSE];
    const float branch = 0.9f * p[ParamIdE::BURST];
    const float base = density * ( 1.0f - branch );
    const float fs = static_cast<float>( m_cfg.m_sampleRate );
    const int   gen = m_currentGen.load( std::memory_order_relaxed );
    const float tune = centsOf( v.m_note );
    const std::int64_t blockStart = m_renderPos.load( std::memory_order_relaxed );
    double             t = v.m_untilNext;
    int                births = 0;
    const size_t       firstRequest = m_requests.size();
    while ( t < n && births < MaxBirthsPerVoice )
    {
        const int onset = static_cast<int>( t );
        ++births;
        GrainRequest r{};
        std::memcpy( r.m_template, tmpl, sizeof( tmpl ) );
        const float octaveDraw = m_rng.uniform();
        const float oct = octaveDraw < p[ParamIdE::OCTAVES] * 0.35f   ? 12.0f
                          : octaveDraw < p[ParamIdE::OCTAVES] * 0.5f ? -12.0f
                                                                     : 0.0f;
        r.m_centre = static_cast<float>( v.m_note ) + oct;
        r.m_harmony = p[ParamIdE::HARMONY];
        r.m_shift = p[ParamIdE::SHIFT];
        r.m_bright = std::clamp( p[ParamIdE::BRIGHT] + brightOff + 0.05f * m_rng.bipolar(), 0.0f, 1.0f );
        r.m_noise = p[ParamIdE::NOISE];
        r.m_onset = 0.0f;
        r.m_onsetWeight = 0.0f;
        r.m_focus = p[ParamIdE::FOCUS];
        const float variety = p[ParamIdE::VARIETY];
        r.m_temperature = 0.005f + 0.25f * variety * variety;
        // a Gaussian detune from two uniforms
        const float u1 = std::max( m_rng.uniform(), 1e-7f ), u2 = m_rng.uniform();
        const float g = std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( 6.2831853f * u2 );
        r.m_cents = tune + centsOff + p[ParamIdE::DETUNE] * g;
        const float len = length * std::exp( p[ParamIdE::LENGTH_JITTER] * 0.7f * m_rng.bipolar() );
        r.m_length = std::max( 16.0f, len * fs );
        const float pan = std::clamp(
            v.m_pan + panOff + p[ParamIdE::WIDTH] * ( 1.0f - 0.6f * swarm ) * m_rng.bipolar(), -1.0f, 1.0f );
        const float theta = ( pan + 1.0f ) * 0.78539816f;
        const float gain = level;
        r.m_gainL = std::cos( theta ) * 1.41421356f * gain;
        r.m_gainR = std::sin( theta ) * 1.41421356f * gain;
        r.m_far = std::clamp( p[ParamIdE::DISTANCE] + 0.15f * m_rng.bipolar(), 0.0f, 1.0f );
        r.m_shape = p[ParamIdE::SHAPE];
        r.m_flat = p[ParamIdE::FLAT];
        r.m_sourceWidth = p[ParamIdE::SOURCE_WIDTH];
        r.m_spray = p[ParamIdE::SPRAY];
        r.m_stream = index;
        r.m_onsetSample = onset;
        r.m_seed = static_cast<std::uint32_t>( m_rng.next() );
        r.m_flags = 0;
        if ( m_rng.uniform() < p[ParamIdE::REVERSE] ) r.m_flags |= REQ_REVERSE;
        if ( m_rng.uniform() < p[ParamIdE::REGISTER] )
            r.m_flags |= REQ_OCTAVE;   // the kernel moves it to the centre's octave, the drawn octave included
        else
            r.m_cents += 100.0f * oct;   // it keeps its own octave, and the drawn octave moves it
        // a follower reads on from its voice's anchor; the first grain and the first after a new chord choose
        if ( v.m_anchor >= 0 && !( newChord && births == 1 ) && m_rng.uniform() < p[ParamIdE::COHERENCE] )
            r.m_flags |= REQ_FOLLOW;
        pushRequest( r, gen, index, pan, r.m_centre, len, gain );
        // the next birth: Poisson to an even pulse, lifted by the burst's excitation
        v.m_excite += branch / BurstTau;
        const float rateNow = std::max( 1e-3f, base + v.m_excite );
        const float e = -std::log( std::max( m_rng.uniform(), 1e-7f ) );
        const double gap = ( ( 1.0f - pulse ) * e + pulse ) / rateNow * fs;
        v.m_excite *= std::exp( -static_cast<float>( gap / fs ) / BurstTau );
        t += std::max( gap, 1.0 );
    }
    if ( t < n ) t = n;   // too many births: the rest of this block is skipped
    v.m_untilNext = t - n;
    // the anchor: the voice's last chosen grain of this block; the followers read on from it (Grains.h)
    for ( size_t i = m_requests.size(); i-- > firstRequest; )
        if ( !( m_requests[i].m_flags & REQ_FOLLOW ) )
        {
            m_requests[i].m_flags |= REQ_ANCHOR;
            v.m_anchor = blockStart + m_requests[i].m_onsetSample;
            break;
        }
    for ( size_t i = firstRequest; i < m_requests.size(); ++i )
        if ( m_requests[i].m_flags & REQ_FOLLOW )
            m_requests[i].m_scan =
                static_cast<float>( blockStart + m_requests[i].m_onsetSample - v.m_anchor ) / fs * p[ParamIdE::SCAN];
    if ( births == 0 ) v.m_excite *= std::exp( -fdt / BurstTau );
}

/**
 * @brief Schedules the drops of a block: single long grains, struck, on the chord, heard as events.
 * @param[in] n  samples in the block
 */
void Engine::scheduleDrops( int n )
{
    const ParamValues &p = m_cur;
    const float        perMinute = p[ParamIdE::DROPS];
    if ( perMinute <= 0.0f || p[ParamIdE::DROP_LEVEL] <= 0.0f )
    {
        m_dropUntil = 0.0;
        return;
    }
    const float fs = static_cast<float>( m_cfg.m_sampleRate );
    if ( m_dropUntil <= 0.0 ) m_dropUntil = -std::log( std::max( m_rng.uniform(), 1e-7f ) ) * 60.0 / perMinute * fs;
    m_dropUntil -= n;
    if ( m_dropUntil > 0.0 ) return;
    const int onset = std::clamp( static_cast<int>( n + m_dropUntil ), 0, n - 1 );
    m_dropUntil = -std::log( std::max( m_rng.uniform(), 1e-7f ) ) * 60.0 / perMinute * fs;
    // a chord tone above the conductor's root
    int tones[12], count = 0;
    for ( int k = 0; k < 12; ++k )
        if ( m_chord[k] > 0.3f ) tones[count++] = k;
    const int root = m_brain.root();
    const int pc = count > 0 ? tones[m_rng.next() % static_cast<std::uint64_t>( count )] : m_rootPc;
    int       note = root + static_cast<int>( p[ParamIdE::DROP_HEIGHT] );
    note += ( ( pc - note ) % 12 + 12 ) % 12;
    GrainRequest r{};
    makeTemplate( note, 0.3f, r.m_template );
    r.m_centre = static_cast<float>( note );
    r.m_harmony = 0.9f;
    r.m_shift = std::max( 3.0f, p[ParamIdE::SHIFT] );
    r.m_bright = std::clamp( p[ParamIdE::BRIGHT] + 0.15f, 0.0f, 1.0f );
    r.m_noise = std::min( p[ParamIdE::NOISE], 0.3f );
    r.m_onset = 1.0f;
    r.m_onsetWeight = 1.5f;
    r.m_focus = 0.3f;
    r.m_temperature = 0.03f;
    r.m_cents = centsOf( note );
    const float len = p[ParamIdE::DROP_LENGTH] * std::exp( 0.3f * m_rng.bipolar() );
    r.m_length = len * fs;
    const float pan = 0.85f * m_rng.bipolar();
    const float theta = ( pan + 1.0f ) * 0.78539816f;
    const float gain = DropGain * p[ParamIdE::DROP_LEVEL];
    r.m_gainL = std::cos( theta ) * 1.41421356f * gain;
    r.m_gainR = std::sin( theta ) * 1.41421356f * gain;
    r.m_far = std::clamp( 0.35f + 0.5f * p[ParamIdE::DISTANCE], 0.0f, 1.0f );
    r.m_shape = -0.85f;
    r.m_flat = 0.05f;
    r.m_sourceWidth = 0.8f;
    r.m_spray = 0.0f;
    r.m_stream = DropStream;
    r.m_onsetSample = onset;
    r.m_seed = static_cast<std::uint32_t>( m_rng.next() );
    r.m_flags = REQ_OCTAVE;
    pushRequest( r, m_currentGen.load( std::memory_order_relaxed ), DropStream, pan, r.m_centre, len, gain );
}

void Engine::setModText( const std::string &text )
{
    std::lock_guard<std::mutex> lock( m_modMutex );
    m_modPending = text;
    m_modText = text;
    m_modDirty.store( true, std::memory_order_release );
}

std::string Engine::modText() const
{
    std::lock_guard<std::mutex> lock( m_modMutex );
    return m_modText;
}

float Engine::playedNorm( ParamIdE id ) const
{
    const int i = static_cast<int>( id );
    return i >= 0 && i < NumParams ? m_played[i].load( std::memory_order_relaxed ) : 0.0f;
}

float Engine::sourceValue( ModSourceE s ) const
{
    const int i = static_cast<int>( s );
    return i >= 0 && i < NumModSources ? m_sourceView[i].load( std::memory_order_relaxed ) : 0.0f;
}

/**
 * @brief Moves the sources by a block and lays the matrix over the parameters this block reads (m_cur).
 * @param[in] dt  seconds in the block
 */
void Engine::modulate( float dt )
{
    if ( m_modDirty.load( std::memory_order_acquire ) )
    {
        std::unique_lock<std::mutex> lock( m_modMutex, std::try_to_lock );
        if ( lock.owns_lock() )
        {
            modRowsFromText( m_modPending, m_rows, ModRows );
            m_modDirty.store( false, std::memory_order_relaxed );
        }
    }
    const ParamValues &p = m_cur;
    ModInputs          in;
    for ( int i = 0; i < 4; ++i )
    {
        in.m_lfoShape[i] = static_cast<int>( p.m_v[static_cast<int>( ParamIdE::LFO1_SHAPE ) + 2 * i] );
        in.m_lfoRate[i] = p.m_v[static_cast<int>( ParamIdE::LFO1_RATE ) + 2 * i];
        in.m_macro[i] = p.m_v[static_cast<int>( ParamIdE::MACRO1 ) + i];
    }
    for ( int e = 0; e < 2; ++e )
    {
        in.m_envShape[e] = static_cast<int>( p.m_v[static_cast<int>( ParamIdE::ENV1_SHAPE ) + 2 * e] );
        in.m_envRate[e] = p.m_v[static_cast<int>( ParamIdE::ENV1_RATE ) + 2 * e];
    }
    in.m_wheel = m_wheel.load( std::memory_order_relaxed );
    in.m_pressure = m_pressure.load( std::memory_order_relaxed );
    in.m_velocity = m_lastVelocity;
    in.m_phraseStart = m_phraseStart;
    m_phraseStart = false;
    in.m_chaosPeriod = p[ParamIdE::CHAOS_PERIOD];
    in.m_coupling = p[ParamIdE::COUPLING];
    in.m_chordFade = p[ParamIdE::CHORD_FADE];
    in.m_excitation = static_cast<float>( m_brain.excitation() );
    in.m_rootAge = static_cast<float>( m_brain.rootAgeSeconds() );
    in.m_chordChanged = m_chordChanged;
    m_chordChanged = false;
    float loudest = 0.0f;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 && v.m_env > loudest )
        {
            loudest = v.m_env;
            in.m_note = std::clamp( ( v.m_note - 24 ) / 84.0f, 0.0f, 1.0f );
        }
    in.m_births = m_birthRate.load( std::memory_order_relaxed );
    in.m_heardDb = m_heardDb;
    in.m_heardBright = m_heardBright;
    m_mods.advance( dt, in );
    for ( int s = 0; s < NumModSources; ++s )
        m_sourceView[s].store( m_mods.value( static_cast<ModSourceE>( s ) ), std::memory_order_relaxed );

    // the matrix: depth times the source (times the via, 0 .. 1) on the target's normalised axis
    float norm[NumParams];
    bool  moved[NumParams] = {};
    for ( const ModRow &r : m_rows )
    {
        if ( r.m_source == ModSourceE::OFF || r.m_target < 0 || r.m_target >= NumParams || r.m_depth == 0.0f ) continue;
        const ParamIdE id = static_cast<ParamIdE>( r.m_target );
        if ( !moved[r.m_target] )
        {
            norm[r.m_target] = paramToNorm( id, m_cur[id] );
            moved[r.m_target] = true;
        }
        float v = m_mods.value( r.m_source );
        if ( r.m_via != ModSourceE::OFF )
        {
            const float w = m_mods.value( r.m_via );
            v *= std::clamp( isUnipolarSource( r.m_via ) ? w : 0.5f * ( w + 1.0f ), 0.0f, 1.0f );
        }
        norm[r.m_target] += r.m_depth * v;
    }
    for ( int i = 0; i < NumParams; ++i )
    {
        const ParamIdE id = static_cast<ParamIdE>( i );
        if ( moved[i] ) m_cur.m_v[i] = clampParam( id, paramFromNorm( id, norm[i] ) );
        m_played[i].store( paramToNorm( id, m_cur.m_v[i] ), std::memory_order_relaxed );
    }
}

/**
 * @brief The grains through resonators on the chord sounding: three harmonics of every voice's note (1, 1/2, 1/3),
 *        each a band pass of Ring's width at the voice's envelope, on all four buses; the resonated sum is brought
 *        to the dry level (a slow power match) and crossfaded in by Resonance at equal power.
 * @param[in,out] bus  near L, near R, far L, far R, n samples each
 * @param[in]     n    samples
 */
void Engine::resonate( float *const *bus, int n )
{
    const float mixTarget = m_cur[ParamIdE::RESONANCE];
    if ( mixTarget <= 0.0f && m_resMix < 1e-4f )
    {
        m_resMix = 0.0f;
        return;
    }
    const float fs = static_cast<float>( m_cfg.m_sampleRate );
    const float q = 10.0f * std::pow( 40.0f, m_cur[ParamIdE::RING] );
    static const float Weight[3] = { 1.0f, 0.5f, 0.33f };
    for ( auto &b : m_resOut ) std::fill( b.begin(), b.end(), 0.0f );
    int active = 0;
    for ( int vi = 0; vi < MaxVoices; ++vi )
    {
        const Voice &v = m_voices[static_cast<size_t>( vi )];
        for ( int h = 0; h < 3; ++h )
        {
            Resonator &r = m_res[vi][h];
            float      target = 0.0f;
            if ( v.m_note >= 0 )
            {
                if ( r.m_note != v.m_note )
                {   // a new voice in this slot: tuned afresh, its memory emptied
                    r = Resonator{};
                    r.m_note = v.m_note;
                    r.m_hz = static_cast<float>( scaleFrequency( m_scale, v.m_note, 60 + m_rootPc, 440.0 ) ) * ( h + 1 );
                }
                if ( r.m_hz < std::min( 0.45f * fs, 12000.0f ) ) target = v.m_env * Weight[h];
            }
            if ( target <= 0.0f && r.m_gain < 1e-4f )
            {
                r.m_gain = 0.0f;
                continue;
            }
            if ( r.m_q != q )
            {
                const float w0 = 6.2831853f * r.m_hz / fs;
                const float alpha = std::sin( w0 ) / ( 2.0f * q );
                const float a0 = 1.0f + alpha;
                r.m_b0 = alpha / a0;
                r.m_a1 = -2.0f * std::cos( w0 ) / a0;
                r.m_a2 = ( 1.0f - alpha ) / a0;
                r.m_q = q;
            }
            ++active;
            const float g0 = r.m_gain, dg = ( target - g0 ) / static_cast<float>( n );
            for ( int c = 0; c < 4; ++c )
            {
                float       x1 = r.m_x1[c], x2 = r.m_x2[c], y1 = r.m_y1[c], y2 = r.m_y2[c];
                const float *in = bus[c];
                float       *out = m_resOut[c].data();
                float        g = g0;
                for ( int i = 0; i < n; ++i )
                {
                    const float y = r.m_b0 * ( in[i] - x2 ) - r.m_a1 * y1 - r.m_a2 * y2;
                    x2 = x1;
                    x1 = in[i];
                    y2 = y1;
                    y1 = y;
                    g += dg;
                    out[i] += g * y;
                }
                r.m_x1[c] = x1;
                r.m_x2[c] = x2;
                r.m_y1[c] = y1;
                r.m_y2[c] = y2;
            }
            r.m_gain = target;
        }
    }
    double pin = 0.0, pres = 0.0;
    for ( int c = 0; c < 4; ++c )
        for ( int i = 0; i < n; ++i )
        {
            pin += static_cast<double>( bus[c][i] ) * bus[c][i];
            pres += static_cast<double>( m_resOut[c][i] ) * m_resOut[c][i];
        }
    const float a = 1.0f - std::exp( -static_cast<float>( n ) / ( 0.3f * fs ) );
    m_resIn += a * ( static_cast<float>( pin ) - m_resIn );
    m_resPow += a * ( static_cast<float>( pres ) - m_resPow );
    const float gain = m_resPow > 1e-20f ? std::min( 100.0f, std::sqrt( m_resIn / m_resPow ) ) : 0.0f;
    const float want = active > 0 && gain > 0.0f ? mixTarget : 0.0f;
    const float mix0 = m_resMix, dm = ( want - mix0 ) / static_cast<float>( n );
    float       mix = mix0;
    for ( int i = 0; i < n; ++i )
    {
        mix += dm;
        const float dry = std::cos( 1.5707963f * mix ), wet = std::sin( 1.5707963f * mix ) * gain;
        for ( int c = 0; c < 4; ++c ) bus[c][i] = dry * bus[c][i] + wet * m_resOut[c][i];
    }
    m_resMix = want;
}

/** @brief Renders one GPU block into the ring (the worker, or process() offline). */
void Engine::renderBlock()
{
    NoDenormals        nd;
    const int          n = m_cfg.m_gpuBlock;
    const double       fs = m_cfg.m_sampleRate;
    const double       dt = n / fs;
    const std::int64_t now = m_renderPos.load( std::memory_order_relaxed );
    for ( int i = 0; i < NumParams; ++i ) m_cur.m_v[i] = m_params[i].load( std::memory_order_relaxed );
    modulate( static_cast<float>( dt ) );

    // 0. A panic: everything off at once.
    if ( m_panicAsked.exchange( false ) )
    {
        for ( auto &v : m_voices ) v = Voice{};
        m_pending.clear();
        m_gpu.clearGrains();
        while ( !m_lives.empty() ) m_lives.pop();
        std::vector<int> all( m_used.size() );
        for ( size_t i = 0; i < all.size(); ++i ) all[i] = static_cast<int>( i );
        m_free = std::priority_queue<int, std::vector<int>, std::greater<int>>( std::greater<int>(), std::move( all ) );
        std::fill( m_used.begin(), m_used.end(), 0 );
        m_highWater = 0;
        m_genLive[0].store( 0 );
        m_genLive[1].store( 0 );
        m_hall.clear();
        m_echo.clear();
        std::fill( std::begin( m_dc ), std::end( m_dc ), 0.0f );
        for ( auto &voice : m_res )
            for ( auto &r : voice ) r = Resonator{};
        m_resIn = m_resPow = m_resMix = 0.0f;
        m_dropUntil = 0.0;
        BrainParams off = m_bp;
        off.m_on = false;
        m_brain.update( 0.0, off, -1, []( int ) { return 440.0; }, []( const BrainEvent & ) {} );
    }

    // 1. The corpus: ask for the palette, move to a generation the loader filled.
    requestCorpus();
    if ( !m_realtime )
    {   // offline a block waits for a load under way, so a bounce hears what it asked for
        for ( int waited = 0; waited < 120000; ++waited )
        {
            {
                std::lock_guard<std::mutex> lock( m_loadMutex );
                if ( m_external || m_library.empty() || ( m_loadingKey.empty() && m_readyKey == m_wantKey ) ) break;
                if ( m_loaderWaits.load() ) break;   // it waits for this thread's grains to end: render on
            }
            Sleep( 1 );
        }
    }
    if ( const int ready = m_readyGen.exchange( -1 ); ready >= 0 ) m_currentGen.store( ready );
    freeLives( now );

    // 2. Notes, tuning, the conductor.
    applyEvents( now + n );
    refreshTuning();
    m_bp.m_on = m_cur[ParamIdE::AUTO] >= 0.5f;
    m_bp.m_mode = m_cur[ParamIdE::AUTO_MODE] >= 0.5f ? BrainModeE::CHORDS : BrainModeE::FREE;
    m_bp.m_density = static_cast<int>( m_cur[ParamIdE::AUTO_NOTES] );
    m_bp.m_rateSeconds = m_cur[ParamIdE::AUTO_RATE];
    m_bp.m_low = static_cast<int>( m_cur[ParamIdE::AUTO_LOW] );
    m_bp.m_high = static_cast<int>( m_cur[ParamIdE::AUTO_HIGH] );
    m_bp.m_consonance = m_cur[ParamIdE::CONSONANCE];
    m_bp.m_wander = m_cur[ParamIdE::WANDER];
    m_bp.m_scale = &m_scale;
    m_bp.m_scaleRootHz = scaleFrequency( m_scale, 60 + m_rootPc, 60 + m_rootPc, 440.0 );
    if ( m_fillAsked.exchange( false ) && m_bp.m_on ) m_brain.requestFill();
    auto freqOf = [this]( int note ) { return scaleFrequency( m_scale, note, 60 + m_rootPc, 440.0 ); };
    m_brain.update( dt, m_bp, -1, freqOf,
                    [this]( const BrainEvent &e )
                    {
                        if ( e.m_type == BrainEvent::TypeE::NOTE_ON )
                            startVoice( e.m_note, std::max( e.m_velocity, 0.3f ), 1 );
                        else
                            stopVoice( e.m_note, 1 );
                    } );
    m_rootView.store( m_brain.root(), std::memory_order_relaxed );

    // 3. The voices and the drops: this block's births.
    m_requests.clear();
    m_born.clear();
    for ( float &w : m_globalWalk ) walk( w, m_cur[ParamIdE::SWARM_RATE] * 0.5f, static_cast<float>( dt ), m_rng );
    buildChord();
    const bool haveCorpus = m_currentGen.load() >= 0 && m_gpu.units( m_currentGen.load() ) > 0;
    for ( int i = 0; i < MaxVoices; ++i )
    {
        Voice &v = m_voices[static_cast<size_t>( i )];
        if ( v.m_note < 0 ) continue;
        if ( haveCorpus )
            scheduleVoice( i, v, n, dt );
        else
        {   // without a corpus the envelope still runs, so the notes end
            if ( v.m_releasing ) v.m_env *= std::exp( -6.9f * static_cast<float>( dt ) / std::max( m_cur[ParamIdE::RELEASE], 0.01f ) );
            else v.m_env = std::min( 1.0f, v.m_env + static_cast<float>( dt ) / std::max( m_cur[ParamIdE::ATTACK], 0.005f ) );
            if ( v.m_releasing && v.m_env < 0.001f ) v.m_note = -1;
        }
    }
    if ( haveCorpus ) scheduleDrops( n );

    // 4. The GPU.
    const int gen = std::max( 0, m_currentGen.load() );
    if ( !m_gpu.render( m_requests.data(), static_cast<int>( m_requests.size() ), gen, m_highWater, m_gpuOut.data() ) )
        std::fill( m_gpuOut.begin(), m_gpuOut.end(), 0.0f );
    m_gpuMs.store( 0.98f * m_gpuMs.load( std::memory_order_relaxed ) + 0.02f * m_gpu.lastGpuMs(), std::memory_order_relaxed );
    m_birthRate.store( 0.995f * m_birthRate.load( std::memory_order_relaxed ) +
                           0.005f * static_cast<float>( m_requests.size() / dt ),
                       std::memory_order_relaxed );
    m_liveView.store( static_cast<int>( m_lives.size() ), std::memory_order_relaxed );

    // what was chosen, for the panel
    if ( const GrainChoice *ch = m_gpu.choices(); ch != nullptr && !m_born.empty() )
    {
        std::shared_ptr<const CorpusData> info;
        {
            std::unique_lock<std::mutex> lock( m_loadMutex, std::try_to_lock );
            if ( lock.owns_lock() ) info = m_corpusInfo;
        }
        std::unique_lock<std::mutex> lock( m_dotMutex, std::try_to_lock );
        if ( lock.owns_lock() && !m_dots.empty() )
        {
            const size_t step = std::max<size_t>( 1, m_born.size() / DotsPerBlock );
            for ( size_t i = 0; i < m_born.size(); i += step )
            {
                GrainDot d = m_born[i];
                d.m_unit = ch[i].m_unit;
                d.m_clip = ch[i].m_clip;
                if ( info && d.m_clip >= 0 && d.m_clip < static_cast<int>( info->m_clips.size() ) )
                {
                    const int midi = info->m_clips[static_cast<size_t>( d.m_clip )].m_midi;
                    if ( midi >= 0 ) d.m_pitch = static_cast<float>( midi ) + ch[i].m_semis;
                }
                m_dots[m_dotHead] = d;
                m_dotHead = ( m_dotHead + 1 ) % m_dots.size();
            }
        }
    }

    // 4b. The resonators on the chord: on all four buses, before the hall.
    {
        float *bus[4] = { m_gpuOut.data(), m_gpuOut.data() + n, m_gpuOut.data() + 2 * n, m_gpuOut.data() + 3 * n };
        resonate( bus, n );
    }

    // 5. The space: the far grains into the hall, the echo, the master.
    float *nl = m_fx[0].data(), *nr = m_fx[1].data(), *fl = m_fx[2].data(), *fr = m_fx[3].data(),
          *el = m_fx[4].data(), *er = m_fx[5].data();
    const float send = m_cur[ParamIdE::HALL_SEND];
    for ( int i = 0; i < n; ++i )
    {
        nl[i] = m_gpuOut[static_cast<size_t>( i )];
        nr[i] = m_gpuOut[static_cast<size_t>( n + i )];
        fl[i] = m_gpuOut[static_cast<size_t>( 2 * n + i )] + send * nl[i];
        fr[i] = m_gpuOut[static_cast<size_t>( 3 * n + i )] + send * nr[i];
    }
    float dryFarL[256], dryFarR[256];
    for ( int i = 0; i < n; ++i )
    {
        dryFarL[i] = m_gpuOut[static_cast<size_t>( 2 * n + i )];
        dryFarR[i] = m_gpuOut[static_cast<size_t>( 3 * n + i )];
    }
    m_hall.set( m_cur[ParamIdE::HALL_SIZE], m_cur[ParamIdE::HALL_DECAY], m_cur[ParamIdE::HALL_DAMP], HallPreDelayMs,
                false, 1.0f );
    m_hall.setSpace( 0.4f, 9000.0f, 60.0f );
    m_hall.process( fl, fr, n );
    const float echoTime = m_cur[ParamIdE::ECHO_TIME];
    m_echo.set( echoTime, echoTime * 1.333f, m_cur[ParamIdE::ECHO_FEEDBACK], 0.35f, 0.4f, 0.2f );
    for ( int i = 0; i < n; ++i )
    {
        el[i] = nl[i] + dryFarL[i];
        er[i] = nr[i] + dryFarR[i];
    }
    float wetL[256], wetR[256];
    m_echo.process( el, er, wetL, wetR, n );
    const float echo = m_cur[ParamIdE::ECHO];
    const float target = dbToGain( m_cur[ParamIdE::MASTER] );
    const float step = ( target - m_master ) / n;
    float       outL[256], outR[256];
    for ( int i = 0; i < n; ++i )
    {
        m_master += step;
        outL[i] = ( nl[i] + FarDry * dryFarL[i] + fl[i] + echo * wetL[i] ) * m_master;
        outR[i] = ( nr[i] + FarDry * dryFarR[i] + fr[i] + echo * wetR[i] ) * m_master;
    }
    // a DC blocker (5 Hz) before the ceiling: whatever offset the grains and the hall still make
    const float dcPole = 1.0f - 6.2831853f * 5.0f / static_cast<float>( fs );
    for ( int i = 0; i < n; ++i )
    {
        const float l = outL[i], r = outR[i];
        m_dc[2] = l - m_dc[0] + dcPole * m_dc[2];
        m_dc[3] = r - m_dc[1] + dcPole * m_dc[3];
        m_dc[0] = l;
        m_dc[1] = r;
        outL[i] = m_dc[2];
        outR[i] = m_dc[3];
    }
    m_limiter.process( outL, outR, n );
    {   // what the instrument hears of itself, for the Loudness and Heard Brightness sources
        const float a = 1.0f - std::exp( -6.2831853f * 2000.0f / static_cast<float>( fs ) );
        double      all = 0.0, high = 0.0;
        for ( int i = 0; i < n; ++i )
        {
            const float m = 0.5f * ( outL[i] + outR[i] );
            m_heardLp += a * ( m - m_heardLp );
            const float hp = m - m_heardLp;
            all += static_cast<double>( m ) * m;
            high += static_cast<double>( hp ) * hp;
        }
        m_heardDb = all > 0.0 ? static_cast<float>( 10.0 * std::log10( all / n ) ) : -120.0f;
        m_heardBright = all > 1e-12 ? static_cast<float>( high / all ) : 0.0f;
    }
    for ( int i = 0; i < n; ++i )
    {
        const size_t at = static_cast<size_t>( ( now + i ) & m_ringMask ) * 2;
        m_ring[at] = outL[i];
        m_ring[at + 1] = outR[i];
    }
    m_nowView.store( static_cast<double>( now + n ) / fs, std::memory_order_relaxed );
    m_renderPos.store( now + n, std::memory_order_release );
}

}   // namespace granular
