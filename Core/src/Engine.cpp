/**
 * @file Engine.cpp
 * @brief The instrument (Engine.h).
 * @author Rene Weller
 */
#include "granular/Engine.h"

#include "ambient/Filter.h"   // Noctuary's voice filter (plan I phase 2; Core/filter)

#include "granular/Catalog.h"
#include "granular/Recordings.h"
#include "granular/Presets.h"   // keptByPresets: the listener's own knobs stay out of Morph A - B (plan I)
#include "granular/Sun.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <avrt.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <immintrin.h>

namespace granular
{
namespace
{
constexpr float  VoiceLevel = 0.5f;        ///< a voice's grains at full envelope, before the density's levelling
constexpr float  SkyLevel = 0.1f;          ///< the four sounds of space (Sky.h) against: Empyrean's VoiceLevel
constexpr float  DropGain = 0.42f;         ///< a drop at Drop Level 1 against a voice (0.6 until Phase 7.1)
constexpr float  DropBrightMax = 0.55f;    ///< the brightest a drop asks for (Phase 7.1)
constexpr float  BurstTau = 0.2f;          ///< seconds a burst's excitation lasts
constexpr int    MaxBirthsPerVoice = 1024; ///< births one voice may have in a block
// the strands (30.11.2026, scheduleVoice)
constexpr float StrandHop = 0.04f;             ///< seconds between a strand's grains (each twice as long, a Hann window)
constexpr float StrandLifePerLength = 10.0f;   ///< a strand lives this many of the preset's grain lengths ...
constexpr float StrandLifeLeast = 3.0f;        ///< ... seconds, at least ...
constexpr float StrandLifeMost = 12.0f;        ///< ... and at most (Coherence 0 halves it: a mosaic changes faster)
constexpr float StrandDetune = 0.6f;           ///< a strand's own detune, a share of Detune's spread ...
constexpr float StrandCentsLeast = 3.0f;       ///< ... this many cents at least
constexpr float StrandSpray = 0.05f;           ///< seconds a strand may begin off its unit at most
constexpr float StrandsAtDensity = 40.0f;      ///< at this Density (its default) a voice plays as ...
constexpr float DefaultStrands = 6.0f;         ///< ... this many strands (hoerprobe wolke3011 D) ...
constexpr float StrandsPerDoubling = 0.9f;     ///< ... and this many more for each doubling of it (the bank's
                                               ///< Density 5.5 .. 3930, its 5th to 95th percentile: 3 .. 12)
constexpr float StrandsLeast = 3.0f;           ///< strands a voice plays as at least
constexpr float StrandLiftDb = 2.6f;           ///< their level over the grains' cloud's: six check presets sounded
                                               ///< 2.4 .. 4.3 dB under it as strands (they read on into a recording's
                                               ///< decays, where grains chose its stronger places), median 2.6 -- the
                                               ///< bank's levels were measured with the grains
constexpr float StrandPathLiftDb = 1.3f;       ///< the same for strands chosen by their whole stretch (25.12.2026):
                                               ///< they no longer read into decays
constexpr std::chrono::seconds GrainPatience{ 20 };   ///< how long a palette waits for the last grains of the one it replaces
constexpr const char *MyRecordings = "My recordings";   ///< what the panel calls the player's own files
constexpr int    DotsKept = 8192;          ///< grains the panel can be shown
constexpr int    DotsPerBlock = 256;       ///< grains of one block the panel is told about at most
constexpr float  BedLow = 48.0f;           ///< the bed's octave starts at C3 (G3 until Phase 7.2)
constexpr float  BedFull = 2.5f;           ///< voices' envelopes summed to this leave no room for the bed
constexpr float  BedOverlap = 5.0f;        ///< the bed's grains overlapping
constexpr float  BedLevel = 0.8f;          ///< its level against a voice's
constexpr float  BedRise = 6.0f;           ///< seconds it takes to come in
constexpr float  BedFall = 10.0f;          ///< and to go
constexpr float  FigureRingShare = 22.0f / 60.0f;   ///< a figure note let go is heard this share of its release
constexpr float  TamePresAim = -24.6f;   ///< presence over this is taken down: Rich's calm median (-23.6) - 1 dB
constexpr float  TameAirAim = -40.9f;    ///< air likewise: his calm median (-39.9) - 1 dB. 25.11.2026: they were 2 dB
                                         ///< over (the floor adds a dB after the measure); Rene heard all three synths
                                         ///< too bright, and Noctuary and Empyrean aim here too (Tame.h)
constexpr float  TameMaxDb = 10.0f;      ///< the most a shelf takes away
constexpr double TameRise = 1.5;         ///< seconds its power follower takes to rise
constexpr double TameFall = 8.0;         ///< and to fall
constexpr float  TameDown = 4.0f;        ///< dB a second a shelf cuts deeper
constexpr float  TameBack = 1.0f;        ///< and gives back
constexpr float  FarDry = 0.12f;           ///< how much of the far grains is heard dry, beside the hall
constexpr int    MaskHarmonics = 12;       ///< a note's partials the chord mask holds open (Phase 7.2): all of them
                                           ///< under 5 kHz left a five-note chord's mask open nearly everywhere
constexpr float  GroundLevel = 1.0f;       ///< the ground voice at full envelope (one voice against a chord's)
constexpr float  GroundSide = 0.9f;        ///< Phase 7.3: the ground's two halves panned this far left and right
constexpr double SubQuadrature = 70.0 / 360.0;   ///< Phase 7.3: the sub's right channel this far behind its left
constexpr float  HallSendLowcut = 70.0f;         ///< the hall's send cut (150 Hz until Phase 7.3: the lows stayed dry)
constexpr float  EnvelopLow = 125.0f;            ///< Envelop's bell from here (it followed Bass Mono, 120 Hz until 7.3)
constexpr float  SideAirDb = 2.0f;         ///< Phase 7.3: the side's 3 kHz bell (presence 2.2 dB narrower than Rich)
constexpr float  PlaneSpan = 0.35f;        ///< Phase 7.3: near and far this far from Distance at Depth 1
constexpr float  PlaneSpread = 0.04f;      ///< a grain's distance about its voice's at Depth 1 (0.15 at 0)
constexpr float  PlaneDb = 2.0f;           ///< a near voice this much over the middle, a far one under it, at Depth 1
constexpr float  NearPanKeep = 0.85f;      ///< a near voice's grains' pan spread and clip stereo taken away at Depth 1
constexpr float  PanOut = 0.3f;            ///< the voices' places this much further apart at Depth 1 (0.6 of the side)
constexpr int Brain2Lowest = 48;   ///< Phase 7.5: the second conductor's lowest note (C3; the ground holds C2's octave)
constexpr float  FigureOverlap = 4.0f;     ///< Phase 7.5: a figure note's grains overlapping
constexpr float  FigureGrain = 0.45f;      ///< its grains this share of a pace long ...
constexpr float  FigureGrainMin = 0.12f;   ///< ... and no shorter ...
constexpr float  FigureGrainMax = 0.7f;    ///< ... nor longer
constexpr float  FigureSustain = 0.55f;    ///< a held figure note falls to this after its attack (Empyrean's)
constexpr float  FigureDecay = 1.5f;       ///< over these seconds
/// The figures' level against the chord, 20.11.2026 (+6 dB): at Empyrean's scale (a note as loud as the chord's voices
/// together times Level) they stood some 10 dB under the rest -- the voices' grains go through the blur, the ensemble
/// and the hall, the bed carries the chord with them, a figure is dry and near -- and added 0.4 LU in the median of
/// the set's nine presets with figures (Choir Psalm none, work/audit/probe75f)
constexpr float FigureLift = 2.0f;
// the near events (26.11.2026, Noctuary's Near.h on the figure voices)
constexpr float NearTailHeard = 0.25f;    ///< a conductor's voice letting go is heard by the near line down to here (-12 dB)
constexpr int   NearSource = 6;           ///< a figure voice's m_source when a near event plays it (5: a figure's)
constexpr int   NearClips = 8;            ///< clips of the near colour the corpus loads besides the palette's
constexpr float NearPhraseGrain = 0.5f;   ///< a Phrase's grains: long, read on in the clip -- a held, singing tone
constexpr float  GroundOverlap = 4.0f;     ///< the ground's grains overlapping at once
constexpr int    GroundLow = 36;           ///< the ground's octave begins at C2
constexpr double GroundHold = 4.0;         ///< seconds the ground stays before it follows the lowest voice
constexpr float  SubShare = 0.3f;          ///< the sub's level at one (Noctuary's Foundation: 0.45 until 7.1)
constexpr float  GroundRms = 0.15f;        ///< the ground's level at one, after its leveler
constexpr float GroundMaxGain = 100.0f;   ///< and the most the leveler lifts it (40 dB: a bright clip two octaves down)
constexpr float  GroundCorner = 1.6f;      ///< the ground's fundamental: a low pass at this times f0
constexpr float  GroundHarmTop = 4.5f;     ///< its harmonics (Phase 7.1): a band from GroundCorner to this times f0
constexpr float  GroundNotch = 5.0f;       ///< and their notch: the fifth harmonic, a major third over a minor chord
constexpr float  GroundNotchQ = 3.0f;      ///< wide enough for a unit some 30 cents off (-20 dB there)
constexpr float  GroundHarmMax = 0.5f;     ///< the harmonics' power at most this of the fundamental's (-3 dB)
constexpr float  GroundBassRead = 0.7f;    ///< the amplitude FloorMatch's bass meter reads of a pure ground tone
constexpr float  SwarmCents = 8.0f;        ///< the swarm's pitch walk at Swarm 1, cents (40 until 7.2; 12 left
                                           ///< Choir Psalm's pitches 0.04 less sharp than no walk)
constexpr float  SwarmOwnCents = 0.3f;     ///< the share of it a voice walks alone (the rest every voice together)
constexpr float  GroundLevelerFall = 6.0f;   ///< seconds the ground's levelers take to follow a falling power
constexpr float LoopDrive = 0.2f;         ///< the long loop's saturation
constexpr float  FloorBassAim = -7.2f;     ///< the floor's bass aim, dB of the whole (Phase 7.1, by the audit set)
constexpr float  FloorSubAim = -22.5f;     ///< its sub aim
constexpr float  BrightPerOctave = 0.08f;   ///< the brightness asked for falls this much an octave over C4
constexpr float  DarkPerOctave = 0.07f;     ///< and this much an octave under C4 (25.11.2026: low notes too bright)
constexpr int    OctaveUpBelow = 72;        ///< a voice's grains may be moved an octave up only under C5
constexpr double CorpusFade = 1.5;        ///< seconds a new corpus fades in at least (a glide's rest when longer)
constexpr int    CardMisses = 4;          ///< blocks in a row the card may miss before it counts as gone
constexpr float  DryFall = 0.97f;         ///< a callback not filled: the last sample falls by this a sample (5 ms) ...
constexpr float  DryRise = 1.0f / 256.0f; ///< ... and what comes after it rises by this

/**
 * @brief Whether the grains start on their voice's running phase (Grains.cu alignStart, 30.11.2026); the environment's
 *        ZODIACAL_ALIGN=0 turns it off, for listening against it.
 * @return true unless turned off
 */
bool alignGrains()
{
    static const bool on = []
    {
        const char *e = std::getenv( "ZODIACAL_ALIGN" );
        return !( e != nullptr && e[0] == '0' );
    }();
    return on;
}

/**
 * @brief How many strands a voice plays its cloud as, when the environment says (30.11.2026, scheduleVoice): its
 *        ZODIACAL_STRANDS, for listening -- 0 the grains as before. Strands are the rule (01.12.2026, the user of
 *        hoerprobe wolke3011 D: "D gefaellt mir besser. Es sollte aber auch fuer Presets wie Rain River Standard
 *        werden"), as many as Density says (scheduleVoice, StrandsAtDensity).
 * @return 0 .. MaxStrands, or -1 when Density says
 */
int strands()
{
    static const int count = []
    {
        const char *e = std::getenv( "ZODIACAL_STRANDS" );
        return e != nullptr ? std::clamp( std::atoi( e ), 0, MaxStrands ) : -1;
    }();
    return count;
}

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
    const float g = std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( TwoPi * u2 );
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

/** @brief Noctuary's voice filter, one per bus pair: near, far, clear (plan I phase 2). */
struct VoiceFilterBank
{
    std::array<ambient::VoiceFilter, 3> m_f;   ///< the filters
};

Engine::Engine()
{
    for ( auto &c : m_abCorpus ) c.store( -1.0f );
    for ( auto &s : m_slotSet ) s.store( false );
    const ParamValues defaults;
    for ( int i = 0; i < NumParams; ++i ) m_params[i].store( defaults.m_v[i] );
    for ( int i = 0; i < NumParams; ++i ) m_played[i].store( paramToNorm( static_cast<ParamIdE>( i ), defaults.m_v[i] ) );
    for ( auto &s : m_sourceView ) s.store( 0.0f );
    m_cur = defaults;
    m_genLive[0].store( 0 );
    m_genLive[1].store( 0 );
    const char *path = std::getenv( "ZODIACAL_PATH" );
    m_pathChoice.store( path == nullptr || path[0] != '0' );
    defaultLocation( m_latitude, m_longitude );   // the night's place: the time zone's city
    m_loader = std::thread( [this] { loaderLoop(); } );
}

Engine::~Engine()
{
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_loaderQuit = true;
    }
    release();   // stops the load under way and takes the loader's hand off the card before it is freed
    if ( m_loader.joinable() ) m_loader.join();
}

bool Engine::prepare( const EngineConfig &config, std::string *error )
{
    release();
    if ( const std::string gone = cardError(); !gone.empty() )
    {   // the card failed in this process: only a new one gets it back
        if ( error ) *error = gone;
        return false;
    }
    m_cfg = config;
    GrainConfig g;
    g.sampleRate = config.m_sampleRate;
    g.blockSize = config.m_gpuBlock;
    g.maxGrains = config.m_maxGrains;
    g.maxRequests = config.m_maxRequests;
    g.maxStreams = AllStreams;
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
    m_keep.assign( static_cast<size_t>( OutChannels * KeepFrames ), 0.0f );
    m_keepAt = 0;
    m_cardMisses = 0;
    m_failAsked.store( false );
    m_failAt.store( INT64_MAX );
    m_lastOut[0] = m_lastOut[1] = 0.0f;
    m_dryGain = 1.0f;
    for ( auto &v : m_fx ) v.assign( static_cast<size_t>( n ), 0.0f );
    for ( auto &v : m_fx2 ) v.assign( static_cast<size_t>( n ), 0.0f );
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
    seedConductors( config.m_seed );
    for ( auto &v : m_voices ) v = Voice{};
    for ( float &w : m_globalWalk ) w = 0.0f;
    m_dropUntil = 0.0;
    m_scaleIndex = -1;
    m_rootPc = -1;
    m_mods.reset( config.m_seed );
    for ( auto &voice : m_res )
        for ( auto &r : voice ) r = Resonator{};
    for ( auto &b : m_resOut ) b.assign( static_cast<size_t>( n ), 0.0f );
    m_resIn = m_resPow = m_resMix = m_resGain = 0.0f;
    m_chordHash = 0;
    m_heardDb = -120.0f;
    m_heardBright = m_heardLp = 0.0f;
    m_heardFar = 0.5f;
    m_heardCentroid = m_heardFlux = 0.0f;
    m_specRing.assign( 1024, 0.0f );
    m_specPos = 0;
    m_specPrev.assign( 513, 0.0f );
    m_specRe.assign( 1024, 0.0f );
    m_specIm.assign( 1024, 0.0f );
    m_roughness = 0.0f;
    m_roughTick = 0;
    m_randomNote = 0.0f;
    m_dropFell = false;
    m_sunTime = config.m_sunClock > 0.0
                    ? config.m_sunClock
                    : std::chrono::duration<double>( std::chrono::system_clock::now().time_since_epoch() ).count();
    m_night = nightOf( sunElevation( m_sunTime, m_latitude, m_longitude ) );
    m_nightTick = 0;
    m_hall.prepare( config.m_sampleRate );
    m_hall.setMode( 2 );
    m_hall.setSendLowcut( HallSendLowcut );
    m_echo.prepare( config.m_sampleRate );
    m_nearRev.prepare( config.m_sampleRate );
    m_early.prepare( config.m_sampleRate );
    m_loop.prepare( config.m_sampleRate );
    m_diffuser.prepare( config.m_sampleRate );
    m_unmask.prepare( config.m_sampleRate );
    m_farLp[0].reset();
    m_farLp[1].reset();
    m_midSide.prepare( config.m_sampleRate );
    m_prevLoopMix = 0.0f;
    {   // the rest of Noctuary's chain (13.11.2026)
        const double sr = config.m_sampleRate;
        m_blur.prepare( sr, 0x5EED5EEDull );
        m_blurMix = 0.0f;
        m_farMask.prepare( sr );
        m_sendMask.prepare( sr );
        m_maskHz.assign( ChordMask::MaxPartials, 0.0f );
        m_dropNote = -1;
        m_dropLeft = 0.0;
        m_ensemble.prepare( sr );
        m_echo2.prepare( sr );
        for ( float &p : m_prevEcho ) p = 0.0f;
        m_haas.prepare( sr );
        for ( auto &o : m_airOs ) o.reset();
        m_airOn = false;
        m_auxRng.seed( config.m_seed ^ 0xA0C5ull );
        m_vfRng.seed( config.m_seed ^ 0xF117E5ull );   // the voice filter's drift (plan I)
        if ( !m_vf ) m_vf = std::make_unique<VoiceFilterBank>();
        for ( auto &f : m_vf->m_f ) f.prepare( sr );
        m_vfWas = false;
        m_vfDrift = 0.0f;
        m_clockBeats = 0.0;
        m_noteStarted = false;
        m_tideRng.seed( config.m_seed ^ 0x71DEull );   // the tide (plan I phase 4)
        m_tideWalk = 0.0f;
        m_transposeCur = 0.0;
        m_pitchMul = 1.0;
        for ( int &n : m_lastNote ) n = -1;
        m_sky.prepare( sr, config.m_seed );   // four sounds of space (02.12.2026)
        m_rotDrift.init( m_auxRng );
        m_comodDrift.init( m_auxRng );
        m_tapeWow.init( m_auxRng );
        m_envBell = Svf{};
        for ( auto &f : m_farMidHp ) f = Svf{};
        {
            std::lock_guard<std::mutex> lock( m_roomMutex );
            m_room.prepare( sr, 20.0f );
            m_room.generateDefault( config.m_seed + 7 );   // until an impulse of the library is read
        }
        {
            std::lock_guard<std::mutex> lock( m_loadMutex );
            m_readyRoom = -1;
            m_wantRoom = -1;
        }
        m_roomUnmask.prepare( sr );
        int ring = 1;
        while ( ring < static_cast<int>( 0.32 * sr ) ) ring <<= 1;   // Pre-Delay's 300 ms and the latency
        for ( auto &r : m_roomDelay ) r.assign( static_cast<size_t>( ring ), 0.0f );
        m_roomDelayMask = ring - 1;
        m_roomDelayW = 0;
        m_roomLevelCur = 0.0f;
        m_roomTailLeft = 0;
        for ( float &v : m_roomLp ) v = 0.0f;
        for ( float &v : m_roomHp ) v = 0.0f;
        ring = 1;   // a block behind, plus as far back as the tape's wow and flutter reach
        while ( ring < 2 * n + static_cast<int>( 0.005 * sr ) + 16 ) ring <<= 1;
        for ( auto &r : m_fbRing ) r.assign( static_cast<size_t>( ring ), 0.0f );
        m_fbMask = ring - 1;
        m_fbW = 0;
        for ( float &v : m_fbLp ) v = 0.0f;
        for ( float &v : m_fbHp ) v = 0.0f;
        m_fbEnv = 0.0f;
        m_fbReg = 1.0f;
        m_fbFlutter = 0.0;
        m_fbWas = false;
        for ( auto &o : m_fbOs ) o.reset();
        m_patina.prepare( sr, 0x9A7104ull );
        for ( float &v : m_patinaDc ) v = 0.0f;
        m_floorPeak = 0.0f;
        m_floorLim = 1.0f;
    }
    {   // The master's aims (13.11.2026): Robert Rich's 228 recordings -- organic ambient, the user's reference -- in
        // place of Ultimae's and Polymorph's (Family/tools/mix_audit.py --image-ranges / --balance-ranges robertrich).
        // His masters stand warm and dark: the low middle is their loudest band (-3.7 dB of the whole), the bass
        // -7.5, the sub -13.1, the air -36; and wide, the side close to the middle in every band.
        // Phase 7.3 (19.11.2026): his 159 calm recordings (sound_audit.py --tables), a corridor of 1.5 dB round his
        // medians (-1.8, -1.0, -0.8, -0.6, -0.3); the 228's quartiles let the lows stand 7 dB narrower than his
        static const float ImageLo[ImageMatch::Bands] = { -3.3f, -2.5f, -2.3f, -2.1f, -1.8f };
        static const float ImageHi[ImageMatch::Bands] = { -0.3f, 0.5f, 0.7f, 0.9f, 1.2f };
        m_image.prepare( config.m_sampleRate );
        m_image.setRanges( ImageLo, ImageHi );
        // Phase 7.1 (18.11.2026): a corridor around the target curve from his 159 calm recordings (sound_audit.py
        // --tables) instead of his quartiles band by band, which let the bass sit at its lower edge and the presence at
        // its upper one at once: the bass his upper quartile -1 .. +0.5 dB (the user chose it in the ear test), the low
        // middle his median -1 .. +1.5, presence and air his first quartile .. his median -- nothing brighter than his
        // median passes untrimmed; the middle his quartiles, the sub his first quartile .. -14 dB (his upper quartile,
        // -8.8, let field recordings' rumble stand 5-10 dB over his calm median in the audit set). The air's lower edge
        // -40 instead of his first quartile (-43): this long-term measure reads the air 2.5 dB over the audit's 3 s
        // blocks, and at -43 the set's air stood at -47.9, under his first quartile there (-45.6).
        // (the numbers: BalanceLo and BalanceHi in the header, for leanBalance())
        m_balance.prepare( config.m_sampleRate );
        m_midDipDb = 1.0f;   // the mid dip set again for this rate (render)
        m_midDipState.reset();
        m_pieceTone.reset();
        m_balance.setRanges( BalanceLo, BalanceHi );
        // The sub as the references measure it, from 22.1 Hz (29.11.2026, as Noctuary and the generators): their third
        // octaves begin there, and what lies under it is no sub anyone hears.
        m_balance.setLowEdge( 22.1f );
        m_balance.setAirLimits( 12.0f, -70.0f );   // from dark sources the air stands far under its references
        // The floor's aims, Phase 7.1 (18.11.2026), by the audit set (sound_audit.py): the bass at Rich's calm upper
        // quartile (-6.2, the user's choice), the sub under his median (-21.2) -- what it held at 25-40 Hz no ear counts
        // as bass. Set again 24.12.2026 with FloorMatch::setTones(): the set's median stands 1 dB over the bass aim (the
        // music's own low tones, read low as the floor's were, are in the whole too), so the aim is that much under it.
        m_floorMatch.prepare( config.m_sampleRate );
        m_floorMatch.setAims( FloorBassAim, FloorSubAim );
    }
    for ( auto &b : m_floorBuf ) b.assign( static_cast<size_t>( n ), 0.0f );
    for ( auto &b : m_skyBuf ) b.assign( static_cast<size_t>( n ), 0.0f );
    for ( auto &b : m_scoreWas ) b.assign( static_cast<size_t>( n ), 0.0f );
    {   // the layers' mixer (18.12.2026): a prepared engine starts where Mute and Solo stand, without a fade
        const unsigned mute = m_layerMute.load( std::memory_order_relaxed ),
                       solo = m_layerSolo.load( std::memory_order_relaxed );
        for ( int k = 0; k < NumLayers; ++k )
        {
            const bool muted = ( ( mute >> k ) & 1u ) != 0u, soloed = ( ( solo >> k ) & 1u ) != 0u;
            m_layerGain[k] = m_layerFrom[k] = muted || ( solo != 0u && !soloed ) ? 0.0f : 1.0f;
            m_layerView[k].store( m_layerGain[k], std::memory_order_relaxed );
        }
    }
    for ( auto &gv : m_ground ) gv = Voice{};
    for ( auto &gv : m_groundR ) gv = Voice{};
    for ( auto &bv : m_bed ) bv = Voice{};
    m_leveler.reset();
    m_levGain = 1.0f;
    for ( auto &s : m_tameSplit ) s = Svf{};
    for ( double &v : m_tamePow ) v = 0.0;
    m_tameCut[0] = m_tameCut[1] = 0.0f;
    for ( auto &s : m_shelfLp ) s[0] = s[1] = 0.0f;
    m_groundNote = -1;
    m_groundHeld = 0.0;
    m_subPhase = m_subHz = 0.0;
    m_subDuck = 1.0f;
    m_subLevel = m_groundPow = m_groundGain = m_groundLpHz = 0.0f;
    m_spreadShare[0] = m_spreadShare[1] = 0.0f;
    m_spreadAmp[0] = 1.0f;
    m_spreadAmp[1] = m_spreadAmp[2] = 0.0f;
    m_spreadPhase[0] = m_spreadPhase[1] = m_spreadHz[0] = m_spreadHz[1] = m_spreadTime = 0.0; m_spreadPeak = 0.0f;
    for ( auto &f : m_groundLp ) f.reset();
    for ( auto &f : m_groundHarm ) f.reset();
    for ( auto &f : m_groundNotch ) f.reset();
    for ( auto &m : m_groundMeter ) m.prepare( 56.0f, 141.0f, config.m_sampleRate );
    m_groundHarmPow = m_groundHarmGain = 0.0f;
    m_limiter.prepare( config.m_sampleRate );
    m_limiter.set( -1.0f, 120.0f );
    {   // the Subsonic at 25 Hz: two stages at Q 0.541 and 1.307 (29.11.2026)
        static constexpr float Q[2] = { 0.5411961f, 1.3065630f };
        for ( int s = 0; s < 2; ++s )
        {
            m_subHpL[s].setQ( 25.0f, Q[s], static_cast<float>( config.m_sampleRate ) );
            m_subHpR[s].copyCoefficients( m_subHpL[s] );
            m_subHpL[s].reset();
            m_subHpR[s].reset();
        }
    }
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
        m_currentGen.store( -1 );
        m_readyGen.store( -1 );
        m_prevGen = -1;
        m_genFade = 1.0f;
        m_failName.clear();
        m_failWhy.clear();
        m_external = false;   // a corpus made in memory went with the old device
        m_cardOff.store( false );
        m_deviceOpen = true;
    }
    m_prepared = true;
    if ( m_realtime ) startWorker();
    return true;
}

void Engine::release()
{
    stopWorker();
    {   // the loader first (25.12.2026): its load is cancelled, and a corpus going up stops at its next piece -- the
        // card must not be freed under it. What it was at ends with an older device's number and is thrown away.
        std::unique_lock<std::mutex> lock( m_loadMutex );
        m_deviceOpen = false;
        m_cardOff.store( true );
        m_device.fetch_add( 1 );
        m_progress.m_cancel.store( true );
        m_loadCv.notify_all();
        m_loadCv.wait( lock, [this] { return !m_onCard; } );
    }
    m_gpu.close();
    m_prepared = false;
}

std::string Engine::cardError() const
{
    std::lock_guard<std::mutex> lock( m_loadMutex );
    return m_cardError;
}

/**
 * @brief The card has failed (render thread): the sound ends over CardFadeSec -- at once when the worker hung on the
 *        card so long that the ring ran dry -- and the loader keeps off it.
 * @param[in] now  the timeline sample the failed block starts at
 * @param[in] why  what CUDA said
 */
void Engine::cardGone( std::int64_t now, const std::string &why )
{
    const bool heard = !m_realtime || now + m_cfg.m_gpuBlock > m_outPos.load( std::memory_order_relaxed );
    m_cardEnd = now;
    m_silentFrom.store( heard ? now + static_cast<std::int64_t>( CardFadeSec * m_cfg.m_sampleRate ) : now );
    m_cardFailed.store( true );
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_cardError = why.empty() ? "no reason given" : why;
        m_deviceOpen = false;
        m_cardOff.store( true );
        m_progress.m_cancel.store( true );
    }
    m_loadCv.notify_all();
}

/**
 * @brief Keeps the card's output of a block, for endCard().
 * @param[in] n  samples in the block (a power of two, less than KeepFrames)
 */
void Engine::keepCard( int n )
{
    for ( int c = 0; c < OutChannels; ++c )
        std::copy_n( m_gpuOut.data() + c * n, n, m_keep.data() + c * KeepFrames + m_keepAt );
    m_keepAt = ( m_keepAt + n ) & ( KeepFrames - 1 );
}

/**
 * @brief What the grains' buses hold once the card has failed: its last output read backwards from where it broke off,
 *        fading -- no step, and the hall rings on from it. The signal turns there, so its slope is led round within a
 *        millisecond (a corner is a faint tick); the slope is taken over two samples, so that hiss does not swing it.
 * @param[in] now  the timeline sample the block starts at
 * @param[in] n    samples in the block
 */
void Engine::endCard( std::int64_t now, int n )
{
    const auto kept = [this]( int c, std::int64_t back )   // the back-th sample from the last
    { return m_keep[static_cast<size_t>( c * KeepFrames + ( ( m_keepAt - 1 - back ) & ( KeepFrames - 1 ) ) )]; };
    const float turn = 0.0004f * static_cast<float>( m_cfg.m_sampleRate );
    for ( int i = 0; i < n; ++i )
    {
        const std::int64_t k = now - m_cardEnd + i + 1;   // samples after the last one
        const float        x = static_cast<float>( std::min<std::int64_t>( k, KeepFrames - 1 ) );
        const float        w = 0.5f + 0.5f * std::cos( Pi * x / static_cast<float>( KeepFrames - 1 ) );
        const float        led = x * std::exp( -x / turn );   // twice the slope, half the way over two samples
        for ( int c = 0; c < OutChannels; ++c )
            m_gpuOut[static_cast<size_t>( c * n + i )] =
                w * ( kept( c, static_cast<std::int64_t>( x ) ) + led * ( kept( c, 0 ) - kept( c, 2 ) ) );
    }
}

/**
 * @brief The card for an upload, once nobody else is at it: release() waits until leaveCard().
 * @param[in] device  the device the corpus was read for
 * @param[in] made    it is one made in memory (useCorpus), which the loader's palettes give way to
 * @return false when nothing may be copied: that device is gone, or a made corpus plays
 */
bool Engine::takeCard( std::uint32_t device, bool made )
{
    std::unique_lock<std::mutex> lock( m_loadMutex );
    m_loadCv.wait( lock, [&] { return !m_onCard || m_device.load() != device; } );
    if ( !m_deviceOpen || m_device.load() != device || m_external != made ) return false;
    m_onCard = true;
    return true;
}

/** @brief Lets go of the card. */
void Engine::leaveCard()
{
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_onCard = false;
    }
    m_loadCv.notify_all();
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

const char *layerName( int layer )
{
    static const char *const names[NumLayers] = { "Conductor", "Brain 2", "Played", "Figures",
                                                  "Drops",     "Bed",     "Floor",  "Sky" };
    return layer >= 0 && layer < NumLayers ? names[layer] : "";
}

void Engine::setLayerMix( unsigned muteMask, unsigned soloMask )
{
    constexpr unsigned all = ( 1u << NumLayers ) - 1u;
    m_layerMute.store( muteMask & all, std::memory_order_relaxed );
    m_layerSolo.store( soloMask & all, std::memory_order_relaxed );
}

bool Engine::layersAtOne( int first, int last ) const
{
    for ( int k = first; k < last; ++k )
        if ( m_layerFrom[k] != 1.0f || m_layerGain[k] != 1.0f ) return false;
    return true;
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
        if ( r >= m_silentFrom.load( std::memory_order_relaxed ) ) break;   // the card is gone and the sound has ended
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

void Engine::noteOn( int note, float velocity, int offset, int channel )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 0, note, std::clamp( velocity, 0.0f, 1.0f ), stampFor( offset ), channel };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::noteOff( int note, int offset, int channel )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 1, note, 0.0f, stampFor( offset ), channel };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::expression( int channel, int kind, float value, int offset )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( head - m_qTail.load( std::memory_order_acquire ) >= QueueSize || kind < 0 || kind > 2 ) return;
    m_queue[head & ( QueueSize - 1 )] = { 3 + kind, std::clamp( channel, 0, 16 ), value, stampFor( offset ), channel };
    m_qHead.store( head + 1, std::memory_order_release );
}

float Engine::playedCents( int note ) const
{
    for ( const auto &v : m_voices )
        if ( v.m_note == note && v.m_source == 0 && !v.m_releasing ) return v.m_offCents;
    return 0.0f;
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
        if ( out >= m_silentFrom.load( std::memory_order_acquire ) )
        {   // the card is gone (cardError): silence, and no underrun
            std::fill( L + done, L + done + len, 0.0f );
            std::fill( R + done, R + done + len, 0.0f );
            m_outPos.store( out + len, std::memory_order_release );
            done += len;
            continue;
        }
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
        for ( int i = 0; m_dryGain < 1.0f && i < take; ++i )
        {   // back after a callback not filled
            m_dryGain = std::min( 1.0f, m_dryGain + DryRise );
            L[done + i] *= m_dryGain;
            R[done + i] *= m_dryGain;
        }
        if ( take > 0 )
        {
            m_lastOut[0] = L[done + take - 1];
            m_lastOut[1] = R[done + take - 1];
        }
        if ( take < len )
        {   // the last sample falls away instead of breaking off (25.12.2026: a card that hangs empties the ring first)
            for ( int i = take; i < len; ++i )
            {
                L[done + i] = m_lastOut[0] *= DryFall;
                R[done + i] = m_lastOut[1] *= DryFall;
            }
            m_dryGain = 0.0f;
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
        const bool mpe = m_cur[ParamIdE::MPE_ON] >= 0.5f;
        if ( e.m_type == 0 )
            startVoice( e.m_note, e.m_vel, 0, e.m_channel );
        else if ( e.m_type == 1 )
            stopVoice( e.m_note, 0, mpe ? e.m_channel : 0 );
        else if ( e.m_type >= 3 )
        {   // plan I phase 5: a bend, a pressure, a slide -- with MPE a channel's own (its notes'), else everyone's
            const int ch = std::clamp( e.m_note, 0, 16 );
            float    *chan = e.m_type == 3 ? m_chanBend : e.m_type == 4 ? m_chanPress : m_chanSlide;
            float    &all = e.m_type == 3 ? m_globalBend : e.m_type == 4 ? m_globalPress : m_globalSlide;
            const float x = e.m_type == 3 ? std::clamp( e.m_vel, -1.0f, 1.0f ) : std::clamp( e.m_vel, 0.0f, 1.0f );
            if ( mpe && ch >= 2 )
            {
                chan[ch] = x;
                for ( auto &v : m_voices )
                    if ( v.m_note >= 0 && v.m_source == 0 && v.m_channel == ch )
                        ( e.m_type == 3 ? v.m_mpeBend : e.m_type == 4 ? v.m_press : v.m_slide ) = x;
            }
            else
                all = x;
        }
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
 * @param[in] source  0 played, 1 the conductor, 4 the second conductor
 * @param[in] channel  MIDI channel, 0 none (the conductors)
 */
void Engine::startVoice( int note, float vel, int source, int channel )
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
    m_noteStarted = true;   // the Retrigger LFOs start over (plan I)
    m_lastVelocity = vel;
    // Portamento (plan I phase 4): from the pitch of its source's last note to its own, linearly in cents
    const int   last = m_lastNote[source & 7];
    const float porta = m_cur[ParamIdE::PORTAMENTO];
    m_lastNote[source & 7] = note;
    m_randomNote = m_auxRng.bipolar();   // Random per Note: one draw a note (the drifts' dice, not the grains')
    Voice &v = m_voices[best];
    v = Voice{};
    v.m_note = note;
    v.m_source = source;
    v.m_channel = channel;
    if ( channel >= 1 && channel <= 16 )
    {   // MPE: a note takes its channel's hand as it stands (the bend may come before the key)
        v.m_mpeBend = m_chanBend[channel];
        v.m_press = m_chanPress[channel];
        v.m_slide = m_chanSlide[channel];
    }
    if ( porta > 0.0f && last >= 0 && last != note )
    {
        v.m_porta = 100.0f * static_cast<float>( last - note ) + centsOf( last ) - centsOf( note );
        v.m_portaRate = std::fabs( v.m_porta ) / porta;
    }
    v.m_vel = vel;
    v.m_age = ++m_voiceClock;
    // low notes near the middle, high ones wider
    const float spread = std::clamp( ( note - 36 ) / 48.0f, 0.15f, 1.0f );
    v.m_pan = spread * m_rng.bipolar() * ( 0.6f + PanOut * m_cur[ParamIdE::PLANE_DEPTH] );
    v.m_untilNext = m_rng.uniform() * m_cfg.m_gpuBlock;
    for ( float &w : v.m_walk ) w = m_rng.bipolar();
    // Phase 7.3: its plane. A note played by hand stands near; of the conductor's, the first free near place (two
    // from four voices on), then two far ones, then the middle -- one or two voices that stand somewhere close, a field
    // behind them. No dice: Depth 0 plays as before.
    int nearN = 0, farN = 0, others = 0;
    for ( const auto &o : m_voices )
        if ( &o != &v && o.m_note >= 0 && !o.m_releasing )
        {
            ++others;
            nearN += o.m_plane == 0 ? 1 : 0;
            farN += o.m_plane == 2 ? 1 : 0;
        }
    v.m_plane = source == 4                                          ? 2   // the second conductor: the far plane (7.5)
                : source == 0 || nearN < ( others + 1 >= 4 ? 2 : 1 ) ? 0
                : farN < 2                                           ? 2
                                                                     : 1;
    // the cast (27.11.2026): a conductor's note may be a guest's; a key's stays home's
    if ( source == 1 || source == 4 )
    {
        v.m_sound = castSound( note, source );
        v.m_guest = v.m_sound > 0 ? m_place[static_cast<size_t>( v.m_sound - 1 )].m_hash : 0u;
        // Form (PLAN_MOTION M4; its shapes 31.12.2026): where a piece stands low softer, farther by up to Form x 0.2 and,
        // by a light of its own, darker (never brighter than the preset); at its height a little louder,
        // on the average at the preset's level.
        const float form = m_cur[ParamIdE::PIECE_FORM];
        v.m_brightMul = m_brain.formBright( form );
        v.m_farAdd = m_brain.formFar( form );
        v.m_formGain = dbToGain( m_brain.formGainDb( form ) );
        // Vary (M6): every note a little different, from dice of its own (none drawn at 0)
        const float vary = m_cur[ParamIdE::NOTE_VARY];
        if ( vary > 0.0f )
        {
            v.m_brightMul *= 1.0f + 0.15f * vary * m_varyRng.bipolar();
            v.m_detuneMul = 1.0f + 0.25f * vary * m_varyRng.bipolar();
            v.m_attackMul = std::pow( 0.75f * std::exp2( m_varyRng.uniform() ), vary );   // x0.75 .. x1.5 at 1
            v.m_farAdd += 0.08f * vary * m_varyRng.bipolar();
            v.m_swellDb = 2.0f * vary * ( 0.5f + 0.5f * m_varyRng.uniform() );
            v.m_swellRate = 1.0f / ( 20.0f + 40.0f * m_varyRng.uniform() );
            v.m_swellPhase = TwoPi * m_varyRng.uniform();
        }
    }
    // Vel to Attack (plan I, Noctuary's Voice.cpp): a hard note arrives sooner, a soft one later, x4 at the ends
    const float velAttack = m_cur[ParamIdE::VEL_ATTACK];
    if ( velAttack != 0.0f )
        v.m_attackMul *= std::pow( 4.0f, velAttack * ( 0.5f - std::clamp( vel, 0.0f, 1.0f ) ) * 2.0f );
}

/**
 * @brief The guests' places that can play now: filled, loaded into the generation births choose from, Cast on.
 * @return bit k set for place k (1 .. MaxGuests)
 */
unsigned Engine::castReady() const
{
    if ( m_cur[ParamIdE::CAST_ON] < 0.5f ) return 0u;
    const int gen = m_currentGen.load( std::memory_order_relaxed );
    if ( gen < 0 ) return 0u;
    unsigned ready = 0u;
    for ( int k = 0; k < MaxGuests; ++k )
    {
        const size_t g = static_cast<size_t>( gen * MaxGuests + k );
        const auto  &place = m_place[static_cast<size_t>( k )];
        if ( place.m_hash != 0u && m_genGuest[g].load( std::memory_order_relaxed ) == place.m_hash &&
             m_genGuestHi[g].load( std::memory_order_relaxed ) > m_genGuestLo[g].load( std::memory_order_relaxed ) )
            ready |= 1u << ( k + 1 );
    }
    return ready;
}

/**
 * @brief The sound of a conductor's new note (PLAN_MOTION M3): forced, else the cast's by register or by conductor.
 * @param[in] note    MIDI note
 * @param[in] source  1 the first conductor, 4 the second
 * @return 0 home, 1 .. MaxGuests a guest's place
 */
int Engine::castSound( int note, int source )
{
    const unsigned ready = castReady();
    if ( ready == 0u ) return 0;   // no guests: no draw, the instrument as before
    const int force = m_castForce.load( std::memory_order_relaxed );
    if ( force >= 0 ) return force > 0 && ( ready >> force & 1u ) ? force : 0;
    // the split: the middle of the lowest and the highest note the conductors may play
    int lo = std::min( m_bp.m_low, m_bp.m_high ), hi = std::max( m_bp.m_low, m_bp.m_high );
    if ( m_brain2On )
    {
        lo = std::min( lo, m_bp2.m_low );
        hi = std::max( hi, m_bp2.m_high );
    }
    return m_cast.choose( source == 4, m_brain2On, note, 0.5f * static_cast<float>( lo + hi ),
                          m_cur[ParamIdE::CAST_SPLIT], ready );
}

void Engine::setCastPool( const std::vector<CastGuest> &guests )
{
    {
        std::lock_guard<std::mutex> lock( m_castMutex );
        m_castPending.assign( guests.begin(), guests.begin() + std::min<size_t>( guests.size(), MaxGuests ) );
    }
    m_castDirty.store( true, std::memory_order_release );
}

void Engine::publishCastPicture()
{
    // Relaxed atomics: a picture may tear between two notes and it never matters.
    int head = ( std::clamp( m_brain.pieceGrade(), -1, 14 ) + 1 ) | ( m_cur[ParamIdE::CAST_ON] >= 0.5f ? 1 << 4 : 0 );
    for ( int k = 0; k < MaxGuests; ++k )
    {
        const GuestPlace &place = m_place[static_cast<size_t>( k )], &want = m_placeWant[static_cast<size_t>( k )];
        if ( place.m_hash != 0u ) head |= 1 << ( 5 + k );
        if ( want.m_hash != place.m_hash || want.m_guest.m_name != place.m_guest.m_name ) head |= 1 << ( 8 + k );
    }
    m_picHead.store( head, std::memory_order_relaxed );
    m_picPiece.store( m_brain.pieceCount(), std::memory_order_relaxed );
    m_picPhase.store( static_cast<float>( m_brain.piecePhase() ), std::memory_order_relaxed );
    m_picArc.store( m_brain.pieceArc(), std::memory_order_relaxed );
    int n = 0;
    for ( const auto &v : m_voices )
    {
        if ( n >= CastPicture::MaxNotes ) break;
        if ( v.m_note < 0 || ( v.m_source != 1 && v.m_source != 4 ) || v.m_env < 0.01f ) continue;
        const auto gain = static_cast<std::uint32_t>( std::clamp( v.m_env, 0.0f, 1.0f ) * 255.0f );
        m_picNotes[static_cast<size_t>( n++ )].store(
            static_cast<std::uint32_t>( v.m_note & 127 ) | ( static_cast<std::uint32_t>( v.m_sound & 3 ) << 7 ) |
                ( ( v.m_source == 4 ? 2u : 1u ) << 9 ) | ( gain << 11 ),
            std::memory_order_relaxed );
    }
    m_picCount.store( n, std::memory_order_relaxed );
}

CastPicture Engine::castPicture() const
{
    CastPicture p;
    const int   head = m_picHead.load( std::memory_order_relaxed );
    const int   ab = m_castView.load( std::memory_order_relaxed );
    p.m_a = ab / 16;
    p.m_b = ab % 16;
    p.m_grade = ( head & 15 ) - 1;
    p.m_on = ( head >> 4 ) & 1;
    for ( int k = 0; k < MaxGuests; ++k )
    {
        p.m_seated[k + 1] = ( head >> ( 5 + k ) ) & 1;
        p.m_waiting[k + 1] = ( head >> ( 8 + k ) ) & 1;
    }
    p.m_piece = m_picPiece.load( std::memory_order_relaxed );
    p.m_phase = m_picPhase.load( std::memory_order_relaxed );
    p.m_arc = m_picArc.load( std::memory_order_relaxed );
    p.m_count = std::clamp( m_picCount.load( std::memory_order_relaxed ), 0, CastPicture::MaxNotes );
    for ( int i = 0; i < p.m_count; ++i )
    {
        const std::uint32_t v = m_picNotes[static_cast<size_t>( i )].load( std::memory_order_relaxed );
        p.m_note[i] = static_cast<int>( v & 127u );
        p.m_sound[i] = static_cast<int>( ( v >> 7 ) & 3u );
        p.m_source[i] = static_cast<int>( ( v >> 9 ) & 3u );
        p.m_gain[i] = static_cast<float>( ( v >> 11 ) & 255u ) / 255.0f;
    }
    return p;
}

std::string Engine::castName( int sound ) const
{
    if ( sound < 1 || sound > MaxGuests ) return {};
    std::lock_guard<std::mutex> lock( m_castNameMutex );
    return m_castNames[static_cast<size_t>( sound - 1 )];
}

/**
 * @brief Takes a pool set (setCastPool) and gives each guest's place to its new guest while no voice plays it.
 */
void Engine::takeCast()
{
    if ( m_castDirty.load( std::memory_order_acquire ) )
    {
        std::unique_lock<std::mutex> lock( m_castMutex, std::try_to_lock );
        if ( lock.owns_lock() )
        {
            m_castDirty.store( false, std::memory_order_relaxed );
            for ( int k = 0; k < MaxGuests; ++k )
            {
                GuestPlace &w = m_placeWant[static_cast<size_t>( k )];
                w = GuestPlace{};
                if ( k >= static_cast<int>( m_castPending.size() ) ) continue;
                w.m_guest = m_castPending[static_cast<size_t>( k )];
                const ParamValues &gv = w.m_guest.m_values;
                w.m_palette = static_cast<int>( gv[ParamIdE::PALETTE] );
                w.m_clips = std::clamp( static_cast<int>( gv[ParamIdE::PALETTE_CLIPS] ), 1, GuestClips );
                w.m_seed = static_cast<int>( gv[ParamIdE::PALETTE_SEED] );
                w.m_key = corpusKey( w.m_palette, w.m_clips, w.m_seed );
                std::uint32_t h = 2166136261u;
                for ( const char c : w.m_key ) h = ( h ^ static_cast<unsigned char>( c ) ) * 16777619u;
                w.m_hash = h | 1u;   // never 0: 0 is home
            }
        }
    }
    for ( int k = 0; k < MaxGuests; ++k )
    {
        const GuestPlace &w = m_placeWant[static_cast<size_t>( k )];
        GuestPlace       &place = m_place[static_cast<size_t>( k )];
        if ( w.m_hash == place.m_hash && w.m_guest.m_name == place.m_guest.m_name ) continue;
        bool busy = false;   // a voice still plays the place (releasing ones too): the new guest waits
        for ( const auto &v : m_voices )
            busy = busy || ( v.m_note >= 0 && v.m_sound == k + 1 );
        if ( busy ) continue;
        // a guest another place holds, or an earlier place takes too, is not loaded twice: the place stays as it
        // is until the pool offers one that is nowhere else
        bool elsewhere = false;
        for ( int j = 0; j < MaxGuests && w.m_hash != 0u; ++j )
        {
            const size_t at = static_cast<size_t>( j );
            elsewhere = elsewhere || ( j != k && m_place[at].m_hash == w.m_hash ) ||
                        ( j < k && m_placeWant[at].m_hash == w.m_hash );
        }
        // (two presets may share palette, clips and seed under two names: a place that waited for such a guest
        // would keep a guest of the pool before for good, so it empties instead)
        if ( elsewhere && place.m_hash == 0u ) continue;   // empty already
        place = elsewhere ? GuestPlace{} : w;
        std::lock_guard<std::mutex> lock( m_castNameMutex );
        m_castNames[static_cast<size_t>( k )] = place.m_hash != 0u ? place.m_guest.m_name : std::string();
    }
}

/**
 * @brief Lets go of a voice.
 * @param[in] note    MIDI note
 * @param[in] source  0 played, 1 the conductor, 4 the second conductor
 * @param[in] channel  only a voice of this MIDI channel, 0 any
 */
void Engine::stopVoice( int note, int source, int channel )
{
    for ( auto &v : m_voices )
        if ( v.m_note == note && v.m_source == source && !v.m_releasing &&
             ( channel == 0 || v.m_channel == 0 || v.m_channel == channel ) )
            v.m_releasing = true;
}

/**
 * @brief The conductors' knobs as this block reads them: the first one's, and the second's from them (Phase 7.5).
 *
 * The second is Empyrean's Brain 2: the first one's knobs, its holds twice as long, its own pace and density, always
 * Free -- a slow background; its register the first one's moved by the interval, kept above the ground's octave (the
 * ground holds the octave from C2) and an octave wide at the least.
 */
void Engine::readBrainParams()
{
    m_bp.m_on = m_cur[ParamIdE::AUTO] >= 0.5f;
    m_bp.m_mode = m_cur[ParamIdE::AUTO_MODE] >= 0.5f ? BrainModeE::CHORDS : BrainModeE::FREE;
    m_bp.m_density = static_cast<int>( m_cur[ParamIdE::AUTO_NOTES] );
    m_bp.m_rateSeconds = m_cur[ParamIdE::AUTO_RATE];
    m_bp.m_low = static_cast<int>( m_cur[ParamIdE::AUTO_LOW] );
    m_bp.m_high = static_cast<int>( m_cur[ParamIdE::AUTO_HIGH] );
    m_bp.m_consonance = m_cur[ParamIdE::CONSONANCE];
    m_bp.m_wander = m_cur[ParamIdE::WANDER];
    // the conductor's own knobs (13.11.2026, Noctuary's ClusterBrain): holds, the chords' exchange, its character
    m_bp.m_holdMin = m_cur[ParamIdE::BRAIN_HOLD_MIN];
    m_bp.m_holdMax = std::max( m_cur[ParamIdE::BRAIN_HOLD_MAX], m_bp.m_holdMin );
    m_bp.m_voiceLead = m_cur[ParamIdE::AUTO_LEAD];
    m_bp.m_chordTension = m_cur[ParamIdE::AUTO_TENSION];
    m_bp.m_rootMove = m_cur[ParamIdE::AUTO_ROOT_MOVE];
    m_bp.m_rootEvery = std::max( m_cur[ParamIdE::BRAIN_ROOT_EVERY], 1.0f );   // Phase 7.5 (Noctuary 1dd4675)
    m_bp.m_frame = m_cur[ParamIdE::BRAIN_FRAME];   // the harmonic frame (25.11.2026); the second conductor copies it
    m_bp.m_form = m_cur[ParamIdE::PIECE_FORM];     // Form (27.11.2026, PLAN_MOTION M4): both conductors
    // A piece's plan (31.12.2026, Noctuary's docs/ARRANGEMENT.md): its shape, who rests in it, its chords
    m_bp.m_shape = static_cast<int>( std::lround( m_cur[ParamIdE::PIECE_SHAPE] ) );
    m_bp.m_rests = m_cur[ParamIdE::PIECE_RESTS];
    m_bp.m_pieceKind = m_pieceKindForced >= 0 ? m_pieceKindForced : static_cast<int>( std::lround( m_cur[ParamIdE::PIECE_HARMONY] ) );
    m_bp.m_scaleSerial = m_scaleSerial;
    m_bp.m_answer = 0.0f;                          // Answer (M7) is the second conductor's
    m_bp.m_pace = m_cur[ParamIdE::BRAIN_PACE];     // Pace (27.11.2026): both conductors, 1 as before
    m_bp.m_smooth = m_cur[ParamIdE::BRAIN_SMOOTH];
    m_bp.m_harmonic = m_cur[ParamIdE::BRAIN_HARMONIC];
    m_bp.m_key = m_cur[ParamIdE::BRAIN_KEY];
    m_bp.m_even = m_cur[ParamIdE::BRAIN_EVEN];
    m_bp.m_spacing = m_cur[ParamIdE::BRAIN_SPACING];
    m_bp.m_cascade = m_cur[ParamIdE::BRAIN_CASCADE];
    m_bp.m_surprise = m_cur[ParamIdE::BRAIN_SURPRISE];
    m_bp.m_homeostat = m_cur[ParamIdE::BRAIN_HOMEOSTAT];
    m_bp.m_dejavu = m_cur[ParamIdE::BRAIN_DEJAVU];
    m_bp.m_loop = std::clamp( static_cast<int>( m_cur[ParamIdE::BRAIN_LOOP] + 0.5f ), 1, 16 );
    m_bp.m_spread = m_cur[ParamIdE::BRAIN_SPREAD];
    m_bp.m_bias = m_cur[ParamIdE::BRAIN_BIAS];
    m_bp.m_layers = m_cur[ParamIdE::BRAIN_LAYERS];
    m_bp.m_bassHold = m_cur[ParamIdE::BRAIN_BASS_HOLD];
    m_bp.m_topSoft = m_cur[ParamIdE::BRAIN_TOP_SOFT];
    m_bp.m_thirds = m_cur[ParamIdE::BRAIN_THIRDS];
    m_bp.m_seventh = m_cur[ParamIdE::BRAIN_SEVENTH];
    m_bp.m_scale = &m_scale;
    m_bp.m_scaleRootHz = frequencyOf( 60 + m_rootPc );
    // How long a voice takes to arrive, for the arrival repairs (plan F1b, 20.11.2026): a conductor's voice rises
    // linearly over Attack as modulated (scheduleVoice), its velocity scaling that by Vel to Attack (plan I).
    // Both conductors' voices share it (the second's copy below). Nothing reads them while the mask is 0.
    m_bp.m_arrive = m_arriveMask.load( std::memory_order_relaxed );
    m_bp.m_attack = m_cur[ParamIdE::ATTACK];
    m_bp.m_velAttack = m_cur[ParamIdE::VEL_ATTACK];   // plan I (04.12.2026): Noctuary's curve, startVoice
    // The rest a pitch keeps after it is let go before the conductor may take it again (21.11.2026, Empyrean cd1bad8).
    // Zodiacal had no knob for it and kept none, so a note let go could be struck again at the next decision: 41 % of
    // the conductors' onsets over the audit's 400 presets struck a pitch let go less than 30 s before. Nine tenths of
    // the rate and thirty seconds at the least, two minutes at the most -- but for a conductor that hurries no more than
    // four of its decisions, or a narrow register would empty. The second conductor by its own rate, below.
    // Thirty seconds again at any pace (29.11.2026, evening): at Rich's pace -- a decision every two seconds -- the rest
    // had shrunk to eight, and Empyrean's conductors struck 54 .. 86 % of their notes on a pitch let go less than thirty
    // seconds before, the fault Rene heard on H-Beta Bell. The frame now lets the mode's tones in over 200 Hz, so a
    // register has the pitches to rest.
    auto pitchRest = []( float rate ) { return std::min( std::max( 0.9f * rate, 30.0f ), 120.0f ); };
    m_bp.m_retrigger = pitchRest( m_bp.m_rateSeconds );

    m_brain2On = m_cur[ParamIdE::BRAIN2_ON] >= 0.5f;
    m_brain2Interval = static_cast<int>( std::lround( m_cur[ParamIdE::BRAIN2_INTERVAL] ) );
    // the notes let go count while they sound out (ClusterBrain::tailWeight, 22.12.2026); the envelope is at -60 dB after its
    // release, so at -43 dB after 0.72 of it
    m_bp.m_tailSeconds = 0.72f * m_cur[ParamIdE::RELEASE];
    m_bp2 = m_bp;
    m_bp2.m_on = m_brain2On;
    m_bp2.m_mode = BrainModeE::FREE;
    m_bp2.m_density = std::clamp( static_cast<int>( std::lround( m_cur[ParamIdE::BRAIN2_NOTES] ) ), 1, 6 );
    m_bp2.m_rateSeconds = m_cur[ParamIdE::BRAIN2_RATE];
    m_bp2.m_answer = m_cur[ParamIdE::BRAIN2_ANSWER];
    m_bp2.m_retrigger = pitchRest( m_bp2.m_rateSeconds );
    m_bp2.m_holdMin = 2.0f * m_bp.m_holdMin;
    m_bp2.m_holdMax = 2.0f * m_bp.m_holdMax;
    const int lo = std::min( m_bp.m_low, m_bp.m_high ), hi = std::max( m_bp.m_low, m_bp.m_high );
    m_bp2.m_low = std::clamp( lo + m_brain2Interval, Brain2Lowest, 96 );
    m_bp2.m_high = std::clamp( hi + m_brain2Interval, m_bp2.m_low + 12, 108 );
    readNearParams();
}

double Engine::frequencyOf( int note ) const
{
    // plan I phase 4: A4, the keys' map, the purity (a share of the scale's cents off twelve equal steps), the
    // transposition and the tide; at their defaults exactly the scale at 440 Hz as before
    double f = scaleFrequency( m_scale, note, 60 + m_rootPc, m_refA4, m_snapKeys );
    if ( m_purity < 1.0f )
    {
        // towards the semitone the degree stands at, not the key pressed (22.12.2026, as in Noctuary): a key that is no
        // degree of the scale snaps to one, and drawn back towards itself it stood (1 - Purity) semitones beside it
        const double key = f > 0.0 ? std::round( 12.0 * std::log2( f / m_refA4 ) ) : note - 69.0;
        const double et = m_refA4 * std::exp2( key / 12.0 );
        if ( f > 0.0 ) f = et * std::pow( f / et, static_cast<double>( std::max( m_purity, 0.0f ) ) );
    }
    if ( m_pitchMul != 1.0 ) f *= m_pitchMul;
    return f;
}

void Engine::seedConductors( std::uint64_t seed )
{
    m_rng.seed( seed );
    m_brain.reset( m_rng.fork(), 48 + std::clamp( static_cast<int>( m_cur[ParamIdE::ROOT] ), 0, 11 ) );
    // the second conductor's dice from the seed alone: switching it on moves nothing else (Phase 7.5)
    m_brain2.reset( ( static_cast<std::uint64_t>( seed ) * 0x9E3779B97F4A7C15ull ) ^ 0x2B2A1Full,
                    36 + std::clamp( static_cast<int>( m_cur[ParamIdE::ROOT] ), 0, 11 ) );
    // the figures' dice from the seed alone as well (Phase 7.5)
    m_figRng.seed( ( static_cast<std::uint64_t>( seed ) * 0xD1B54A32D192ED03ull ) ^ 0xF16Full );
    // the bed's as well (01.12.2026): a voice plays as a few strands, each keeping its draw for seconds, and with the
    // bed drawing from the voices' dice, the bed on or off gave its voice other strands -- 6 dB of its power
    m_bedRng.seed( ( static_cast<std::uint64_t>( seed ) * 0xBF58476D1CE4E5B9ull ) ^ 0xBEDull );
    clearFigures();
    // the near events' dice from the seed alone too (26.11.2026; Noctuary's constant)
    m_near.reset( 0x4E454152ull + static_cast<std::uint64_t>( seed ) + 1 );
    // the cast's dice from the seed alone (27.11.2026): with no guests it never draws
    m_cast.reset( ( static_cast<std::uint64_t>( seed ) * 0xBF58476D1CE4E5B9ull ) ^ 0xCA57ull );
    m_varyRng.seed( ( static_cast<std::uint64_t>( seed ) * 0x94D049BB133111EBull ) ^ 0x7A12ull );
    m_castChanges.store( 0 );
    m_nearEventsView.store( 0 );
    m_nearNotes.store( 0 );
    m_nearHolds = false;
    m_figPlayed.store( 0 );
    m_figClash.store( 0 );
    m_figTones.store( 0 );
    m_figMoved.store( 0 );
    m_figLeft.store( 0 );
}

void Engine::auditConductor( double seconds, double dt,
                             const std::function<void( double, int, const BrainEvent & )> &sink )
{
    for ( int i = 0; i < NumParams; ++i ) m_cur.m_v[i] = m_params[i].load( std::memory_order_relaxed );
    refreshTuning();
    readBrainParams();
    if ( m_fillAsked.exchange( false ) )
    {   // as the block takes it (granular_brain_audit asks, as zodi_render does; the selftests do not)
        if ( m_bp.m_on ) m_brain.requestFill();
        if ( m_bp2.m_on ) m_brain2.requestFill();
    }
    auto       freqOf = [this]( int note ) { return frequencyOf( note ); };
    double     t = 0.0;
    int        phraseNote = -1;   // the near Phrase's note as the audit hears it
    const long steps = static_cast<long>( seconds / dt );
    for ( long i = 0; i < steps; ++i )
    {
        m_brain.listenTo( m_brain2On ? &m_brain2 : nullptr, freqOf );
        m_brain.update( dt, m_bp, -1, freqOf, [&]( const BrainEvent &e ) { sink( t, 1, e ); } );
        m_brain2.setRoot( std::clamp( m_brain.root() + m_brain2Interval, 0, 127 ) );
        m_brain2.listenTo( &m_brain, freqOf );
        m_brain2.followFrame( &m_brain );   // the second conductor keeps to the first one's chord (25.11.2026)
        m_brain2.update( dt, m_bp2, -1, freqOf, [&]( const BrainEvent &e ) { sink( t, 2, e ); } );
        stepFigures(
            dt,
            [&]( int note, float vel, int )
            {
                sink( t, 3, BrainEvent{ BrainEvent::TypeE::NOTE_ON, note, vel } );
                return true;
            },
            [&]( int note ) { sink( t, 3, BrainEvent{ BrainEvent::TypeE::NOTE_OFF, note, 0.0f } ); } );
        stepNear( dt,
                  [&]( const NearNote &e )
                  {   // a Phrase's slide is heard as the next note: the one it leaves ends, the one it reaches begins
                      if ( e.m_type == NearNote::TypeE::ON )
                      {
                          sink( t, 3, BrainEvent{ BrainEvent::TypeE::NOTE_ON, e.m_note, e.m_velocity } );
                          phraseNote = m_near.kind() == 1 ? e.m_note : -1;
                      }
                      else if ( e.m_type == NearNote::TypeE::OFF )
                      {
                          sink( t, 3, BrainEvent{ BrainEvent::TypeE::NOTE_OFF, e.m_note, 0.0f } );
                          if ( e.m_note == phraseNote ) phraseNote = -1;
                      }
                      else if ( e.m_type == NearNote::TypeE::GLIDE && phraseNote >= 0 && e.m_note != phraseNote )
                      {
                          sink( t, 3, BrainEvent{ BrainEvent::TypeE::NOTE_OFF, phraseNote, 0.0f } );
                          sink( t, 3, BrainEvent{ BrainEvent::TypeE::NOTE_ON, e.m_note, 0.7f } );
                          phraseNote = e.m_note;
                      }
                  } );
        t += dt;
    }
}

// ---- the figures (Phase 7.5, Empyrean's of 11.11.2026): the near tones

/**
 * @brief The conductors' notes as they sound, the second's after the first's.
 * @param[out] notes  receives up to ClusterBrain::Slots notes
 * @return how many
 */
int Engine::conductorsSounding( int *notes ) const
{
    float vels[ClusterBrain::Slots];
    int   n = m_brain.soundingNotes( notes, vels );
    if ( m_brain2On )
    {
        int       more[ClusterBrain::Slots];
        const int m = m_brain2.soundingNotes( more, vels );
        for ( int k = 0; k < m && n < ClusterBrain::Slots; ++k )
            if ( std::find( notes, notes + n, more[k] ) == notes + n ) notes[n++] = more[k];
    }
    return n;
}

/**
 * @brief Two notes' distance as the tuning plays them, folded into the octave.
 * @param[in] a  MIDI note
 * @param[in] b  MIDI note
 * @return cents, 0 .. 600
 */
double Engine::centsApart( int a, int b ) const
{
    const double c = std::fmod( std::fabs( 1200.0 * std::log2( frequencyOf( a ) / frequencyOf( b ) ) ), 1200.0 );
    return std::min( c, 1200.0 - c );
}

/**
 * @brief Whether two notes rub: a semitone, a major seventh or a tritone apart, as the tuning plays them.
 * @param[in] a  MIDI note
 * @param[in] b  MIDI note
 * @return true when they rub
 */
bool Engine::rubs( int a, int b ) const
{
    const double c = centsApart( a, b );
    return ( c > 25.0 && c < 150.0 ) || c > 550.0;
}

/**
 * @brief How well a note fits the chord, in cents of what the tuning plays (not in keys: where a just scale's keys
 *        snap, a key is not the interval its number says).
 * @param[in] note   MIDI note
 * @param[in] chord  the conductors' notes
 * @param[in] n      how many
 * @return 3 on a chord tone, 1 consonant, 0.5 a whole tone or minor seventh from one, 0 rubbing
 */
float Engine::figureFit( int note, const int *chord, int n ) const
{
    for ( int k = 0; k < n; ++k )
        if ( centsApart( note, chord[k] ) <= 25.0 ) return 3.0f;
    float w = 1.0f;
    for ( int k = 0; k < n; ++k )
    {
        const double c = centsApart( note, chord[k] );
        if ( c < 150.0 || c > 550.0 ) return 0.0f;   // a semitone, a major seventh, a tritone
        if ( c < 250.0 ) w = 0.5f;                   // a whole tone, a minor seventh
    }
    return w;
}

/**
 * @brief A figure's next note: steps before leaps, near its centre, fitting the chord, and none of the pitches it must
 *        not be (Empyrean 19./20.11.2026: by the pitch the tuning plays, within 25 cents -- keys snap in a just scale).
 * @param[in] around     the note before (or the centre)
 * @param[in] avoid      notes whose pitch it must not sound (the one before, a changed note's neighbours, the round's
 *                       notes that would still ring; -1 none)
 * @param[in] chordTone  it must be a chord tone (a figure begins and ends on one)
 * @param[in] centre     the figure's register
 * @param[in] chord      the conductors' notes
 * @param[in] n          how many
 * @return MIDI note; -1 when nothing but such a pitch is left
 */
int Engine::drawFigureNote( int around, const int ( &avoid )[FigureAvoid], bool chordTone, int centre, const int *chord,
                            int n )
{
    // by the size of the step, 0 .. 7 semitones: seconds and thirds, a fourth less, the tritone hardly, a fifth
    static const float Step[8] = { 0.6f, 1.0f, 1.0f, 0.8f, 0.8f, 0.5f, 0.15f, 0.35f };
    float              weight[15];
    float              total = 0.0f;
    auto               again = [&]( int c )
    {
        for ( const int a : avoid )
            if ( a >= 0 && std::fabs( 1200.0 * std::log2( frequencyOf( c ) / frequencyOf( a ) ) ) < 25.0 ) return true;
        return false;
    };
    for ( int d = -7; d <= 7; ++d )
    {
        const int c = around + d;
        float     w = 0.0f;
        if ( c >= 24 && c <= 108 && std::abs( c - centre ) <= 9 && !again( c ) )
        {
            const float fit = figureFit( c, chord, n );
            w = ( chordTone ? ( fit >= 3.0f ? 1.0f : 0.0f ) : fit ) * Step[std::abs( d )];
        }
        weight[d + 7] = w;
        total += w;
    }
    if ( total <= 0.0f )
    {   // nothing fits there: the chord tone nearest to it, in whatever octave, but not a pitch it must not be
        int best = -1, bestDist = 999;
        for ( int k = 0; k < n; ++k )
            for ( int o = -10; o <= 10; ++o )
            {
                const int c = chord[k] + 12 * o, dist = std::abs( c - around );
                if ( c >= 24 && c <= 108 && dist < bestDist && !again( c ) )
                {
                    bestDist = dist;
                    best = c;
                }
            }
        return best;
    }
    float u = m_figRng.uniform() * total;
    for ( int d = -7; d <= 7; ++d )
    {
        u -= weight[d + 7];
        if ( u < 0.0f ) return around + d;
    }
    return around;
}

/**
 * @brief A figure's register: a fifth over the middle of the conductor's, each figure a little apart.
 * @param[in] i  the figure
 * @return MIDI note
 */
int Engine::figureCentre( int i ) const
{
    static const int Offset[MaxFigures] = { 0, 7, -5, 12 };
    const int        lo = std::min( m_bp.m_low, m_bp.m_high ), hi = std::max( m_bp.m_low, m_bp.m_high );
    const int        reg = static_cast<int>( std::lround( m_cur[ParamIdE::FIGURE_REGISTER] ) );
    return std::clamp( std::min( ( lo + hi ) / 2 + 7 + Offset[std::clamp( i, 0, MaxFigures - 1 )], 79 ) + reg, 33, 99 );
}

/**
 * @brief Composes a figure anew: begun and ended on a chord tone, an arch of strengths, a pace now and then held.
 * @param[in] i      the figure
 * @param[in] chord  the conductors' notes
 * @param[in] n      how many
 */
void Engine::composeFigure( int i, const int *chord, int n )
{
    Figure   &f = m_figs[static_cast<size_t>( i )];
    const int centre = figureCentre( i );
    const int most = std::clamp( static_cast<int>( std::lround( m_cur[ParamIdE::FIGURE_NOTES] ) ), 1, FigureNotes );
    f.m_most = most;
    f.m_centre = centre;
    // The first figure is the long one; the others draw their length.
    f.m_count =
        i == 0 ? most : 1 + std::min( most - 1, static_cast<int>( m_figRng.uniform() * static_cast<float>( most ) ) );
    int          prev = -1;
    float        at = 0.0f;
    const double pace = figurePace(), ring = figureRing( pace );
    for ( int k = 0; k < f.m_count; ++k )
    {
        const size_t s = static_cast<size_t>( k );
        const bool   edge = k == 0 || k == f.m_count - 1;   // it begins and ends on a chord tone
        // Not the note before, nor a note of the round that would still ring when this one begins (Empyrean
        // d9c2fc3): it would be that note struck again, not a step -- and played so, it would be moved every round.
        int avoid[FigureAvoid];
        std::fill( std::begin( avoid ), std::end( avoid ), -1 );
        avoid[0] = prev;
        for ( int j = 0, a = 1; j < k && a < FigureAvoid; ++j )
            if ( static_cast<double>( at - f.m_at[static_cast<size_t>( j )] ) * pace < ring )
                avoid[a++] = f.m_note[static_cast<size_t>( j )];
        const int note = drawFigureNote( prev < 0 ? centre : prev, avoid, edge, centre, chord, n );
        if ( note < 0 )
        {   // nowhere to go but a pitch it must not be: the figure ends there
            f.m_count = std::max( k, 1 );
            if ( k == 0 ) f.m_note[0] = centre;
            break;
        }
        prev = note;
        f.m_note[s] = prev;
        // an arch: the middle of a figure is its strongest
        f.m_vel[s] = ( 0.55f + 0.35f * std::sin( Pi * ( static_cast<float>( k ) + 0.5f ) /
                                                 static_cast<float>( f.m_count ) ) ) *
                     ( 0.88f + 0.12f * m_figRng.uniform() );
        f.m_at[s] = at;
        // a pace to the next, now and then two (a held note), never quite even
        at += ( m_figRng.uniform() < 0.25f ? 2.0f : 1.0f ) * ( 1.0f + 0.1f * m_figRng.bipolar() );
    }
    // its place: the figures stand apart, left and right in turn, like players
    f.m_pan = ( 0.2f + 0.4f * m_figRng.uniform() ) * ( ( i % 2 == 0 ) == ( m_figRng.uniform() < 0.5f ) ? -1.0f : 1.0f );
    f.m_clock = 0.0;
    f.m_next = 0;
}

/**
 * @brief The figures by a block: their notes due, to the chord as both conductors sound it now (Empyrean's
 *        stepFigures). They rest when the conductor does.
 * @param[in] dt   seconds in the block
 * @param[in] on   plays a note (note, strength, figure); false when no voice is free -- the note is left out
 * @param[in] off  lets a note go
 */
void Engine::stepFigures( double dt, const std::function<bool( int, float, int )> &on,
                          const std::function<void( int )> &off )
{
    // What has rung out of hearing is forgotten; what has sounded its length is let go (its release rings on).
    for ( FigureGone &g : m_figGone )
        if ( g.m_note >= 0 && ( g.m_left -= static_cast<float>( dt ) ) <= 0.0f ) g.m_note = -1;
    for ( FigureHeld &h : m_figHeld )
        if ( h.m_note >= 0 && ( h.m_left -= static_cast<float>( dt ) ) <= 0.0f ) letFigureGo( h, off );
    const int want =
        m_bp.m_on ? std::clamp( static_cast<int>( std::lround( m_cur[ParamIdE::FIGURES] ) ), 0, MaxFigures ) : 0;
    if ( want <= 0 )
    {
        if ( m_figActive > 0 )
        {   // switched off: what sounds is let go, and they are composed anew the next time
            for ( FigureHeld &h : m_figHeld ) letFigureGo( h, off );
            for ( Figure &f : m_figs ) f.m_count = 0;
            m_figActive = 0;
        }
        return;
    }
    // The chord they play to: both conductors' notes as they sound. They enter once there is one.
    int       chord[ClusterBrain::Slots];
    const int n = conductorsSounding( chord );
    if ( n < 2 && m_figActive == 0 ) return;
    m_figActive = want;
    // The loops' lengths against the first's: in no simple ratio (the fourth root of two, three less the golden
    // ratio, the golden ratio), so the figures never meet the same way twice.
    static const double Ratio[MaxFigures] = { 1.0, 1.1892071, 1.3819660, 1.6180340 };
    const double        every = std::max( m_cur[ParamIdE::FIGURE_EVERY], 1.0f );
    const double        pace = figurePace();
    const int   most = std::clamp( static_cast<int>( std::lround( m_cur[ParamIdE::FIGURE_NOTES] ) ), 1, FigureNotes );
    const float attack = std::max( m_cur[ParamIdE::FIGURE_ATTACK], 0.001f );
    for ( int i = 0; i < MaxFigures; ++i )
    {
        Figure &f = m_figs[static_cast<size_t>( i )];
        if ( i >= want )
        {
            f.m_count = 0;
            continue;
        }
        if ( f.m_count == 0 )
        {
            if ( n < 2 ) continue;
            composeFigure( i, chord, n );
            // they enter one after the other, the first soon
            f.m_wait = every * ( 0.1 + 0.37 * i + 0.15 * static_cast<double>( m_figRng.uniform() ) );
        }
        else if ( ( f.m_most != most || std::abs( figureCentre( i ) - f.m_centre ) > 4 ) && n >= 2 )
        {   // the Notes knob moved, or the register: composed anew, where its loop stands
            const double clock = f.m_clock;
            composeFigure( i, chord, n );
            f.m_clock = clock;
            while ( f.m_next < f.m_count &&
                    static_cast<double>( f.m_at[static_cast<size_t>( f.m_next )] ) * pace < clock )
                ++f.m_next;   // what would have sounded already is not played late
        }
        if ( f.m_wait > 0.0 )
        {
            f.m_wait -= dt;
            continue;
        }
        f.m_clock += dt;
        while ( f.m_next < f.m_count &&
                f.m_clock >= static_cast<double>( f.m_at[static_cast<size_t>( f.m_next )] ) * pace )
        {
            const size_t k = static_cast<size_t>( f.m_next++ );
            int          note = f.m_note[k];
            if ( n > 0 && figureFit( note, chord, n ) <= 0.0f )
            {   // the harmony has moved under it: to the nearest note that fits (a chord tone first), and it stays
                int best = note;
                for ( int pass = 0; pass < 2 && best == note; ++pass )
                    for ( int d : { -1, 1, -2, 2, -3, 3 } )   // three: a key that snaps onto its neighbour is no move
                        if ( figureFit( note + d, chord, n ) >= ( pass == 0 ? 3.0f : 0.5f ) )
                        {
                            best = note + d;
                            break;
                        }
                f.m_note[k] = note = best;
            }
            // Never a pitch a figure still sounds (Empyrean d9c2fc3): held, or let go so lately that it rings on (22 dB
            // down) -- another figure's note, or one of this figure's own. Struck there it would be the same note
            // again, not a step. It goes to the nearest note that fits the chord and is free (a chord tone first) for
            // this time only -- the figure as composed stays -- and is left out where none is.
            if ( figureSounds( note ) )
            {
                int free = -1;
                for ( int pass = 0; pass < 2 && free < 0; ++pass )
                    for ( int d : { -1, 1, -2, 2, -3, 3 } )
                    {
                        const int c = note + d;
                        if ( figureFit( c, chord, n ) >= ( pass == 0 ? 3.0f : 0.5f ) && !figureSounds( c ) )
                        {
                            free = c;
                            break;
                        }
                    }
                if ( free < 0 )
                {
                    m_figLeft.fetch_add( 1, std::memory_order_relaxed );
                    continue;
                }
                m_figMoved.fetch_add( 1, std::memory_order_relaxed );
                note = free;
            }
            // Its place among the held notes: a free one, else the one nearest its end -- but not one that has not had
            // twice its attack yet (Empyrean f3cea79): that one is let sound, and the new note is left out.
            FigureHeld *slot = &m_figHeld[0];
            for ( FigureHeld &h : m_figHeld )
            {
                if ( h.m_note < 0 )
                {
                    slot = &h;
                    break;
                }
                if ( h.m_left < slot->m_left ) slot = &h;
            }
            if ( slot->m_note >= 0 && slot->m_hold - slot->m_left < 2.0f * attack ) continue;
            if ( !on( note, f.m_vel[k], i ) ) continue;   // a figure never takes a sounding voice
            // held for most of a pace (twice its attack at the least), then let go
            letFigureGo( *slot, off );
            slot->m_note = note;
            slot->m_hold = slot->m_left = figureHold( pace );
            m_figPlayed.fetch_add( 1, std::memory_order_relaxed );
            {   // what both conductors sound against it, as the tuning sounds it: the selftest's count (a chord tone
                // does not count -- a cluster's chord holds seconds of its own)
                int       all[ClusterBrain::Slots];
                const int na = conductorsSounding( all );
                bool      tone = false, rub = false;
                for ( int c = 0; c < na; ++c )
                {
                    tone = tone || centsApart( note, all[c] ) <= 25.0;
                    rub = rub || rubs( note, all[c] );
                }
                if ( rub && !tone ) m_figClash.fetch_add( 1, std::memory_order_relaxed );
                if ( tone ) m_figTones.fetch_add( 1, std::memory_order_relaxed );
            }
        }
        // The loop: as long as the knob says times the figure's own factor -- and as the figure itself at the least.
        const double period = std::max(
            every * Ratio[i], ( static_cast<double>( f.m_at[static_cast<size_t>( f.m_count - 1 )] ) + 1.5 ) * pace );
        if ( f.m_clock >= period )
        {
            f.m_clock -= period;
            f.m_next = 0;
            if ( n >= 2 && m_figRng.uniform() < m_cur[ParamIdE::FIGURE_CHANGE] )
            {   // it comes round changed: one note drawn anew, between its neighbours
                const int k =
                    std::min( f.m_count - 1, static_cast<int>( m_figRng.uniform() * static_cast<float>( f.m_count ) ) );
                const size_t s = static_cast<size_t>( k );
                const int    centre = figureCentre( i );
                const int    around = k > 0 ? f.m_note[s - 1] : f.m_count > 1 ? f.m_note[1] : centre;
                // not the note it was, nor either neighbour's pitch, nor a note of the round that rings when it begins
                // or still sounds when it rings (Empyrean 19./20.11.2026)
                int avoid[FigureAvoid];
                std::fill( std::begin( avoid ), std::end( avoid ), -1 );
                avoid[0] = f.m_note[s];
                int a = 1;
                if ( k > 0 ) avoid[a++] = f.m_note[s - 1];
                if ( k + 1 < f.m_count ) avoid[a++] = f.m_note[s + 1];
                const double ring = figureRing( pace );
                for ( int j = 0; j < f.m_count && a < FigureAvoid; ++j )
                    if ( j != k && std::abs( j - k ) > 1 &&
                         std::fabs( static_cast<double>( f.m_at[s] - f.m_at[static_cast<size_t>( j )] ) ) * pace < ring )
                        avoid[a++] = f.m_note[static_cast<size_t>( j )];
                const int note = drawFigureNote( around, avoid, k == 0 || k == f.m_count - 1, centre, chord, n );
                if ( note >= 0 ) f.m_note[s] = note;
            }
        }
    }
}

/**
 * @brief The figures' pace as they play it: Figure Pace, twice the Figure Attack at the least (Empyrean f3cea79) -- a
 *        note arrives before the next begins. A line under a long attack holds fewer notes rather than faster ones.
 * @return seconds from note to note
 */
double Engine::figurePace() const
{
    return std::max( static_cast<double>( std::max( m_cur[ParamIdE::FIGURE_PACE], 0.05f ) ),
                     2.0 * static_cast<double>( std::max( m_cur[ParamIdE::FIGURE_ATTACK], 0.001f ) ) );
}

/**
 * @brief How long a figure's note is held before it is let go: most of a pace and its attack, twice its attack at the
 *        least (it is let go only once it has arrived; Empyrean f3cea79).
 * @param[in] pace  the pace (figurePace)
 * @return seconds
 */
float Engine::figureHold( double pace ) const
{
    const float attack = std::max( m_cur[ParamIdE::FIGURE_ATTACK], 0.001f );
    return std::max( std::clamp( 0.8f * static_cast<float>( pace ), 0.2f, 4.0f ), attack ) + attack;
}

/**
 * @brief How long a figure's note is heard after it begins: held (figureHold), then until its release has taken it 22 dB
 *        down (figureSounds) -- a pitch of the round that would still ring when another note of the round begins is
 *        not composed there.
 * @param[in] pace  the pace (figurePace)
 * @return seconds
 */
double Engine::figureRing( double pace ) const
{
    return static_cast<double>( figureHold( pace ) ) +
           static_cast<double>( FigureRingShare * std::max( m_cur[ParamIdE::FIGURE_RELEASE], 0.05f ) );
}

/**
 * @brief Whether a figure sounds a pitch: a figure note held, or let go so lately that it is not yet 22 dB down, within
 *        25 cents as the tuning plays them now (Empyrean d9c2fc3; Zodiacal's release falls 60 dB over Figure Release,
 *        Empyrean's 43 dB, so the time is 22/60 of the release here where it is a half there).
 * @param[in] note  MIDI note
 * @return true when the pitch still sounds
 */
bool Engine::figureSounds( int note ) const
{
    const double hz = frequencyOf( note );
    auto         one = [&]( int other )
    { return other >= 0 && std::fabs( 1200.0 * std::log2( hz / frequencyOf( other ) ) ) < 25.0; };
    for ( const FigureHeld &h : m_figHeld )
        if ( one( h.m_note ) ) return true;
    for ( const FigureGone &g : m_figGone )
        if ( one( g.m_note ) ) return true;
    return false;
}

/**
 * @brief Lets a figure's held note go and keeps its pitch as ringing (m_figGone) until it is 22 dB down.
 * @param[in,out] h    the held note; free afterwards
 * @param[in]     off  lets a note go
 */
void Engine::letFigureGo( FigureHeld &h, const std::function<void( int )> &off )
{
    if ( h.m_note < 0 ) return;
    off( h.m_note );
    FigureGone *g = nullptr;   // a free place, else the one nearest its end
    for ( FigureGone &o : m_figGone )
        if ( g == nullptr || ( g->m_note >= 0 && ( o.m_note < 0 || o.m_left < g->m_left ) ) ) g = &o;
    g->m_note = h.m_note;
    g->m_left = FigureRingShare * std::max( m_cur[ParamIdE::FIGURE_RELEASE], 0.05f );
    h.m_note = -1;
}

/**
 * @brief Plays a figure's note on a voice of the figures' own: a free one, else the quietest letting go.
 * @param[in] note    MIDI note
 * @param[in] vel     its strength
 * @param[in] figure  the figure (its place)
 * @return false when every voice still holds its note
 */
bool Engine::startFigureVoice( int note, float vel, int figure )
{
    Voice *slot = nullptr;
    for ( auto &v : m_figVoices )
        if ( v.m_note < 0 )
        {
            slot = &v;
            break;
        }
    if ( slot == nullptr )
        for ( auto &v : m_figVoices )
            if ( v.m_releasing && ( slot == nullptr || v.m_env < slot->m_env ) ) slot = &v;
    if ( slot == nullptr ) return false;
    Voice &v = *slot;
    v = Voice{};
    v.m_note = note;
    v.m_source = 5;
    v.m_vel = vel;
    v.m_age = ++m_voiceClock;
    v.m_plane = 0;
    v.m_pan = std::clamp( m_figs[static_cast<size_t>( std::clamp( figure, 0, MaxFigures - 1 ) )].m_pan +
                              0.05f * m_figRng.bipolar(),
                          -1.0f, 1.0f );
    v.m_untilNext = 0.0;   // its first grain at once: a line's note begins when it is played
    for ( float &w : v.m_walk ) w = m_figRng.bipolar();
    return true;
}

/**
 * @brief Lets a figure's note go into its release.
 * @param[in] note  MIDI note
 */
void Engine::stopFigureVoice( int note )
{
    for ( auto &v : m_figVoices )
        if ( v.m_note == note && !v.m_releasing )
        {
            v.m_releasing = true;
            return;
        }
}

/** @brief Forgets the figures: composed anew, nothing held, their voices silent. */
void Engine::clearFigures()
{
    for ( Figure &f : m_figs ) f = Figure{};
    for ( FigureHeld &h : m_figHeld ) h = FigureHeld{};
    for ( FigureGone &g : m_figGone ) g = FigureGone{};
    for ( Voice &v : m_figVoices ) v = Voice{};
    m_figActive = 0;
    m_figMatch = 1.0f;
}

// ---- the near events (26.11.2026): Noctuary's Near.h -- a Phrase or a Sequence -- on the figure voices

/** @brief The near events' settings from the knobs; they sound with the conductor, and with the figures' sound. */
void Engine::readNearParams()
{
    const int kind = std::clamp( static_cast<int>( std::lround( m_cur[ParamIdE::NEAR_KIND] ) ), 0, NumNearKinds - 1 );
    m_np.m_level = m_bp.m_on && kind > 0 ? 1.0f : 0.0f;
    m_np.m_kind = kind == 2 ? 2 : 1;
    m_np.m_rate = m_cur[ParamIdE::NEAR_RATE];
    m_np.m_length = m_cur[ParamIdE::NEAR_LENGTH];
    m_np.m_approach = m_cur[ParamIdE::NEAR_APPROACH];
    m_np.m_distance = m_cur[ParamIdE::FIGURE_DEPTH];
    m_np.m_glide = m_cur[ParamIdE::NEAR_GLIDE];
    m_np.m_steps = static_cast<int>( std::lround( m_cur[ParamIdE::NEAR_STEPS] ) );
    m_np.m_stepSeconds = m_cur[ParamIdE::NEAR_STEP];
    m_np.m_mutation = m_cur[ParamIdE::NEAR_MUTATION];
    m_np.m_scatter = m_cur[ParamIdE::NEAR_SCATTER];
    m_np.m_attack = m_cur[ParamIdE::FIGURE_ATTACK];
    m_np.m_release = m_cur[ParamIdE::FIGURE_RELEASE];
}

/**
 * @brief Steps the near events (Near.h, Noctuary's, shared by the family) with what they need to know of the piece
 *        (Noctuary's stepNear; a Sequence's step is always free here, m_stepSync stays 0), and passes on what
 *        they ask of the conductors: no new onset while a Phrase speaks (and for a moment after), the root held under
 *        a Sequence.
 * @param[in] dt    seconds in the block
 * @param[in] emit  receives the events (nearEmit() in the render, a recorder in the audit)
 */
void Engine::stepNear( double dt, const std::function<void( const NearNote & )> &emit )
{
    if ( m_np.m_level <= 0.0f && !m_near.active() && !m_nearHolds ) return;
    NearInputs in;
    in.m_root = m_brain.root();
    in.m_count = conductorsSounding( in.m_cluster );
    in.m_excitation = m_brain.excitation();
    in.m_silence = m_brain.inSilence();
    in.m_rootAge = m_brain.rootAgeSeconds();
    in.m_sinceOnset = m_brain.sinceOnset();
    in.m_frameCentre = m_brain.frameCentre();
    in.m_frameChord = m_brain.frameChord();
    in.m_welcome = m_brain.pieceNear();   // the foreground comes in episodes (31.12.2026)
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 && v.m_releasing && ( v.m_source == 1 || v.m_source == 4 ) )
        {
            in.m_releasing = true;
            // what still rings of the chord that left (24.12.2026): the near line keeps clear of it as of the one that
            // sounds. Noctuary hears a crossfade's leaving engine there; here one engine plays through a journey, and
            // the leaving chord is its own voices letting go.
            if ( v.m_env >= NearTailHeard && in.m_fadeCount < 24 ) in.m_fadeHz[in.m_fadeCount++] = frequencyOf( v.m_note );
        }
    auto freqOf = [this]( int note ) { return frequencyOf( note ); };
    m_near.update( dt, m_np, in, freqOf, [this]( double fa, double fb ) { return m_bp.consonanceOf( fa, fb ); }, emit );
    m_nearEventsView.store( m_near.events(), std::memory_order_relaxed );
    const bool onsets = m_near.holding(), seq = m_near.sequenceRunning();
    m_brain.holdOnsets( onsets );
    m_brain2.holdOnsets( onsets );
    m_brain.holdRoot( seq );
    m_brain2.holdRoot( seq );
    m_nearHolds = onsets || seq;
}

/**
 * @brief Carries out a near event (Noctuary's nearEmit): a note begun, let go, slid to another (or bent: the meri), or
 *        moved between the planes.
 * @param[in] e  the event
 */
void Engine::nearEmit( const NearNote &e )
{
    switch ( e.m_type )
    {
    case NearNote::TypeE::ON: startNearVoice( e ); break;
    case NearNote::TypeE::OFF:
        for ( auto &v : m_figVoices )
            if ( v.m_source == NearSource && v.m_note == e.m_note && !v.m_releasing )
            {
                v.m_releasing = true;
                break;
            }
        break;
    case NearNote::TypeE::GLIDE:
        for ( auto &v : m_figVoices )
            if ( v.m_source == NearSource && v.m_note >= 0 && !v.m_releasing )
            {   // the pitch it sounds now, as cents off the note it goes to; then the slide to the detune
                const float now = 100.0f * static_cast<float>( v.m_note ) + centsOf( v.m_note ) + v.m_bend;
                if ( e.m_note != v.m_note ) m_nearNotes.fetch_add( 1, std::memory_order_relaxed );
                v.m_note = e.m_note;
                v.m_bend = now - ( 100.0f * static_cast<float>( e.m_note ) + centsOf( e.m_note ) );
                v.m_bendTo = 100.0f * e.m_detune;
                v.m_bendRate = std::fabs( v.m_bend - v.m_bendTo ) / std::max( e.m_seconds, 0.02f );
            }
        break;
    case NearNote::TypeE::MOVE:
        for ( auto &v : m_figVoices )
            if ( v.m_source == NearSource && v.m_note >= 0 )
            {
                v.m_distTo = std::clamp( e.m_distance, 0.0f, 1.0f );
                v.m_distRate = std::fabs( v.m_dist - v.m_distTo ) / std::max( e.m_seconds, 0.05f );
            }
        break;
    }
}

/**
 * @brief Begins a near event's note on a figure voice: a free one, else the quietest letting go.
 * @param[in] e  the On
 */
void Engine::startNearVoice( const NearNote &e )
{
    if ( e.m_note < 0 || e.m_note > 127 ) return;
    Voice *slot = nullptr;
    for ( auto &v : m_figVoices )
        if ( v.m_note < 0 )
        {
            slot = &v;
            break;
        }
    if ( slot == nullptr )
        for ( auto &v : m_figVoices )
            if ( v.m_releasing && ( slot == nullptr || v.m_env < slot->m_env ) ) slot = &v;
    if ( slot == nullptr ) return;
    Voice &v = *slot;
    v = Voice{};
    v.m_note = e.m_note;
    v.m_source = NearSource;
    v.m_kind = e.m_ghost ? 3 : m_near.kind();
    v.m_vel = std::clamp( e.m_velocity, 0.0f, 1.0f );
    v.m_age = ++m_voiceClock;
    v.m_plane = 0;
    v.m_pan = std::clamp( e.m_pan, -1.0f, 1.0f );
    v.m_untilNext = 0.0;
    for ( float &w : v.m_walk ) w = m_figRng.bipolar();
    v.m_dist = v.m_distTo = std::clamp( e.m_distance, 0.0f, 1.0f );
    v.m_relMul = std::clamp( e.m_releaseMul, 0.05f, 1.0f );
    v.m_bloom = std::clamp( e.m_cutoffMul, 0.25f, 4.0f );
    m_nearNotes.fetch_add( 1, std::memory_order_relaxed );
}

/**
 * @brief The units a grain may choose from (26.11.2026): a near event's the near colour's clips, every other voice's
 *        the palette's -- where the corpus has a near colour; else every unit.
 * @param[in,out] q      the request
 * @param[in]     gen    its generation
 * @param[in]     voice  its stream
 */
void Engine::unitRange( GrainRequest &q, int gen, int voice ) const
{
    q.m_unitLo = q.m_unitHi = 0;
    if ( voice >= 0 && voice < MaxVoices )
        if ( const std::uint32_t guest = m_voices[static_cast<size_t>( voice )].m_guest; guest != 0u )
            if ( const int k = guestSlotIn( gen, guest ); k >= 0 )
            {   // a guest's note (27.11.2026): its own clips only
                const size_t g = static_cast<size_t>( ( gen & 1 ) * MaxGuests + k );
                q.m_unitLo = m_genGuestLo[g].load( std::memory_order_relaxed );
                q.m_unitHi = m_genGuestHi[g].load( std::memory_order_relaxed );
                return;
            }
    const int lo = m_nearLo[gen & 1].load( std::memory_order_relaxed ),
              hi = m_nearHi[gen & 1].load( std::memory_order_relaxed );
    const int homeHi = m_homeHi[gen & 1].load( std::memory_order_relaxed );
    if ( hi <= lo )
    {   // guests behind the palette: every other voice the palette's (none: every unit, as before)
        q.m_unitHi = homeHi;
        return;
    }
    const bool nearEvent = voice >= FigureStream && voice < FigureStream + FigureVoices &&
                           m_figVoices[static_cast<size_t>( voice - FigureStream )].m_source == NearSource;
    q.m_unitLo = nearEvent ? lo : 0;
    q.m_unitHi = nearEvent ? hi : lo;
}

/**
 * @brief Where a guest's clips stand in a generation.
 * @param[in] gen    the generation
 * @param[in] guest  the guest's hash
 * @return its place there (0 .. MaxGuests - 1), -1 when the generation does not hold it
 */
int Engine::guestSlotIn( int gen, std::uint32_t guest ) const
{
    if ( gen < 0 || guest == 0u ) return -1;
    for ( int k = 0; k < MaxGuests; ++k )
    {
        const size_t g = static_cast<size_t>( ( gen & 1 ) * MaxGuests + k );
        if ( m_genGuest[g].load( std::memory_order_relaxed ) == guest &&
             m_genGuestHi[g].load( std::memory_order_relaxed ) > m_genGuestLo[g].load( std::memory_order_relaxed ) )
            return k;
    }
    return -1;
}

/** @brief Remakes the scale when Scale or Root changed. */
/**
 * @brief The tuning's slow parts by a block (plan I phase 4): Transpose glides over a second or so in octaves, the
 *        tide walks; their product is the factor every pitch takes (frequencyOf). Nothing moves at their defaults.
 * @param[in] dt  seconds in the block
 */
void Engine::stepTuning( double dt )
{
    static const double Transpose[NumTransposes] = { 0.0, 0.41503749927884381, 0.58496250072115619, 1.0,
                                                     -0.41503749927884381, -0.58496250072115619, -1.0 };
    const double want =
        Transpose[std::clamp( static_cast<int>( std::lround( m_cur[ParamIdE::TRANSPOSE] ) ), 0, NumTransposes - 1 )];
    if ( m_transposeCur != want )
    {
        m_transposeCur += ( want - m_transposeCur ) * ( 1.0 - std::exp( -dt / 0.4 ) );
        if ( std::fabs( want - m_transposeCur ) < 1e-5 ) m_transposeCur = want;
    }
    const float tide = m_cur[ParamIdE::TIDE];
    if ( tide > 0.0f )
        walk( m_tideWalk, 1.0f / ( 60.0f * std::max( m_cur[ParamIdE::TIDE_PERIOD], 0.5f ) ), static_cast<float>( dt ),
              m_tideRng );
    const double cents = 1200.0 * m_transposeCur + ( tide > 0.0f ? tide * std::clamp( m_tideWalk, -1.5f, 1.5f ) : 0.0f );
    m_pitchMul = cents != 0.0 ? std::exp2( cents / 1200.0 ) : 1.0;
}

void Engine::refreshTuning()
{
    m_refA4 = m_cur[ParamIdE::REF_PITCH];   // plan I phase 4: the rest of the tuning, read every block
    m_snapKeys = m_cur[ParamIdE::KEY_MAP] < 0.5f;
    m_purity = m_cur[ParamIdE::PURITY];
    const int scale = static_cast<int>( m_cur[ParamIdE::SCALE] );
    const int root = static_cast<int>( m_cur[ParamIdE::ROOT] );
    if ( scale == m_scaleIndex && root == m_rootPc ) return;
    if ( root != m_rootPc ) m_brain.setHome( root );   // a journey's step brings its key: the conductor plays on and
                                                       // comes home to the new one (25.12.2026)
    m_scaleIndex = scale;
    m_rootPc = root;
    ++m_scaleSerial;
    if ( !makeBuiltinScale( scale, m_scale ) ) makeBuiltinScale( 0, m_scale );
}

float Engine::centsOf( int note ) const
{
    const double f = frequencyOf( note );   // the tuning in force (plan I phase 4)
    const double et = ConcertA * std::pow( 2.0, ( note - 69 ) / 12.0 );
    return f > 0.0 ? static_cast<float>( 1200.0 * std::log2( f / et ) ) : 0.0f;
}

/** @brief Asks the loader for the corpus the parameters name, when it differs from the one asked for. */
void Engine::requestCorpus()
{
    takeCast();
    // Morph A - B's corpus where it plays (plan I phase 6), else the knobs'
    auto      pick = [this]( int k, ParamIdE id )
    {
        const float o = m_abCorpus[static_cast<size_t>( k )].load( std::memory_order_relaxed );
        return o >= 0.0f ? o : param( id );
    };
    const int palette = static_cast<int>( pick( 0, ParamIdE::PALETTE ) );
    const int clips = static_cast<int>( pick( 1, ParamIdE::PALETTE_CLIPS ) );
    const int seed = static_cast<int>( pick( 2, ParamIdE::PALETTE_SEED ) );
    const int colour = std::clamp( static_cast<int>( pick( 3, ParamIdE::NEAR_COLOUR ) ), 0, NumNearColours - 1 );
    std::string key = corpusKey( palette, clips, seed );
    if ( colour > 0 ) key += std::string( ", near " ) + NearColourNames[colour];
    if ( const int own = m_ownVersion.load( std::memory_order_acquire ); own > 0 ) key += ", my recordings " + std::to_string( own );
    const bool castOn = param( ParamIdE::CAST_ON ) >= 0.5f;
    for ( int k = 0; k < MaxGuests && castOn; ++k )   // the guests' places (27.11.2026): none, Cast off, as before
        if ( m_place[static_cast<size_t>( k )].m_hash != 0u )
            key += ", guest " + std::to_string( k + 1 ) + " " + m_place[static_cast<size_t>( k )].m_key;
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        if ( m_external || key == m_wantKey ) return;
        m_wantGuests = m_place;
        if ( !castOn )
            for ( auto &g : m_wantGuests ) g = GuestPlace{};
        m_wantKey = key;
        m_wantPalette = palette;
        m_wantClips = clips;
        m_wantSeed = seed;
        m_wantColour = colour;
        m_wantOwn = m_own;
        if ( !m_loadingKey.empty() && m_loadingKey != key ) m_progress.m_cancel.store( true );
    }
    if ( m_prevGen >= 0 ) m_genFadeRate = std::max( m_genFadeRate, 2.0f );
    m_loadCv.notify_all();
}

/**
 * @brief Asks the loader for the room's impulse the parameters name -- only once the room is heard at all, so a
 *        preset without a room reads no file.
 * @param[in] level  the room's level as this block plays it (or as set)
 */
void Engine::requestRoom( float level )
{
    if ( level <= 0.0f ) return;
    const int want = std::clamp( static_cast<int>( param( ParamIdE::ROOM_IMPULSE ) ), 0, NumRooms - 1 );
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        if ( want == m_wantRoom ) return;
        m_wantRoom = want;
    }
    m_loadCv.notify_all();
}

namespace
{
/**
 * @brief Reads a WAV file's first two channels (PCM 16, 24 or 32 bit, or 32-bit float; WAVE_FORMAT_EXTENSIBLE too).
 * @param[in]  path  the file
 * @param[out] L     receives the left channel
 * @param[out] R     receives the right one (the left again for a mono file)
 * @param[out] rate  receives its sample rate
 * @return false when the file is missing or not a WAV this reads
 */
bool readWavPair( const std::string &path, std::vector<float> &L, std::vector<float> &R, int &rate )
{
    FILE *f = std::fopen( path.c_str(), "rb" );
    if ( f == nullptr ) return false;
    std::vector<unsigned char> b;
    std::fseek( f, 0, SEEK_END );
    const long size = std::ftell( f );
    std::fseek( f, 0, SEEK_SET );
    if ( size > 12 )
    {
        b.resize( static_cast<size_t>( size ) );
        if ( std::fread( b.data(), 1, b.size(), f ) != b.size() ) b.clear();
    }
    std::fclose( f );
    if ( b.size() < 12 || std::memcmp( b.data(), "RIFF", 4 ) != 0 || std::memcmp( b.data() + 8, "WAVE", 4 ) != 0 )
        return false;
    auto u16 = [&b]( size_t i ) { return static_cast<int>( b[i] | ( b[i + 1] << 8 ) ); };
    auto u32 = [&b]( size_t i )
    {
        return static_cast<std::uint32_t>( b[i] | ( b[i + 1] << 8 ) | ( b[i + 2] << 16 ) |
                                           ( static_cast<std::uint32_t>( b[i + 3] ) << 24 ) );
    };
    int    format = 0, channels = 0, bits = 0;
    size_t data = 0, dataLen = 0;
    for ( size_t i = 12; i + 8 <= b.size(); )
    {
        const std::uint32_t len = u32( i + 4 );
        if ( std::memcmp( b.data() + i, "fmt ", 4 ) == 0 && i + 24 <= b.size() )
        {
            format = u16( i + 8 );
            channels = u16( i + 10 );
            rate = static_cast<int>( u32( i + 12 ) );
            bits = u16( i + 22 );
            if ( format == 0xFFFE && i + 34 <= b.size() ) format = u16( i + 32 );   // the extensible's sub-format
        }
        else if ( std::memcmp( b.data() + i, "data", 4 ) == 0 )
        {
            data = i + 8;
            dataLen = std::min<size_t>( len, b.size() - data );
            break;
        }
        i += 8 + len + ( len & 1u );
    }
    const int bytes = bits / 8;
    if ( data == 0 || channels < 1 || rate <= 0 || bytes < 2 || bytes > 4 || ( format != 1 && format != 3 ) )
        return false;
    const size_t frames = dataLen / static_cast<size_t>( bytes * channels );
    L.assign( frames, 0.0f );
    R.assign( frames, 0.0f );
    for ( size_t fr = 0; fr < frames; ++fr )
        for ( int c = 0; c < std::min( channels, 2 ); ++c )
        {
            const size_t i = data + ( fr * static_cast<size_t>( channels ) + static_cast<size_t>( c ) ) *
                                        static_cast<size_t>( bytes );
            float        v = 0.0f;
            if ( format == 3 && bytes == 4 )
                std::memcpy( &v, b.data() + i, 4 );
            else if ( bytes == 2 )
                v = static_cast<float>( static_cast<std::int16_t>( u16( i ) ) ) / 32768.0f;
            else if ( bytes == 3 )
                v = static_cast<float>( static_cast<std::int32_t>( ( b[i] << 8 ) | ( b[i + 1] << 16 ) |
                                                                   ( static_cast<std::uint32_t>( b[i + 2] ) << 24 ) ) >>
                                        8 ) /
                    8388608.0f;
            else
                v = static_cast<float>( static_cast<std::int32_t>( u32( i ) ) ) / 2147483648.0f;
            ( c == 0 ? L : R )[fr] = v;
        }
    if ( channels == 1 ) R = L;
    return frames > 0;
}
}   // namespace

/**
 * @brief A library's stamp: its folder, and when its two folders of recordings last changed.
 * @param[in] library  the library's folder
 * @return the stamp; another one means its clips are listed anew
 */
static std::string libraryStamp( const std::string &library )
{
    std::string s = library;
    for ( const char *folder : { "Textures", "FieldRecordings" } )
    {
        std::error_code ec;
        const auto      t = std::filesystem::last_write_time( std::filesystem::path( library ) / folder, ec );
        s += "|" + ( ec ? std::string( "none" ) : std::to_string( t.time_since_epoch().count() ) );
    }
    return s;
}

/**
 * @brief Reads one of the rooms (Noctuary's impulses, Impulses/ in the library) into the convolver; without the
 *        library or the file the generated hall stays.
 * @param[in] index    the room, RoomNames
 * @param[in] library  the library's folder
 * @param[in] device   the device it is read for (m_device): a later one's convolver runs at another rate
 */
void Engine::loadRoom( int index, const std::string &library, std::uint32_t device )
{
    if ( library.empty() ) return;
    std::vector<float> L, R;
    int                rate = 0;
    const std::string  path = library + "/Impulses/" + RoomFiles[std::clamp( index, 0, NumRooms - 1 )];
    if ( !readWavPair( path, L, R, rate ) ) return;
    std::lock_guard<std::mutex> lock( m_roomMutex );
    if ( m_device.load() != device ) return;
    m_room.setImpulse( L.data(), R.data(), static_cast<int>( L.size() ), static_cast<double>( rate ) );
}

/**
 * @brief Notes a load that brought nothing (loader): what plays plays on, the panel says so (corpusStatus), and the
 *        same is not asked for again. One for a device that is gone is forgotten.
 * @param[in] device  the device it was for
 * @param[in] key     the corpus asked for
 * @param[in] name    what the panel calls it
 * @param[in] why     what was wrong
 */
void Engine::loadFailed( std::uint32_t device, const std::string &key, const std::string &name, const std::string &why )
{
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_loadingKey.clear();
        if ( m_device.load() != device ) return;
        m_readyKey = key;
        m_failName = name;
        m_failWhy = why;
    }
    m_loadCv.notify_all();
}

/** @brief The loader: reads the corpus asked for and uploads it into the generation no grain reads. */
void Engine::loaderLoop()
{
    for ( ;; )
    {
        int           palette = 0, clips = 0, seed = 0, room = -1, colour = 0, threads = 1;
        size_t        bytesMost = 0;
        std::uint32_t device = 0;   // the device this load is for: when it is not the engine's any more, it is dropped
        std::string   key, library;
        std::vector<std::string> own;   // the player's recordings, none: the palette
        std::array<GuestPlace, MaxGuests> guests;
        {
            std::unique_lock<std::mutex> lock( m_loadMutex );
            m_loadCv.wait( lock,
                           [this]
                           {
                               return m_loaderQuit ||
                                      ( m_deviceOpen &&
                                        ( ( m_wantRoom >= 0 && m_wantRoom != m_readyRoom ) ||
                                          ( !m_external && !m_wantKey.empty() && m_wantKey != m_readyKey ) ) );
                           } );
            if ( m_loaderQuit ) return;
            device = m_device.load();
            library = m_library;
            if ( m_wantRoom >= 0 && m_wantRoom != m_readyRoom )
                room = m_wantRoom;   // a room first: it is quick
            else
            {
                key = m_wantKey;
                palette = m_wantPalette;
                clips = m_wantClips;
                seed = m_wantSeed;
                colour = m_wantColour;
                guests = m_wantGuests;
                own = m_wantOwn;
                threads = m_cfg.m_loaderThreads;   // (prepare() writes the layout only while no device is open)
                bytesMost = m_cfg.m_corpusBytes;
                m_loadingKey = key;
                m_progress.m_cancel.store( false );
            }
        }
        if ( room >= 0 )
        {
            loadRoom( room, library, device );
            {
                std::lock_guard<std::mutex> lock( m_loadMutex );
                if ( m_device.load() == device ) m_readyRoom = room;
            }
            m_loadCv.notify_all();
            continue;
        }
        std::string name = PaletteNames[std::clamp( palette, 0, NumPalettes - 1 )];   // what plays, for the panel
        // The player's own recordings (25.12.2026) take the palette's place; when there are none to read -- the folder
        // was moved, the drive is not there -- the palette plays and the panel says so.
        std::string mineWhy;
        CorpusData  mine;
        if ( !own.empty() )
        {
            const std::vector<std::string> files = recordingFiles( own, &m_progress.m_cancel );
            // no more than the card holds, with room for the near colour's clips
            const int most = static_cast<int>( static_cast<double>( bytesMost ) / 4.0 / ( ClipSeconds * RecordingRateMost ) );
            mine = loadRecordings( files, std::clamp( clips, 1, std::max( 1, most - NearClips ) ),
                                   static_cast<std::uint32_t>( seed ), key, &m_progress, threads );
            if ( mine.m_units.empty() )
                mineWhy = files.empty()       ? recordingsMissing( own )
                          : files.size() == 1 ? std::string( "the file could not be used" )
                                              : "none of the " + std::to_string( files.size() ) + " files could be used";
        }
        const bool haveMine = !mine.m_units.empty();
        if ( library.empty() && !haveMine && !m_progress.m_cancel.load() )
        {
            loadFailed( device, key, own.empty() ? name : MyRecordings,
                        own.empty() ? "the sample library was not found" : mineWhy + ", and no sample library" );
            continue;
        }
        // which of the catalogue's clips this library holds (25.12.2026: a smaller edition has a few hundred): listed when
        // it is another one, or one of its two folders has changed
        if ( const std::string stamp = library.empty() ? std::string() : libraryStamp( library ); stamp != m_thereStamp )
        {
            m_there = clipsThere( library );
            m_thereStamp = stamp;
            m_parts.clear();
        }
        std::vector<int> picked;
        if ( !haveMine ) picked = paletteClips( palette, clips, static_cast<std::uint32_t>( seed ), &m_there );
        // the near colour's clips after the palette's (26.11.2026), none that the palette has already: only the near
        // events choose from them, and no other voice does
        std::vector<int>       nearClips;
        const std::vector<int> nearDrawn = nearColourClips( colour, NearClips, static_cast<std::uint32_t>( seed ), &m_there );
        for ( int c : nearDrawn )
            if ( std::find( picked.begin(), picked.end(), c ) == picked.end() ) nearClips.push_back( c );
        picked.insert( picked.end(), nearClips.begin(), nearClips.end() );
        // The parts kept from the loads before (27.11.2026, PLAN_MOTION M16). Every change of one place in the cast
        // read home's palette and every guest again from disk -- up to four whole loads in a row after a journey's
        // step, as the places came free one after the other. Home (its palette with its near colour) and each guest
        // are a part with a key of their own that names what is in it, so a part this load names and an earlier one
        // read is taken from here and only a new guest is read. Only the parts this load names are kept -- the host
        // holds one corpus at most, as the card has it -- and none once no guest is asked for.
        std::string homeKey = haveMine ? "near " + std::to_string( seed ) : corpusKey( palette, clips, seed );
        if ( colour > 0 ) homeKey += std::string( ", near " ) + NearColourNames[colour];
        bool guestsAsked = false;
        for ( const GuestPlace &g : guests ) guestsAsked = guestsAsked || g.m_hash != 0u;
        if ( library != m_partsLibrary ) m_parts.clear();
        m_partsLibrary = library;
        for ( auto it = m_parts.begin(); it != m_parts.end(); )
        {
            bool named = it->first == homeKey;
            for ( const GuestPlace &g : guests ) named = named || ( g.m_hash != 0u && it->first == g.m_key );
            it = named ? std::next( it ) : m_parts.erase( it );
        }
        auto part = [&]( const std::string &partKey, const std::vector<int> &list,
                         int partSeed ) -> std::shared_ptr<const CorpusData>
        {
            const auto it = m_parts.find( partKey );
            if ( it != m_parts.end() ) return it->second;
            auto made = std::make_shared<const CorpusData>( loadCorpus( list, library, partKey, &m_progress, threads,
                                                                        static_cast<std::uint32_t>( partSeed ),
                                                                        ClipSeconds ) );
            m_partClipsRead.fetch_add( static_cast<int>( list.size() ), std::memory_order_relaxed );
            if ( !m_progress.m_cancel.load() ) m_parts[partKey] = made;   // a cancelled part may be short
            return made;
        };
        CorpusData corpus;
        // a part goes behind what is there
        const auto append = [&corpus]( const CorpusData &more )
        {
            const std::int64_t frames = corpus.frames();
            const int          units = static_cast<int>( corpus.m_units.size() );
            const int          clipsBefore = static_cast<int>( corpus.m_clips.size() );
            corpus.m_audio.insert( corpus.m_audio.end(), more.m_audio.begin(), more.m_audio.end() );
            for ( CorpusClip c : more.m_clips )
            {
                c.m_offset += frames;
                c.m_firstUnit += units;
                corpus.m_clips.push_back( std::move( c ) );
            }
            for ( CorpusUnit u : more.m_units )
            {
                u.m_clip += clipsBefore;
                corpus.m_units.push_back( u );
            }
            corpus.m_unitDb.insert( corpus.m_unitDb.end(), more.m_unitDb.begin(), more.m_unitDb.end() );
            corpus.m_failed += more.m_failed;
        };
        if ( haveMine )
        {
            corpus = std::move( mine );
            if ( !picked.empty() && !library.empty() ) append( *part( homeKey, picked, seed ) );   // the near colour
            name = MyRecordings;
        }
        else if ( !m_progress.m_cancel.load() )
            corpus = *part( homeKey, picked, seed );   // a copy: the guests join it and the trim cuts it
        corpus.m_key = key;
        const size_t homeClips = corpus.m_clips.size();
        // the guests' clips after them (27.11.2026): each guest's own draw of its palette, its own excerpts, only its
        // notes choose from them (a clip home has too is loaded again: the guest's excerpt is its own)
        int guestLo[MaxGuests], guestHi[MaxGuests];
        for ( int k = 0; k < MaxGuests; ++k )
        {
            guestLo[k] = guestHi[k] = static_cast<int>( corpus.m_units.size() );
            const GuestPlace &g = guests[static_cast<size_t>( k )];
            if ( g.m_hash == 0u || library.empty() || m_progress.m_cancel.load() ) continue;
            append( *part( g.m_key, paletteClips( g.m_palette, g.m_clips, static_cast<std::uint32_t>( g.m_seed ),
                                                &m_there ),
                           g.m_seed ) );
            guestHi[k] = static_cast<int>( corpus.m_units.size() );
        }
        if ( !guestsAsked ) m_parts.clear();   // nothing to keep home for: as before the cast, no audio on the host
        {
            std::lock_guard<std::mutex> lock( m_loadMutex );
            if ( m_loaderQuit ) return;
            if ( m_progress.m_cancel.load() || m_wantKey != key || m_device.load() != device )
            {
                m_loadingKey.clear();
                continue;   // a newer palette was asked for meanwhile, or the device it was for is gone
            }
        }
        // trim to what the card holds
        const size_t cap = bytesMost / sizeof( std::int16_t );
        while ( corpus.m_audio.size() > cap && !corpus.m_clips.empty() )
        {
            const CorpusClip &last = corpus.m_clips.back();
            corpus.m_audio.resize( static_cast<size_t>( last.m_offset ) * 2 );
            corpus.m_units.resize( static_cast<size_t>( last.m_firstUnit ) );
            corpus.m_unitDb.resize( static_cast<size_t>( last.m_firstUnit ) );
            corpus.m_clips.pop_back();
        }
        // the near colour's units: its clips at the end of home's (the trim takes the guests' first, then them)
        const size_t homeLeft = std::min( homeClips, corpus.m_clips.size() );
        const int    homeEnd = homeLeft < corpus.m_clips.size() ? corpus.m_clips[homeLeft].m_firstUnit
                                                                : static_cast<int>( corpus.m_units.size() );
        int nearLo = homeEnd, nearHi = nearLo;
        for ( size_t k = homeLeft; k-- > 0; )
        {
            const CorpusClip &c = corpus.m_clips[k];
            if ( std::find( nearClips.begin(), nearClips.end(), c.m_catalog ) == nearClips.end() ) break;
            nearLo = c.m_firstUnit;
        }
        const int paletteHi = nearLo;
        if ( nearLo >= nearHi ) nearLo = nearHi = 0;
        bool anyGuest = false;
        for ( int k = 0; k < MaxGuests; ++k )
        {
            if ( guestHi[k] > guestLo[k] && guestHi[k] > static_cast<int>( corpus.m_units.size() ) )
                m_castTrimmed.fetch_add( 1, std::memory_order_relaxed );   // home's palette left it no room
            guestHi[k] = std::min( guestHi[k], static_cast<int>( corpus.m_units.size() ) );
            anyGuest = anyGuest || guestHi[k] > guestLo[k];
        }
        if ( corpus.m_units.empty() || paletteHi <= 0 )   // (a near colour or a guest alone is no palette)
        {
            loadFailed( device, key, own.empty() ? name : MyRecordings,
                        own.empty() ? "its recordings are missing" : mineWhy + ", and " + name + "'s are missing" );
            continue;
        }
        // the generation no grain reads (nor will: one filled before and not taken yet counts as playing): wait for
        // its last grains to end -- GrainPatience at most, for nobody renders while the host is stopped, and not at all
        // once the device is let go (25.12.2026: closing waited the 20 s out). By the clock: a Sleep( 1 ) lasts far longer
        // on a busy machine, and 20,000 of them took over a minute (01.01.2027)
        int cur = m_readyGen.load();
        if ( cur < 0 ) cur = m_currentGen.load();
        const int target = cur == 0 ? 1 : 0;
        m_loaderWaits.store( true );
        for ( const auto end = std::chrono::steady_clock::now() + GrainPatience;
              m_genLive[target].load() > 0 && std::chrono::steady_clock::now() < end && m_device.load() == device; )
            Sleep( 1 );
        m_loaderWaits.store( false );
        if ( !takeCard( device, false ) )
        {
            std::lock_guard<std::mutex> lock( m_loadMutex );
            m_loadingKey.clear();
            continue;
        }
        m_nearLo[target].store( nearLo );
        m_nearHi[target].store( nearHi );
        m_homeHi[target].store( anyGuest ? paletteHi : 0 );
        for ( int k = 0; k < MaxGuests; ++k )
        {
            const size_t g = static_cast<size_t>( target * MaxGuests + k );
            const bool   has = guestHi[k] > guestLo[k];
            m_genGuest[g].store( has ? guests[static_cast<size_t>( k )].m_hash : 0u );
            m_genGuestLo[g].store( has ? guestLo[k] : 0 );
            m_genGuestHi[g].store( has ? guestHi[k] : 0 );
        }
        std::string error;
        const bool  up = m_gpu.upload( corpus, target, &error, &m_cardOff );
        leaveCard();
        if ( !up )
        {
            loadFailed( device, key, name, "it could not go onto the graphics card (" + error + ")" );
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
            m_loadingKey.clear();
            if ( m_device.load() != device ) continue;   // the device is gone
            m_corpusInfo = std::move( info );
            m_corpusVersion.fetch_add( 1 );
            m_readyKey = key;
            m_playName = name;
            m_failName = mineWhy.empty() ? "" : MyRecordings;   // the palette plays in their place
            m_failWhy = mineWhy;
            if ( mineWhy.empty() && colour > 0 && nearDrawn.empty() )
            {   // so do the near events
                m_failName = std::string( "Near Colour " ) + NearColourNames[colour];
                m_failWhy = "its recordings are missing";
            }
            m_readyGen.store( target );
        }
        m_loadCv.notify_all();
    }
}

void Engine::setRecordings( const std::vector<std::string> &paths, bool again )
{
    std::lock_guard<std::mutex> lock( m_loadMutex );
    if ( paths == m_own && !again ) return;
    m_own = paths;
    m_ownVersion.store( paths.empty() ? 0 : ++m_ownCount, std::memory_order_release );   // the next block asks for them
}

std::vector<std::string> Engine::recordings() const
{
    std::lock_guard<std::mutex> lock( m_loadMutex );
    return m_own;
}

bool Engine::waitCorpus( double seconds )
{
    requestCorpus();
    requestRoom( param( ParamIdE::ROOM ) );
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds( static_cast<int>( seconds * 1000 ) );
    for ( ;; )
    {
        {
            std::unique_lock<std::mutex> lock( m_loadMutex );
            const bool                   roomReady = m_wantRoom < 0 || m_readyRoom == m_wantRoom;
            if ( roomReady && ( m_external || ( m_readyKey == m_wantKey && m_loadingKey.empty() ) ) )
                return m_external || m_readyGen.load() >= 0 || m_currentGen.load() >= 0;
            if ( !m_cardError.empty() ) return false;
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
    {   // from here on the palettes give way: a load under way stops
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_external = true;
        m_progress.m_cancel.store( true );
    }
    const std::uint32_t device = m_device.load();
    const int           cur = m_currentGen.load();
    const int           target = cur == 0 ? 1 : 0;
    // (offline this thread renders: no grain would end while it waited)
    for ( const auto end = std::chrono::steady_clock::now() + GrainPatience;
          m_realtime && m_genLive[target].load() > 0 && std::chrono::steady_clock::now() < end && m_device.load() == device; )
        Sleep( 1 );
    if ( !takeCard( device, true ) ) return false;
    m_nearLo[target].store( 0 );   // a corpus made elsewhere has no near colour
    m_nearHi[target].store( 0 );
    m_homeHi[target].store( 0 );   // and no guests
    for ( int k = 0; k < MaxGuests; ++k ) m_genGuest[static_cast<size_t>( target * MaxGuests + k )].store( 0u );
    const bool up = m_gpu.upload( corpus, target, nullptr, &m_cardOff );
    leaveCard();
    if ( !up )
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_external = false;
        m_wantKey.clear();
        return false;
    }
    auto info = std::make_shared<CorpusData>();
    info->m_clips = std::move( corpus.m_clips );
    info->m_units = std::move( corpus.m_units );
    info->m_unitDb = std::move( corpus.m_unitDb );
    info->m_key = corpus.m_key.empty() ? std::string( "made in memory" ) : corpus.m_key;
    {
        std::lock_guard<std::mutex> lock( m_loadMutex );
        m_corpusInfo = std::move( info );
        m_corpusVersion.fetch_add( 1 );
        m_readyKey = m_wantKey;
        m_playName = "made in memory";
        m_failName.clear();
        m_failWhy.clear();
        m_readyGen.store( target );
    }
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
        s.m_palette = m_playName;
    }
    s.m_wanted = m_failName;
    s.m_why = m_failWhy;
    if ( !m_loadingKey.empty() )
    {
        s.m_state = CorpusStatus::StateE::LOADING;
        s.m_done = m_progress.m_done.load();
        s.m_total = m_progress.m_total.load();
    }
    else if ( m_library.empty() && !m_external && m_own.empty() )
        s.m_state = CorpusStatus::StateE::NO_LIBRARY;
    else if ( m_corpusInfo )
        s.m_state = CorpusStatus::StateE::READY;
    return s;
}

std::shared_ptr<const CorpusData> Engine::corpusInfo() const
{
    std::lock_guard<std::mutex> lock( m_loadMutex );
    return m_corpusInfo;
}

std::string corpusNote( const CorpusStatus &s )
{
    if ( !s.m_wanted.empty() )
        return s.m_wanted + ": " + s.m_why +
               ( s.m_palette.empty()           ? "; there is nothing to play"
                 : s.m_palette == s.m_wanted ? "; the ones before play on"
                                               : "; " + s.m_palette + " plays instead" );
    if ( s.m_failed > 0 )
        return std::to_string( s.m_failed ) + " of " + std::to_string( s.m_clips + s.m_failed ) +
               " recordings could not be used";
    return {};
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
    out.m_pitch.resize( n );
    out.m_category.resize( n );
    out.m_clipOf.resize( n );
    for ( size_t i = 0; i < n; ++i )
    {
        const CorpusUnit &u = info->m_units[i];
        out.m_bright[i] = ( u.m_flags & UNIT_SILENT ) ? -1.0f : u.m_bright;   // the map leaves them out
        out.m_noise[i] = u.m_noise;
        out.m_pitch[i] = u.m_pitch;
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

void Engine::setJamHeard( const double *hz, int n )
{
    JamSet set;
    set.m_count = hz != nullptr ? std::clamp( n, 0, ClusterBrain::HeardMax ) : 0;
    for ( int k = 0; k < set.m_count; ++k ) set.m_hz[k] = static_cast<float>( hz[k] );
    bool same = set.m_count == m_jamHeardPosted.m_count;
    for ( int k = 0; k < set.m_count && same; ++k ) same = set.m_hz[k] == m_jamHeardPosted.m_hz[k];
    if ( same && !m_jamHeardDirty ) return;
    m_jamHeardPosted = set;
    m_jamHeardDirty = !m_jamHeardRing.push( set );   // full: tried again with the next call
}

int Engine::jamNotes( float *hz, int cap )
{
    m_jamOutRing.popNewest( m_jamOutLast );
    const int n = std::min( cap, m_jamOutLast.m_count );
    for ( int k = 0; k < n; ++k ) hz[k] = m_jamOutLast.m_hz[k];
    return n;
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
        if ( v.m_note >= 0 )
        {
            ++voices;
            if ( v.m_source == GRAIN_CONDUCTOR ) ++s.m_conductor;
            if ( v.m_source == GRAIN_SECOND ) ++s.m_second;
            if ( v.m_source == GRAIN_PLAYED ) ++s.m_played;
        }
    s.m_voices = voices;
    for ( const auto &v : m_figVoices )
        if ( v.m_note >= 0 && !v.m_releasing ) ++s.m_figures;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 && v.m_sound > 0 ) ++s.m_guests;
    const int ab = m_castView.load( std::memory_order_relaxed );
    s.m_castA = ab / 16;
    s.m_castB = ab % 16;
    s.m_castChanges = m_castChanges.load( std::memory_order_relaxed );
    return s;
}

/**
 * @brief The end of a block for a visualiser: the notes as they were heard in it, and the meters.
 * @param[in] n  samples in the block
 */
void Engine::scoreStep( int n )
{
    for ( ScoreMeter *m : { &m_scoreGrains, &m_scoreFloor, &m_scoreSky } ) m->close( n, m_cfg.m_sampleRate );
    m_scoreGroundHz.store( static_cast<float>( m_cur[ParamIdE::SUB] > 0.0f && m_subHz > 0.0 ? m_subHz
                                               : m_groundNote >= 0                          ? frequencyOf( m_groundNote )
                                                                                            : 0.0 ),
                           std::memory_order_relaxed );
    size_t at = 0;
    auto   put = [this, &at]( bool on, float hz, float gain, std::uint32_t born, int layer, int kind )
    {
        ScoreView &s = m_scoreView[at++];
        s.m_gain.store( gain, std::memory_order_relaxed );
        s.m_born.store( born, std::memory_order_relaxed );
        s.m_layer.store( layer, std::memory_order_relaxed );
        s.m_kind.store( kind, std::memory_order_relaxed );
        s.m_hz.store( on ? hz : 0.0f, std::memory_order_relaxed );
    };
    auto voice = [&put]( const Voice &v, int layer )
    { put( v.m_note >= 0 && v.m_env > 0.0f, v.m_heardHz, v.m_heardGain, v.m_age, layer, v.m_kind ); };
    for ( const Voice &v : m_voices )
        voice( v, v.m_source == GRAIN_CONDUCTOR ? LAYER_CONDUCTOR
                  : v.m_source == GRAIN_SECOND  ? LAYER_SECOND
                                                : LAYER_PLAYED );
    for ( const Voice &v : m_figVoices ) voice( v, LAYER_FIGURES );
    for ( const Voice &v : m_bed ) voice( v, LAYER_BED );
    const std::int64_t now = m_renderPos.load( std::memory_order_relaxed );
    for ( const ScoreDrop &d : m_scoreDrops )
    {   // a drop is struck and dies away over its grain
        const double all = static_cast<double>( d.m_to - d.m_from );
        const float  left = all > 0.0 ? static_cast<float>( static_cast<double>( d.m_to - now ) / all ) : 0.0f;
        put( left > 0.0f && now + n >= d.m_from, d.m_hz, d.m_gain * std::clamp( left, 0.0f, 1.0f ), d.m_born,
             LAYER_DROPS, 0 );
    }
}

int Engine::scoreNotes( ScoreNote *out, int most ) const
{
    static const char *const Near[] = { "bell", "lead", "seq", "bell" };   // by the event's kind, as in Noctuary
    int                      n = 0;
    std::uint32_t            slot = 0;
    for ( const ScoreView &s : m_scoreView )
    {
        const float hz = s.m_hz.load( std::memory_order_relaxed );
        const int   layer = s.m_layer.load( std::memory_order_relaxed );
        ++slot;
        if ( hz <= 0.0f || layer == LAYER_BED || n >= most ) continue;
        out[n++] = { slot, s.m_born.load( std::memory_order_relaxed ), static_cast<double>( hz ),
                     s.m_gain.load( std::memory_order_relaxed ),
                     layer == LAYER_FIGURES  ? Near[std::clamp( s.m_kind.load( std::memory_order_relaxed ), 0, 3 )]
                     : layer == LAYER_DROPS  ? "bell"
                     : layer == LAYER_PLAYED ? "keys"
                                             : "pad" };
    }
    const float hz = m_scoreGroundHz.load( std::memory_order_relaxed );
    if ( n < most && hz > 0.0f )   // the floor: one drone that glides, as loud as it is measured
        out[n++] = { 0u, 0u, static_cast<double>( hz ), 2.0f * std::sqrt( m_scoreFloor.layer( "" ).m_power ),
                     "foundation" };
    return n;
}

void Engine::scoreLayers( ScoreLayer *out ) const
{
    static const char *const Names[NumLayers] = { "Conductor pad", "Second pad", "Played pad", "Near voices",
                                                  "Drops",         "Bed pad",    "Foundation", "Sky" };
    static_assert( static_cast<int>( NumLayers ) == ScoreLayers, "a layer of the protocol for every one of the mixer's" );
    ScoreShares shares;
    for ( const ScoreView &s : m_scoreView )
        if ( const float hz = s.m_hz.load( std::memory_order_relaxed ); hz > 0.0f )
            shares.add( s.m_layer.load( std::memory_order_relaxed ), s.m_gain.load( std::memory_order_relaxed ),
                        static_cast<double>( hz ) );
    const ScoreLayer grains = m_scoreGrains.layer( "" );
    for ( int k = 0; k < LAYER_FLOOR; ++k ) out[k] = shares.of( k, grains, Names[k] );
    out[LAYER_FLOOR] = m_scoreFloor.layer( Names[LAYER_FLOOR] );
    out[LAYER_SKY] = m_scoreSky.layer( Names[LAYER_SKY] );
}

int Engine::sounding( int *notes, float *gains, int *sounds ) const
{
    int n = 0;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 && n < MaxVoices )
        {
            notes[n] = v.m_note;
            gains[n] = v.m_env;
            if ( sounds != nullptr ) sounds[n] = v.m_sound;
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
    unitRange( q, gen, voice );
    {   // the layers' mixer (18.12.2026): the grain carries its layer above its bus, for the GPU's gain on it
        int layer = LAYER_FLOOR;
        if ( voice >= 0 && voice < MaxVoices )
        {
            const int src = m_voices[static_cast<size_t>( voice )].m_source;
            layer = src == GRAIN_CONDUCTOR ? LAYER_CONDUCTOR : src == GRAIN_SECOND ? LAYER_SECOND : LAYER_PLAYED;
        }
        else if ( voice == DropStream )
            layer = LAYER_DROPS;
        else if ( voice >= FigureStream )
            layer = LAYER_FIGURES;
        else if ( voice >= BedStream )
            layer = LAYER_BED;
        q.m_bus |= layer << GrainGroupShift;
    }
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
    // who plays it (plan E1): the chord's voices say so themselves; the other streams are their own layer
    if ( voice >= 0 && voice < MaxVoices )
    {
        d.m_source = m_voices[static_cast<size_t>( voice )].m_source;
        d.m_sound = m_voices[static_cast<size_t>( voice )].m_sound;
    }
    else if ( voice == DropStream )
        d.m_source = GRAIN_DROP;
    else if ( voice >= FigureStream )
        d.m_source = GRAIN_FIGURE;
    else if ( voice >= BedStream )
        d.m_source = GRAIN_BED;
    else
        d.m_source = GRAIN_GROUND;
    m_born.push_back( d );
}

/**
 * @brief Moves a voice by a block and schedules its grains' births in it.
 * @param[in]     index  the voice's index (its stream on the GPU)
 * @param[in,out] v      the voice
 * @param[in]     n      samples in the block
 * @param[in]     dt     seconds in the block
 * @param[in]     ground  a ground voice: long, dark, tonal grains chosen with little freedom, read on slowly, near and
 *                        narrow, on the floor's bus (12.11.2026)
 * @param[in]     bed     a bed voice: long, calm grains on its chord tone, wide and far, its envelope moving to the
 *                        level the voices leave room for (13.11.2026)
 * @param[in]     side    a ground voice's half: -1 left, 1 right (Phase 7.3), 0 the rest
 * @param[in]     figure  a figure's note (Phase 7.5): its own envelope, short tonal grains on its pitch, a point near
 *                        the ear, as loud as the chord's voices together times Figure Level
 */
void Engine::scheduleVoice( int index, Voice &v, int n, double dt, bool ground, bool bed, int side, bool figure )
{
    Rng &rng = bed ? m_bedRng : m_rng;   // the bed's own dice (01.12.2026, m_bedRng)
    // a guest's note (27.11.2026): home's values with the guest's grain shape (m_castCur), at the guest's level
    const bool         guest = v.m_sound > 0 && !ground && !bed && !figure;
    const ParamValues &p = guest ? m_castCur[static_cast<size_t>( v.m_sound - 1 )] : m_cur;
    const float        guestGain = guest ? m_castGain[static_cast<size_t>( v.m_sound - 1 )] : 1.0f;
    const float        fdt = static_cast<float>( dt );
    // the envelope: linear rise, exponential fall (-60 dB over Release); the ground's slower, it carries
    const float attack = ground   ? std::max( p[ParamIdE::ATTACK], 2.0f )
                         : figure ? p[ParamIdE::FIGURE_ATTACK]
                                  : p[ParamIdE::ATTACK] * ( bed ? 1.0f : v.m_attackMul );
    const bool  nearEvent = figure && v.m_source == NearSource;   // a near event's note (26.11.2026)
    const float release = ground   ? std::max( p[ParamIdE::RELEASE], 4.0f )
                          : figure ? p[ParamIdE::FIGURE_RELEASE] * ( nearEvent ? v.m_relMul : 1.0f )
                                   : p[ParamIdE::RELEASE];
    if ( nearEvent )
    {   // its slide and its way between the planes, by the block
        auto toward = [fdt]( float &x, float to, float rate )
        { x = x < to ? std::min( to, x + rate * fdt ) : std::max( to, x - rate * fdt ); };
        toward( v.m_bend, v.m_bendTo, v.m_bendRate );
        toward( v.m_dist, v.m_distTo, v.m_distRate );
    }
    if ( bed )
    {   // the bed's envelope moves to its aim, slower down than up
        const float aim = v.m_releasing ? 0.0f : v.m_aim;
        v.m_env += ( aim - v.m_env ) * ( 1.0f - std::exp( -fdt / ( aim > v.m_env ? BedRise : BedFall ) ) );
    }
    else if ( v.m_releasing )
        v.m_env *= std::exp( -6.9f * fdt / std::max( release, 0.01f ) );
    else if ( figure && v.m_peaked )   // a figure's note past its attack falls to its sustain (Empyrean's)
        v.m_env += ( FigureSustain - v.m_env ) * ( 1.0f - std::exp( -fdt / FigureDecay ) );
    else if ( !ground && v.m_peaked && p[ParamIdE::SUSTAIN] < 1.0f )
    {   // plan I (04.12.2026): past its attack a voice falls toward Sustain over Decay (Noctuary's: three time
        // constants); Sustain 1 holds it at the top as before. At Sustain 0 the voice is done when it has died away.
        const float sustain = std::max( p[ParamIdE::SUSTAIN], 0.0f );
        v.m_env += ( sustain - v.m_env ) * ( 1.0f - std::exp( -3.0f * fdt / std::max( p[ParamIdE::DECAY], 0.01f ) ) );
        if ( sustain < 1e-4f && v.m_env < 0.001f )
        {
            v.m_note = -1;
            return;
        }
    }
    else
    {
        v.m_env = std::min( 1.0f, v.m_env + fdt / std::max( attack, 0.005f ) );
        v.m_peaked = v.m_env >= 1.0f;
    }
    if ( v.m_releasing && v.m_env < 0.001f )
    {
        v.m_note = -1;
        return;
    }
    // the hand on a played note (plan I phase 5): its bend, and its pressure on its level, brightness and place;
    // with MPE its own and the master channel's bend, without it the wheel's and the channel's pressure. Not the
    // conductors' notes: they are another player's.
    float exBend = 0.0f, exPress = 0.0f;
    if ( v.m_source == 0 && !ground && !bed && !figure )
    {
        const bool mpe = p[ParamIdE::MPE_ON] >= 0.5f;
        exBend = 100.0f * p[ParamIdE::BEND_RANGE] * ( m_globalBend + ( mpe ? v.m_mpeBend : 0.0f ) );
        exPress = mpe ? v.m_press : m_globalPress;
    }
    // the swarm: the voice's own walk, half shared with every voice
    const float swarm = p[ParamIdE::SWARM], rate = p[ParamIdE::SWARM_RATE];
    for ( float &w : v.m_walk ) walk( w, rate, fdt, rng );
    float sw[4];
    for ( int k = 0; k < 4; ++k ) sw[k] = SqrtHalf * ( v.m_walk[k] + m_globalWalk[k] );
    const float panOff = swarm * 0.8f * sw[0];
    const float brightOff = swarm * 0.25f * sw[1] + 0.5f * p[ParamIdE::PRESS_BRIGHT] * exPress;
    // the pitch walk (Phase 7.2): SwarmCents, mostly the walk every voice shares -- each voice's own walk of 40 cents
    // put two voices on one note some 13 cents apart at a usual Swarm (0.32), and pitches did not stand
    const float centsOff =
        swarm * SwarmCents *
        ( SwarmOwnCents * v.m_walk[2] + std::sqrt( 1.0f - SwarmOwnCents * SwarmOwnCents ) * m_globalWalk[2] );
    const float densFactor = std::exp( swarm * 0.7f * sw[3] );

    const float length =
        ground      ? p[ParamIdE::GROUND_LENGTH]
        : bed       ? p[ParamIdE::BED_LENGTH]
        : nearEvent ? ( m_np.m_kind == 2 ? std::clamp( 0.9f * m_np.m_stepSeconds, FigureGrainMin, FigureGrainMax )
                                         : NearPhraseGrain )
        : figure    ? std::clamp( FigureGrain * p[ParamIdE::FIGURE_PACE], FigureGrainMin, FigureGrainMax )
                    : p[ParamIdE::LENGTH];
    // a voice's grains come as densely through its rise and fall as while it stands (30.11.2026): its envelope had
    // thinned them down to a twentieth, and every note began and ended as single grains -- the envelope is in their
    // level now (env, not its root: the power follows env squared as before)
    const float density = ground   ? GroundOverlap / length
                          : bed    ? BedOverlap / length
                          : figure ? FigureOverlap / length
                                   : p[ParamIdE::DENSITY] * densFactor;
    const float overlap = ground   ? GroundOverlap
                          : bed    ? BedOverlap
                          : figure ? FigureOverlap
                                   : std::max( 1.0f, p[ParamIdE::DENSITY] * densFactor * length );
    const float velGain = ( 1.0f - p[ParamIdE::VELOCITY] + p[ParamIdE::VELOCITY] * v.m_vel ) *
                          ( 1.0f + p[ParamIdE::PRESS_LEVEL] * exPress );   // Press Level (plan I phase 5)
    // Phase 7.3: the voice's plane, Depth apart -- a near voice over the middle, a far one under it; the ground in two
    // halves, each at half the power
    const float planes = p[ParamIdE::PLANE_DEPTH];
    const int   plane = ground || bed ? 1 : v.m_plane;
    const float planeGain = dbToGain( planes * PlaneDb * static_cast<float>( 1 - plane ) );
    // Vary's slow swell (M6): moved by the block, taken by the grains born in it (each keeps its own gain)
    float swell = 1.0f;
    if ( v.m_swellDb != 0.0f && !ground && !bed && !figure )
    {
        v.m_swellPhase = std::fmod( v.m_swellPhase + TwoPi * v.m_swellRate * fdt, TwoPi );
        swell = dbToGain( v.m_swellDb * std::sin( v.m_swellPhase ) );
    }
    const float level = ( ground   ? GroundLevel * ( side != 0 ? SqrtHalf : 1.0f )
                          : bed    ? BedLevel
                          : figure ? VoiceLevel * velGain * FigureLift * p[ParamIdE::FIGURE_LEVEL] * m_figMatch
                                   : VoiceLevel * velGain * planeGain * guestGain * swell * v.m_formGain ) *
                        ( ground || bed || figure ? std::sqrt( v.m_env ) : v.m_env ) / std::sqrt( overlap );
    const float farAt = p[ParamIdE::DISTANCE] + planes * PlaneSpan * static_cast<float>( plane - 1 ) + v.m_farAdd -
                        0.5f * p[ParamIdE::PRESS_NEAR] * exPress;   // Press Near (plan I phase 5)
    const float farSpread = 0.15f + ( PlaneSpread - 0.15f ) * planes;
    const bool  nearVoice = plane == 0 && planes > 0.0f;
    // a near voice a point: its grains about its place, its clips' own stereo narrowed (the middle plane keeps its
    // spread -- as points the voices narrowed the presence 1.5-2 dB and lifted the mids' coherence 0.02 at most)
    const float panSpread = nearVoice ? 1.0f - NearPanKeep * planes : 1.0f;

    float tmpl[12];
    makeTemplate( v.m_note, ground || figure ? 0.15f : bed ? 0.6f : p[ParamIdE::CHORD], tmpl );
    std::uint32_t h = 2166136261u;
    for ( float t : tmpl ) h = ( h ^ static_cast<std::uint32_t>( std::lround( t * 64.0f ) ) ) * 16777619u;
    const bool newChord = h != v.m_tmplHash;
    v.m_tmplHash = h;

    const float pulse = bed || figure ? 0.0f : p[ParamIdE::PULSE];   // the bed and a figure neither pulse nor burst
    const float branch = bed || figure ? 0.0f : 0.9f * p[ParamIdE::BURST];
    const float base = density * ( 1.0f - branch );
    const float fs = static_cast<float>( m_cfg.m_sampleRate );
    if ( v.m_porta != 0.0f )
    {   // Portamento (plan I phase 4): the voice's pitch glides from where the last note stood
        const float step = v.m_portaRate * fdt;
        v.m_porta = std::fabs( v.m_porta ) <= step ? 0.0f : v.m_porta - std::copysign( step, v.m_porta );
    }
    v.m_offCents = ( ground || bed || figure ? 0.0f : v.m_porta ) + exBend;
    const float tune = centsOf( v.m_note ) + v.m_offCents;
    const std::int64_t blockStart = m_renderPos.load( std::memory_order_relaxed );
    double             t = v.m_untilNext;
    int                births = 0;
    const size_t       firstRequest = m_requests.size();
    // the cloud's phase (30.11.2026, Grains.cu alignStart): every grain of the voice starts on the voice's running
    // phase -- an oscillator at its pitch as heard (the note, the tuning, the swarm, a slide), as Empyrean's partials;
    // the grain's own detune and the octave it drew stay its own (the kernel finds the octave it holds)
    const double pitchHz =
        ConcertA * std::exp2( ( static_cast<double>( v.m_note ) - 69.0 + 0.01 * ( tune + centsOff + ( figure ? v.m_bend : 0.0f ) ) ) /
                           12.0 );
    v.m_heardHz = static_cast<float>( pitchHz );
    v.m_heardGain = level * std::sqrt( overlap ) / VoiceLevel;
    auto cloud = [&]( GrainRequest &q )
    {
        // not the ground's nor the bed's (01.12.2026): their few long grains have no noise to lose; on one phase the
        // ground's detuned fifth harmonic fell 2 dB against its fundamental (testGroundHarmonics, Phase 7.1's
        // harmonics beside the sine), and a bed on its voice's note cancelled it as often as it added (testBedAndTame:
        // power x0.53 with the bed)
        if ( !alignGrains() || ground || bed ) return;
        q.m_alignHz = static_cast<float>( pitchHz );
        q.m_alignPhase = static_cast<float>( std::fmod( v.m_phase + pitchHz * q.m_onsetSample / fs, 8.0 ) );
        q.m_alignOverlap = overlap;
        q.m_flags |= REQ_ALIGN;
    };
    // how many strands (01.12.2026, the user: "Ja, bitte mach das mit Density und Reverse"): Density's octaves over
    // its default, StrandsPerDoubling each -- the level takes the count unrounded, so a Density that moves moves it
    // without a step; a strand over the count lives its life out and is not born again
    const int   fixedStrands = strands();
    const float strandsWant =
        fixedStrands >= 0
            ? static_cast<float>( fixedStrands )
            : std::clamp( DefaultStrands + StrandsPerDoubling * std::log2( std::max( density, 1e-3f ) / StrandsAtDensity ),
                          StrandsLeast, static_cast<float>( MaxStrands ) );
    const int strandCount = static_cast<int>( std::lround( strandsWant ) );
    if ( strandCount > 0 && !ground && !bed && !figure )
    {   // the strands (30.11.2026; the user, of short grains' noise: "Kriegen wir das irgendwie weg?" -- and "Bleibt
        // denn dabei das wolkige ... erhalten?"): the voice's cloud as strandCount places of the library, each read on
        // without a seam (Grains.cu wsolaStart), each fading in and out as a sine over its life, staggered so their
        // powers add to a constant; their own detunes and places make the cloud, as Empyrean's partials do
        const double hop = std::round( StrandHop * fs );
        const double lifeBase =
            std::clamp( StrandLifePerLength * p[ParamIdE::LENGTH], StrandLifeLeast, StrandLifeMost ) *
            ( 0.5 + 0.5 * p[ParamIdE::COHERENCE] ) * fs;
        // a Hann window every hop sums to one in phase; the strands' sines squared add to strandCount / 2: the
        // power of the grains' cloud (the mean square of a Hann window, 3 / 8), lifted by what was measured
        const bool  byPath = m_pathChoice.load( std::memory_order_relaxed );
        const float strandLevel = VoiceLevel * velGain * planeGain * guestGain * swell * v.m_formGain * v.m_env *
                                  std::sqrt( 0.75f / strandsWant ) * dbToGain( byPath ? StrandPathLiftDb : StrandLiftDb );
        const float variety = p[ParamIdE::VARIETY];
        const int   current = m_currentGen.load( std::memory_order_relaxed );
        bool begun = false;   // a strand of the voice sounds already
        for ( const Strand &st : v.m_strands ) begun = begun || st.m_live;
        for ( int k = 0; k < MaxStrands; ++k )
        {
            Strand &st = v.m_strands[k];
            if ( !st.m_live && k >= strandCount ) continue;
            if ( !st.m_live )
            {   // a voice's first strands come staggered over a life: it sounds whole at once; one Density adds later
                // fades in
                st.m_live = true;
                st.m_choose = true;
                st.m_life = lifeBase * std::exp( 0.25f * rng.bipolar() );
                st.m_age = begun ? 0.0 : st.m_life * k / strandCount;
                st.m_untilNext = rng.uniform() * hop;
            }
            double tk = st.m_untilNext;
            while ( tk < n )
            {
                const int onset = static_cast<int>( tk );
                double    age = st.m_age + tk;
                if ( age >= st.m_life || ( st.m_gen >= 0 && st.m_gen != current && st.m_gen != m_prevGen ) )
                {   // its life is over (or its corpus gone): it begins anew elsewhere -- or, over the count, ends
                    if ( k >= strandCount )
                    {
                        st = Strand{};
                        break;
                    }
                    st.m_choose = true;
                    st.m_life = lifeBase * std::exp( 0.25f * rng.bipolar() );
                    st.m_age = -tk;
                    age = 0.0;
                }
                GrainRequest r{};
                std::memcpy( r.m_template, tmpl, sizeof( tmpl ) );
                if ( st.m_choose )
                {   // its colour, place and detune for its life
                    const float octaveDraw = rng.uniform();
                    st.m_oct = octaveDraw < p[ParamIdE::OCTAVES] * 0.35f
                                   ? ( v.m_note < OctaveUpBelow ? 12.0f : 0.0f )
                               : octaveDraw < p[ParamIdE::OCTAVES] * 0.5f ? -12.0f
                                                                          : 0.0f;
                    st.m_octave = rng.uniform() < p[ParamIdE::REGISTER];
                    st.m_reverse = rng.uniform() < p[ParamIdE::REVERSE];
                    const float u1 = std::max( rng.uniform(), 1e-7f ), u2 = rng.uniform();
                    st.m_cents = std::max( StrandDetune * p[ParamIdE::DETUNE] * v.m_detuneMul, StrandCentsLeast ) *
                                 std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( TwoPi * u2 );
                    st.m_pan = p[ParamIdE::WIDTH] * ( 1.0f - 0.6f * swarm ) * panSpread * rng.bipolar();
                    st.m_far = std::clamp( farAt + farSpread * rng.bipolar(), 0.0f, 1.0f );
                    st.m_bus = nearVoice && rng.uniform() < planes ? 2 : 0;
                }
                r.m_centre = static_cast<float>( v.m_note ) + st.m_oct;
                r.m_harmony = p[ParamIdE::HARMONY];
                r.m_shift = p[ParamIdE::SHIFT];
                const float overC4 = std::max( 0.0f, ( r.m_centre - 60.0f ) / 12.0f );
                const float underC4 = std::max( 0.0f, ( 60.0f - r.m_centre ) / 12.0f );
                r.m_bright = std::clamp( p[ParamIdE::BRIGHT] * v.m_brightMul + brightOff + 0.05f * rng.bipolar() -
                                             BrightPerOctave * overC4 - DarkPerOctave * underC4,
                                         0.0f, 1.0f );
                r.m_noise = p[ParamIdE::NOISE];
                r.m_onset = 0.0f;
                r.m_onsetWeight = 2.0f * p[ParamIdE::CALM];
                r.m_focus = p[ParamIdE::FOCUS];
                r.m_temperature = 0.005f + 0.25f * variety * variety;
                r.m_cents = tune + centsOff + st.m_cents + ( st.m_octave ? 0.0f : 100.0f * st.m_oct );
                r.m_length = static_cast<float>( 2.0 * hop );
                const float pan = std::clamp( v.m_pan + panOff + st.m_pan, -1.0f, 1.0f );
                const float theta = ( pan + 1.0f ) * 0.78539816f;
                // its sine over its life, at the grain's middle
                const float life = static_cast<float>( std::clamp( ( age + hop ) / st.m_life, 0.0, 1.0 ) );
                const float gain = strandLevel * std::sin( Pi * life );
                r.m_gainL = std::cos( theta ) * Sqrt2 * gain;
                r.m_gainR = std::sin( theta ) * Sqrt2 * gain;
                r.m_far = st.m_far;
                r.m_bus = st.m_bus;
                r.m_shape = 0.0f;   // a Hann window: in phase, the grains every hop sum to one
                r.m_flat = 0.0f;
                r.m_sourceWidth = p[ParamIdE::SOURCE_WIDTH] * panSpread;
                r.m_spray = std::min( p[ParamIdE::SPRAY], StrandSpray );
                r.m_stream = StrandStream + index * MaxStrands + k;
                r.m_onsetSample = onset;
                r.m_seed = static_cast<std::uint32_t>( rng.next() );
                r.m_flags = REQ_STRAND | ( st.m_octave ? REQ_OCTAVE : 0 ) | ( st.m_reverse ? REQ_REVERSE : 0 );
                r.m_alignHz = static_cast<float>( pitchHz );
                if ( st.m_choose )
                {
                    r.m_gen = birthGen();
                    if ( v.m_guest != 0u && guestSlotIn( r.m_gen, v.m_guest ) < 0 )
                    {   // a guest's note chooses in a generation that holds its guest
                        const int other = r.m_gen == m_prevGen ? current : m_prevGen;
                        if ( other >= 0 && guestSlotIn( other, v.m_guest ) >= 0 ) r.m_gen = other;
                    }
                    st.m_gen = r.m_gen;
                    st.m_choose = false;
                    st.m_read = 0.0;
                    const float left = static_cast<float>( ( st.m_life - age ) / fs );
                    if ( byPath )
                    {   // chosen by the whole stretch it will read, as Scan stands now
                        r.m_flags |= REQ_PATH;
                        r.m_scan = p[ParamIdE::SCAN] * left;
                        r.m_hop = static_cast<float>( std::clamp( age / st.m_life, 0.0, 1.0 ) );
                        r.m_alignOverlap = m_pathDice.load( std::memory_order_relaxed );
                    }
                    if ( m_strandLog != nullptr )
                    {
                        StrandChoice c;
                        c.m_at = ( static_cast<double>( blockStart ) + tk ) / fs;
                        c.m_note = v.m_note;
                        c.m_voice = index;
                        c.m_begin = static_cast<float>( age / st.m_life );
                        const float dir = st.m_reverse ? -1.0f : 1.0f;
                        c.m_from = byPath ? 0.0f : dir * static_cast<float>( age / fs ) * p[ParamIdE::SCAN];
                        c.m_way = dir * p[ParamIdE::SCAN] * left;
                        c.m_life = left;
                        c.m_noise = r.m_noise;
                        c.m_cents = r.m_cents;
                        std::memcpy( c.m_template, tmpl, sizeof( tmpl ) );
                        m_strandsBorn.push_back( { m_requests.size(), c } );
                    }
                }
                else
                {   // it reads on, its last grain hop samples back: its scan summed grain by grain (25.12.2026; until
                    // then its age times Scan as it stood, which a Scan the matrix moves threw about the clip, and a
                    // voice's first strands, begun in the middle of their life, jumped on at their second grain)
                    st.m_read += hop / fs * static_cast<double>( p[ParamIdE::SCAN] );
                    r.m_flags |= REQ_FOLLOW;
                    r.m_gen = st.m_gen;
                    r.m_scan = byPath ? static_cast<float>( st.m_read )
                                      : static_cast<float>( age / fs ) * p[ParamIdE::SCAN];
                    r.m_hop = static_cast<float>( hop );
                }
                pushRequest( r, r.m_gen, index, pan, r.m_centre, r.m_length / fs, gain );
                tk += hop;
            }
            if ( !st.m_live ) continue;   // it ended
            st.m_untilNext = tk - n;
            st.m_age += n;
        }
        return;
    }
    while ( t < n && births < MaxBirthsPerVoice )
    {
        const int onset = static_cast<int>( t );
        ++births;
        GrainRequest r{};
        std::memcpy( r.m_template, tmpl, sizeof( tmpl ) );
        // Phase 7.1 (18.11.2026): the octave up only for voices under C5, and the brightness asked for falls with the
        // register, 0.08 an octave over C4 -- a high voice reads darker units, not a bright one moved further up
        const float octaveDraw = rng.uniform();
        const float oct = octaveDraw < p[ParamIdE::OCTAVES] * 0.35f  ? ( v.m_note < OctaveUpBelow ? 12.0f : 0.0f )
                          : octaveDraw < p[ParamIdE::OCTAVES] * 0.5f ? -12.0f
                                                                     : 0.0f;
        r.m_centre = static_cast<float>( v.m_note ) + oct;
        r.m_harmony = p[ParamIdE::HARMONY];
        r.m_shift = p[ParamIdE::SHIFT];
        const float overC4 = std::max( 0.0f, ( r.m_centre - 60.0f ) / 12.0f );
        // 25.11.2026 (Rene: "tiefe Toene enthalten zuviele hohe Anteile"): under C4 it falls too, so a low voice reads
        // darker units instead of the preset's brightness moved two octaves down
        const float underC4 = std::max( 0.0f, ( 60.0f - r.m_centre ) / 12.0f );
        r.m_bright = std::clamp( p[ParamIdE::BRIGHT] * v.m_brightMul + brightOff + 0.05f * rng.bipolar() -
                                     BrightPerOctave * overC4 -
                                     DarkPerOctave * underC4,
                                 0.0f, 1.0f );
        r.m_noise = p[ParamIdE::NOISE];
        r.m_onset = 0.0f;   // Calm (12.11.2026): a strike's first moment is chosen less the calmer the voice
        r.m_onsetWeight = 2.0f * p[ParamIdE::CALM];
        r.m_focus = p[ParamIdE::FOCUS];
        const float variety = p[ParamIdE::VARIETY];
        r.m_temperature = 0.005f + 0.25f * variety * variety;
        // a Gaussian detune from two uniforms
        const float u1 = std::max( rng.uniform(), 1e-7f ), u2 = rng.uniform();
        const float g = std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( TwoPi * u2 );
        r.m_cents = tune + centsOff + p[ParamIdE::DETUNE] * v.m_detuneMul * g;
        const float len = length * std::exp( p[ParamIdE::LENGTH_JITTER] * 0.7f * rng.bipolar() );
        r.m_length = std::max( 16.0f, len * fs );
        const float pan =
            std::clamp( v.m_pan + panOff + p[ParamIdE::WIDTH] * ( 1.0f - 0.6f * swarm ) * panSpread * rng.bipolar(),
                        -1.0f, 1.0f );
        const float theta = ( pan + 1.0f ) * 0.78539816f;
        const float gain = level;
        r.m_gainL = std::cos( theta ) * Sqrt2 * gain;
        r.m_gainR = std::sin( theta ) * Sqrt2 * gain;
        r.m_far = std::clamp( farAt + farSpread * rng.bipolar(), 0.0f, 1.0f );
        // a near voice's grain past the blur and the ensemble with Depth's chance (all of them took a noise preset's
        // presence up 5-6 dB and its ticks by a hundred a minute: rain stood dry in front)
        r.m_bus = nearVoice && rng.uniform() < planes ? 2 : 0;
        r.m_shape = p[ParamIdE::SHAPE];
        r.m_flat = p[ParamIdE::FLAT];
        r.m_sourceWidth = p[ParamIdE::SOURCE_WIDTH] * panSpread;
        r.m_spray = p[ParamIdE::SPRAY];
        r.m_stream = index;
        r.m_onsetSample = onset;
        r.m_seed = static_cast<std::uint32_t>( rng.next() );
        r.m_flags = 0;
        if ( rng.uniform() < p[ParamIdE::REVERSE] ) r.m_flags |= REQ_REVERSE;
        if ( rng.uniform() < p[ParamIdE::REGISTER] )
            r.m_flags |= REQ_OCTAVE;   // the kernel moves it to the centre's octave, the drawn octave included
        else
            r.m_cents += 100.0f * oct;   // it keeps its own octave, and the drawn octave moves it
        // a follower reads on from its voice's anchor; the first grain and the first after a new chord choose
        if ( v.m_anchor >= 0 && !( newChord && births == 1 ) && rng.uniform() < p[ParamIdE::COHERENCE] )
            r.m_flags |= REQ_FOLLOW;
        // a follower reads on in its anchor's corpus while that is still played; a choice takes the fade's
        const bool anchorLive =
            v.m_anchorGen >= 0 &&
            ( v.m_anchorGen == m_currentGen.load( std::memory_order_relaxed ) || v.m_anchorGen == m_prevGen );
        if ( ( r.m_flags & REQ_FOLLOW ) && !anchorLive ) r.m_flags &= ~REQ_FOLLOW;
        if ( ground )
        {   // one octave, dark and tonal, chosen with little freedom, read on slowly, near and narrow
            r.m_centre = static_cast<float>( v.m_note );
            r.m_harmony = std::max( p[ParamIdE::HARMONY], 0.85f );
            r.m_shift = std::max( p[ParamIdE::SHIFT], 3.0f );
            r.m_bright = std::clamp( 0.15f + 0.3f * p[ParamIdE::BRIGHT] + 0.5f * brightOff, 0.0f, 1.0f );
            r.m_noise = 0.0f;
            r.m_focus = 0.6f;
            r.m_onsetWeight = 2.0f;
            r.m_temperature = 0.01f;
            r.m_cents = tune + centsOff + 3.0f * g;   // with the voices' walk: the intervals stay
            r.m_length = std::max( 16.0f, length * std::exp( 0.15f * rng.bipolar() ) * fs );
            const float gp = std::clamp(
                GroundSide * static_cast<float>( side ) + 0.1f * rng.bipolar() + 0.3f * panOff, -1.0f, 1.0f );
            const float gt = ( gp + 1.0f ) * 0.78539816f;
            r.m_gainL = std::cos( gt ) * Sqrt2 * gain;
            r.m_gainR = std::sin( gt ) * Sqrt2 * gain;
            r.m_far = 0.0f;
            r.m_shape = 0.0f;
            r.m_flat = 0.4f;
            r.m_sourceWidth = 0.3f;
            r.m_spray = 0.02f;
            r.m_flags = REQ_OCTAVE;
            if ( v.m_anchor >= 0 && !( newChord && births == 1 ) && rng.uniform() < 0.95f ) r.m_flags |= REQ_FOLLOW;
            r.m_bus = 1;
            if ( ( r.m_flags & REQ_FOLLOW ) && !anchorLive ) r.m_flags &= ~REQ_FOLLOW;
            r.m_gen = ( r.m_flags & REQ_FOLLOW ) ? v.m_anchorGen : birthGen();
            cloud( r );
            pushRequest( r, r.m_gen, index, gp, r.m_centre, r.m_length / fs, gain );
        }
        else if ( bed )
        {   // its chord tone, dark and calm, chosen with little freedom, read on slowly, wide and far (into the hall)
            r.m_centre = static_cast<float>( v.m_note );
            r.m_harmony = std::max( p[ParamIdE::HARMONY], 0.8f );
            r.m_shift = std::max( p[ParamIdE::SHIFT], 3.0f );
            r.m_bright = std::clamp( 0.1f + 0.4f * p[ParamIdE::BRIGHT] + 0.5f * brightOff, 0.0f, 1.0f );
            r.m_noise = 0.5f * p[ParamIdE::NOISE];
            r.m_focus = 0.5f;
            r.m_onsetWeight = 2.0f;
            r.m_temperature = 0.02f;
            r.m_cents = tune + centsOff + 5.0f * g;
            r.m_length = std::max( 16.0f, length * std::exp( 0.2f * rng.bipolar() ) * fs );
            const float bp = std::clamp( v.m_pan + 0.5f * rng.bipolar() + 0.3f * panOff, -1.0f, 1.0f );
            const float bt = ( bp + 1.0f ) * 0.78539816f;
            r.m_gainL = std::cos( bt ) * Sqrt2 * gain;
            r.m_gainR = std::sin( bt ) * Sqrt2 * gain;
            r.m_far =
                std::clamp( std::max( 0.65f, p[ParamIdE::DISTANCE] + planes * PlaneSpan ) + farSpread * rng.bipolar(),
                            0.0f, 1.0f );   // far, and with Depth behind the far voices
            r.m_shape = 0.0f;
            r.m_flat = 0.5f;
            r.m_sourceWidth = 0.6f;
            r.m_spray = 0.05f;
            r.m_flags = REQ_OCTAVE;
            if ( v.m_anchor >= 0 && !( newChord && births == 1 ) && rng.uniform() < 0.9f ) r.m_flags |= REQ_FOLLOW;
            if ( ( r.m_flags & REQ_FOLLOW ) && !anchorLive ) r.m_flags &= ~REQ_FOLLOW;
            r.m_gen = ( r.m_flags & REQ_FOLLOW ) ? v.m_anchorGen : birthGen();
            cloud( r );
            pushRequest( r, r.m_gen, index, bp, r.m_centre, r.m_length / fs, gain );
        }
        else if ( figure )
        {   // a figure's note (Phase 7.5): its pitch held, tonal by Figure Pure, short grains, a point near the ear
            const float pure = p[ParamIdE::FIGURE_PURE];
            r.m_centre = static_cast<float>( v.m_note );
            r.m_harmony = std::max( p[ParamIdE::HARMONY], 0.6f + 0.35f * pure );
            r.m_bright = std::clamp( p[ParamIdE::BRIGHT] - 0.15f * pure + 0.5f * brightOff + 0.03f * rng.bipolar() -
                                         BrightPerOctave * std::max( 0.0f, ( r.m_centre - 60.0f ) / 12.0f ),
                                     0.0f, 1.0f );
            r.m_noise = p[ParamIdE::NOISE] * ( 1.0f - pure );
            if ( nearEvent )   // a Sequence's bloom brightens it, the horizon darkens it (air)
                r.m_bright = std::clamp( r.m_bright + 0.12f * std::log2( v.m_bloom ) - 0.15f * v.m_dist, 0.0f, 1.0f );
            // a struck line's note begins on a strike of the recordings: its first grain asks for an onset, and is
            // let ring twice as long
            const bool strike = births == 1 && v.m_anchor < 0 && p[ParamIdE::FIGURE_ATTACK] < 0.1f;
            r.m_onset = strike ? 1.0f : 0.0f;
            r.m_onsetWeight = strike ? 2.0f : 2.0f * std::max( p[ParamIdE::CALM], 0.5f );
            r.m_focus = std::max( p[ParamIdE::FOCUS], 0.5f * pure );
            r.m_temperature = ( 0.005f + 0.25f * variety * variety ) * ( 1.0f - 0.8f * pure );
            r.m_cents = tune + centsOff + p[ParamIdE::DETUNE] * g * ( 1.0f - pure ) + v.m_bend;
            r.m_length =
                std::max( 16.0f, length * ( strike ? 2.0f : 1.0f ) * std::exp( 0.15f * rng.bipolar() ) * fs );
            const float fp =
                std::clamp( v.m_pan + 0.15f * ( 1.0f - pure ) * rng.bipolar() + 0.3f * panOff, -1.0f, 1.0f );
            const float ft = ( fp + 1.0f ) * 0.78539816f;
            r.m_gainL = std::cos( ft ) * Sqrt2 * gain;
            r.m_gainR = std::sin( ft ) * Sqrt2 * gain;
            const float depth = nearEvent ? v.m_dist : p[ParamIdE::FIGURE_DEPTH];   // a near event's moves
            r.m_far = std::clamp( depth + 0.04f * rng.bipolar(), 0.0f, 1.0f );
            r.m_bus = rng.uniform() < 1.0f - depth ? 2 : 0;   // near: past the blur, as a near voice
            r.m_shape = 0.0f;
            r.m_flat = 0.3f;
            r.m_sourceWidth = p[ParamIdE::SOURCE_WIDTH] * ( 1.0f - 0.9f * pure );
            r.m_flags = REQ_OCTAVE;
            if ( v.m_anchor >= 0 && !( newChord && births == 1 ) &&
                 rng.uniform() < std::max( p[ParamIdE::COHERENCE], 0.7f ) )
                r.m_flags |= REQ_FOLLOW;
            if ( ( r.m_flags & REQ_FOLLOW ) && !anchorLive ) r.m_flags &= ~REQ_FOLLOW;
            r.m_gen = ( r.m_flags & REQ_FOLLOW ) ? v.m_anchorGen : birthGen();
            cloud( r );
            pushRequest( r, r.m_gen, index, fp, r.m_centre, r.m_length / fs, gain );
        }
        else
        {
            r.m_gen = ( r.m_flags & REQ_FOLLOW ) ? v.m_anchorGen : birthGen();
            if ( v.m_guest != 0u && guestSlotIn( r.m_gen, v.m_guest ) < 0 )
            {   // a guest's note chooses in a generation that holds its guest (a corpus fade's other one)
                const int other = r.m_gen == m_prevGen ? m_currentGen.load( std::memory_order_relaxed ) : m_prevGen;
                if ( other >= 0 && guestSlotIn( other, v.m_guest ) >= 0 )
                {
                    r.m_gen = other;
                    r.m_flags &= ~REQ_FOLLOW;
                }
            }
            cloud( r );
            pushRequest( r, r.m_gen, index, pan, r.m_centre, len, gain );
        }
        // the next birth: Poisson to an even pulse, lifted by the burst's excitation
        v.m_excite += branch / BurstTau;
        const float rateNow = std::max( 1e-3f, base + v.m_excite );
        const float e = -std::log( std::max( rng.uniform(), 1e-7f ) );
        const double gap = ( ( 1.0f - pulse ) * e + pulse ) / rateNow * fs;
        v.m_excite *= std::exp( -static_cast<float>( gap / fs ) / BurstTau );
        t += std::max( gap, 1.0 );
    }
    if ( t < n ) t = n;   // too many births: the rest of this block is skipped
    v.m_untilNext = t - n;
    v.m_phase = std::fmod( v.m_phase + pitchHz * n / fs, 8.0 );   // the cloud's oscillator runs on
    // the anchor: the voice's last chosen grain of this block; the followers read on from it (Grains.h)
    for ( size_t i = m_requests.size(); i-- > firstRequest; )
        if ( !( m_requests[i].m_flags & REQ_FOLLOW ) )
        {
            m_requests[i].m_flags |= REQ_ANCHOR;
            v.m_anchor = blockStart + m_requests[i].m_onsetSample;
            v.m_anchorGen = m_requests[i].m_gen;
            break;
        }
    for ( size_t i = firstRequest; i < m_requests.size(); ++i )
        if ( m_requests[i].m_flags & REQ_FOLLOW )
            m_requests[i].m_scan = static_cast<float>( blockStart + m_requests[i].m_onsetSample - v.m_anchor ) / fs *
                                   p[ParamIdE::SCAN] *
                                   ( ground ? 0.5f
                                     : bed  ? 0.3f
                                            : 1.0f );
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
    m_dropFell = true;   // the Drop source's flash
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
    // Phase 7.1 (19.11.2026): a drop two octaves over the root asked for 0.15 more brightness than the voices and
    // hardly held to it -- Far Frozen Cello's presence rose 30 dB in a drop, 13 LU over its half minute. Now it falls
    // with the register as a voice's does, is capped, held to (Focus 0.6), and 3 dB lower.
    const float overC4 = std::max( 0.0f, ( static_cast<float>( note ) - 60.0f ) / 12.0f );
    r.m_bright = std::clamp( p[ParamIdE::BRIGHT] + 0.15f - BrightPerOctave * overC4, 0.0f, DropBrightMax );
    r.m_noise = std::min( p[ParamIdE::NOISE], 0.3f );
    r.m_onset = 1.0f;
    r.m_onsetWeight = 1.5f;
    r.m_focus = 0.6f;
    r.m_temperature = 0.03f;
    r.m_cents = centsOf( note );
    const float len = p[ParamIdE::DROP_LENGTH] * std::exp( 0.3f * m_rng.bipolar() );
    r.m_length = len * fs;
    const float pan = 0.85f * m_rng.bipolar();
    const float theta = ( pan + 1.0f ) * 0.78539816f;
    const float gain = DropGain * p[ParamIdE::DROP_LEVEL];
    r.m_gainL = std::cos( theta ) * Sqrt2 * gain;
    r.m_gainR = std::sin( theta ) * Sqrt2 * gain;
    r.m_far = std::clamp( 0.35f + 0.5f * p[ParamIdE::DISTANCE], 0.0f, 1.0f );
    r.m_shape = -0.85f;
    r.m_flat = 0.05f;
    r.m_sourceWidth = 0.8f;
    r.m_spray = 0.0f;
    r.m_stream = DropStream;
    r.m_onsetSample = onset;
    r.m_seed = static_cast<std::uint32_t>( m_rng.next() );
    r.m_flags = REQ_OCTAVE;
    r.m_gen = birthGen();
    pushRequest( r, r.m_gen, DropStream, pan, r.m_centre, len, gain );
    {   // for a visualiser (ScoreNotes.h)
        const std::int64_t from = m_renderPos.load( std::memory_order_relaxed ) + onset;
        m_scoreDrops[m_scoreDropCount % ScoreDrops] = { static_cast<float>( frequencyOf( note ) ), gain / VoiceLevel,
                                                        from, from + static_cast<std::int64_t>( len * fs ),
                                                        m_scoreDropCount };
        ++m_scoreDropCount;
    }
    m_dropNote = note;   // the chord masks hold its partials open while it sounds
    m_dropLeft = static_cast<double>( onset ) + static_cast<double>( len * fs );
}

void Engine::beginGlide( double seconds )
{
    m_glideAsk.store( std::max( 0.05, seconds ), std::memory_order_release );
}

/**
 * @brief The generation a birth chooses from: the new corpus with the fade's share, else the one it leaves.
 * @return the generation
 */
int Engine::birthGen()
{
    const int cur = m_currentGen.load( std::memory_order_relaxed );
    if ( m_prevGen >= 0 && m_rng.uniform() >= m_genFade ) return m_prevGen;
    return cur;
}

void Engine::setMorphSlot( int slot, const ParamValues &values, const std::string &modText )
{
    {
        const std::lock_guard<std::mutex> lock( m_slotLock );
        m_pendingSlots[slot & 1].set( values, modText );
    }
    m_slotSet[slot & 1].store( true, std::memory_order_relaxed );
    m_slotVersion.fetch_add( 1, std::memory_order_release );
}

void Engine::setModText( const std::string &text )
{
    std::lock_guard<std::mutex> lock( m_modMutex );
    m_modPending = text;
    m_modText = text;
    m_modDirty.store( true, std::memory_order_release );
}

void Engine::setHostClock( double bpm, double ppq, bool playing )
{
    m_hostBpm.store( bpm > 0.0 && std::isfinite( bpm ) ? bpm : 0.0, std::memory_order_relaxed );
    m_hostPlaying.store( playing, std::memory_order_relaxed );
    m_hostPpq.store( std::isfinite( ppq ) ? ppq : -1.0, std::memory_order_relaxed );
    m_hostStamp.store( m_outPos.load( std::memory_order_relaxed ), std::memory_order_release );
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
            for ( auto &r : m_rows ) r = ModRow{};
            modRowsFromText( m_modPending, m_rows, MorphRows );
            m_modDirty.store( false, std::memory_order_relaxed );
        }
    }
    const ParamValues &p = m_cur;
    ModInputs          in;
    for ( int i = 0; i < NumLfos; ++i )
    {   // the first four where they always stood, the four more (13.11.2026) at the end of the table
        const int s = i < 4 ? static_cast<int>( ParamIdE::LFO1_SHAPE ) + 2 * i
                            : static_cast<int>( ParamIdE::LFO5_SHAPE ) + 2 * ( i - 4 );
        in.m_lfoShape[i] = static_cast<int>( p.m_v[s] );
        in.m_lfoRate[i] = p.m_v[s + 1];
        in.m_macro[i] =
            p.m_v[i < 4 ? static_cast<int>( ParamIdE::MACRO1 ) + i : static_cast<int>( ParamIdE::MACRO5 ) + i - 4];
    }
    for ( int e = 0; e < NumEnvs; ++e )
    {
        const int s = e < 2 ? static_cast<int>( ParamIdE::ENV1_SHAPE ) + 2 * e
                            : static_cast<int>( ParamIdE::ENV3_SHAPE ) + 2 * ( e - 2 );
        in.m_envShape[e] = static_cast<int>( p.m_v[s] );
        in.m_envRate[e] = p.m_v[s + 1];
    }
    for ( int i = 0; i < NumLfos; ++i )
    {   // plan I phase 3: phase, depth, sync and mode, four per LFO
        const int b = static_cast<int>( ParamIdE::LFO1_PHASE ) + 4 * i;
        in.m_lfoPhase[i] = p.m_v[b];
        in.m_lfoDepth[i] = p.m_v[b + 1];
        in.m_lfoBeats[i] = SyncBeats[std::clamp( static_cast<int>( std::lround( p.m_v[b + 2] ) ), 0, NumSyncDivs - 1 )];
        in.m_lfoRetrigger[i] = std::lround( p.m_v[b + 3] ) == 1;
    }
    for ( int e = 0; e < NumEnvs; ++e )
    {   // depth and sync, two per envelope
        const int b = static_cast<int>( ParamIdE::ENV1_DEPTH ) + 2 * e;
        in.m_envDepth[e] = p.m_v[b];
        in.m_envBeats[e] = SyncBeats[std::clamp( static_cast<int>( std::lround( p.m_v[b + 1] ) ), 0, NumSyncDivs - 1 )];
    }
    in.m_beats = m_clockBeats;
    in.m_bpm = m_clockBpm;
    in.m_noteStart = m_noteStarted;
    m_noteStarted = false;
    in.m_randomNote = m_randomNote;
    in.m_leniaRate = p[ParamIdE::LENIA_RATE];
    in.m_leniaGrowth = p[ParamIdE::LENIA_GROWTH];
    in.m_resChaos = p[ParamIdE::RES_CHAOS];
    in.m_resMemory = p[ParamIdE::RES_MEMORY];
    in.m_resInput = p[ParamIdE::RES_INPUT];
    in.m_rissetRate = p[ParamIdE::RISSET_RATE];
    in.m_rissetTime = p[ParamIdE::RISSET_TIME];
    in.m_rissetQuicker = p[ParamIdE::RISSET_WAY] >= 0.5f;
    // the night where the instrument is: the sun looked at once a second, its clock running on with the time rendered
    m_sunTime += dt;
    if ( --m_nightTick <= 0 )
    {
        m_nightTick = std::max( 1, static_cast<int>( 1.0f / std::max( dt, 1e-4f ) ) );
        m_night = nightOf( sunElevation( m_sunTime, m_latitude, m_longitude ) );
    }
    in.m_night = m_night;
    in.m_drop = m_dropFell;
    m_dropFell = false;
    in.m_heardFar = m_heardFar;
    in.m_heardCentroid = m_heardCentroid;
    in.m_heardFlux = m_heardFlux;
    {
        // The Beat (Noctuary's): the two lowest distinct pitches, the simplest ratio near their interval, and the
        // difference of the harmonics that would meet if it were just. And the chord's roughness: Sethares' dissonance
        // curve (after Plomp and Levelt) over the first eight harmonics of every pair of sounding voices, weighted by
        // their envelopes and 1/h -- every eighth block (the source is smoothed over a second anyway).
        double hz[MaxVoices];
        float  gain[MaxVoices];
        int    count = 0;
        for ( const auto &v : m_voices )
            if ( v.m_note >= 0 && v.m_env > 0.0f && m_scaleIndex >= 0 )
            {
                hz[count] = frequencyOf( v.m_note );
                gain[count++] = v.m_env;
            }
        double f1 = 0.0, f2 = 0.0;
        for ( int k = 0; k < count; ++k )
            if ( f1 <= 0.0 || hz[k] < f1 ) f1 = hz[k];
        for ( int k = 0; k < count && f1 > 0.0; ++k )
            if ( hz[k] / f1 > 1.003 && ( f2 <= 0.0 || hz[k] < f2 ) ) f2 = hz[k];
        float want = 0.0f;
        if ( f1 > 0.0 && f2 > 0.0 )
        {
            static const int Ratios[][2] = { { 1, 1 }, { 6, 5 }, { 5, 4 }, { 4, 3 }, { 3, 2 }, { 8, 5 },
                                             { 5, 3 }, { 7, 4 }, { 2, 1 }, { 5, 2 }, { 3, 1 }, { 4, 1 } };
            const double     r = f2 / f1;
            double           bestErr = 1e30;
            int              bp = 1, bq = 1;
            for ( const auto &pq : Ratios )
            {
                const double err = std::fabs( std::log( r / ( static_cast<double>( pq[0] ) / pq[1] ) ) );
                if ( err < bestErr )
                {
                    bestErr = err;
                    bp = pq[0];
                    bq = pq[1];
                }
            }
            want = static_cast<float>( std::fabs( static_cast<double>( bq ) * f2 - static_cast<double>( bp ) * f1 ) );
            if ( !( want == want ) || want > 30.0f ) want = 30.0f;
        }
        in.m_beatHz = want;
        if ( --m_roughTick <= 0 )
        {
            m_roughTick = 8;
            double rough = 0.0, weight = 0.0;
            for ( int a = 0; a < count; ++a )
                for ( int b = a + 1; b < count; ++b )
                    for ( int ha = 1; ha <= 8; ++ha )
                        for ( int hb = 1; hb <= 8; ++hb )
                        {
                            const double fa = hz[a] * ha, fb = hz[b] * hb;
                            const double s = 0.24 / ( 0.021 * std::min( fa, fb ) + 19.0 ), d = std::fabs( fb - fa ) * s;
                            const double w = static_cast<double>( gain[a] ) * gain[b] / ( ha * hb );
                            rough += w * ( std::exp( -3.5 * d ) - std::exp( -5.75 * d ) );
                            weight += w;
                        }
            // scaled so that a minor second reads about 0.55 and a pure fifth under 0.1 (Empyrean's)
            m_roughness = weight > 1.0e-12 ? static_cast<float>( 16.0 * rough / weight ) : 0.0f;
        }
        in.m_roughness = m_roughness;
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
    in.m_voiceEnv = loudest;
    in.m_births = m_birthRate.load( std::memory_order_relaxed );
    in.m_heardDb = m_heardDb;
    in.m_heardBright = m_heardBright;
    m_mods.advance( dt, in );
    for ( int s = 0; s < NumModSources; ++s )
        m_sourceView[s].store( m_mods.value( static_cast<ModSourceE>( s ) ), std::memory_order_relaxed );

    // the matrix: depth times the source (times the via, 0 .. 1) on the target's normalised axis
    // (during a glide the matrix it leaves fades out as the new one fades in)
    float       norm[NumParams];
    bool        moved[NumParams] = {};
    const float wNew = m_glideT < 1.0f ? morphCurve( m_glideT ) : 1.0f;
    for ( int k = 0; k < 2 * MorphRows; ++k )
    {
        const bool old = k >= MorphRows;
        if ( old && wNew >= 1.0f ) break;
        ModRow r = old ? m_fromRows[k - MorphRows]
                       : m_abNow ? ( k < m_abOut.m_rowCount ? m_abOut.m_rows[k] : ModRow{} )   // Morph A - B's
                                 : m_rows[k];
        r.m_depth *= old ? 1.0f - wNew : wNew;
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
    for ( int k = 0; k < MorphRows; ++k )   // the rows in force, where a glide begins from (plan I phase 6)
        m_rowsUsed[k] = m_abNow ? ( k < m_abOut.m_rowCount ? m_abOut.m_rows[k] : ModRow{} ) : m_rows[k];
    for ( int i = 0; i < NumParams; ++i )
    {
        const ParamIdE id = static_cast<ParamIdE>( i );
        if ( moved[i] ) m_cur.m_v[i] = clampParam( id, paramFromNorm( id, norm[i] ) );
        m_played[i].store( paramToNorm( id, m_cur.m_v[i] ), std::memory_order_relaxed );
    }
}

/**
 * @brief The ground (12.11.2026): a voice of long grains on the pitch class of the lowest voice playing, in the octave
 *        from C2 -- what a bass player would hold. It follows the lowest voice once it has stood GroundHold seconds,
 *        at once when its own pitch class has left the chord; the old ground fades over its release as the new one
 *        comes in. Nothing playing, it lets go. As a pedal (setGroundPedal()) it stands on the frame's bass: the
 *        centre, or where a figure's bass goes.
 * @param[in] dt  seconds in the block
 */
void Engine::updateGround( double dt )
{
    m_groundHeld += dt;
    int  lowest = -1;
    bool any = false;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 )
        {
            any = true;
            // the second conductor's notes are a background: the ground follows the first and the hand (7.5)
            if ( !v.m_releasing && v.m_source != 4 && ( lowest < 0 || v.m_note < lowest ) ) lowest = v.m_note;
        }
    int want = m_groundNote;
    const int centre = m_groundPedal ? m_brain.frameCentre() : -1;
    if ( !any )
        want = -1;
    else if ( centre >= 0 )
        want = GroundLow + ( centre + m_brain.frameBassOffset() ) % 12;
    else if ( lowest >= 0 )
    {
        const int  candidate = GroundLow + ( ( lowest % 12 ) + 12 ) % 12;
        const bool gone = m_groundNote < 0 || m_chord[( ( m_groundNote % 12 ) + 12 ) % 12] < 0.3f;
        if ( candidate != m_groundNote && ( gone || m_groundHeld >= GroundHold ) ) want = candidate;
    }
    if ( want == m_groundNote ) return;
    for ( auto &g : m_ground )
        if ( g.m_note >= 0 ) g.m_releasing = true;
    for ( auto &g : m_groundR )
        if ( g.m_note >= 0 ) g.m_releasing = true;
    m_groundNote = want;
    m_groundHeld = 0.0;
    if ( want < 0 ) return;
    // the slot that is free, else the quieter
    const size_t k = m_ground[0].m_note < 0                                            ? 0
                     : m_ground[1].m_note < 0 || m_ground[1].m_env < m_ground[0].m_env ? 1
                                                                                       : 0;
    Voice       &v = m_ground[k];
    v = Voice{};
    v.m_note = want;
    v.m_source = 2;
    v.m_age = ++m_voiceClock;
    v.m_untilNext = m_rng.uniform() * m_cfg.m_gpuBlock;
    for ( float &w : v.m_walk ) w = m_rng.bipolar();
    // Phase 7.3: its right half, the same note with grains of its own (the lows were one stream, mono: correlation
    // 0.73 in 56-250 Hz against Robert Rich's 0.16)
    Voice &r = m_groundR[k];
    r = v;
    r.m_untilNext = m_rng.uniform() * m_cfg.m_gpuBlock;
    for ( float &w : r.m_walk ) w = m_rng.bipolar();
}

/**
 * @brief The bed (13.11.2026): up to three voices of long, calm grains on the chord's strongest pitch classes in the
 *        octave from G3, far and wide, as loud as the voices leave room for -- Bed times how far their envelopes summed
 *        stand under a full cluster (BedFull). A thin passage, a single plucked voice, a chord the conductor lets go of:
 *        the bed comes in over seconds and goes again when the voices fill. A pitch class that leaves the chord fades.
 * @param[in] dt  seconds in the block
 */
void Engine::updateBed( double dt )
{
    (void)dt;
    float presence = 0.0f;
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 ) presence += v.m_env;
    const float bed = m_cur[ParamIdE::BED];
    const float fill = bed * std::clamp( 1.0f - presence / BedFull, 0.0f, 1.0f );
    // Phase 7.2: up to three of the chord's pitch classes, its other notes first -- the third, then the fifth, then the
    // seventh, the root last (the ground and the lowest voice hold it): the bed from C3 had stacked the root's octaves
    const int rootPc = m_groundNote >= 0 ? ( ( m_groundNote % 12 ) + 12 ) % 12 : -1;
    auto      rank = [rootPc]( int pc )
    {
        if ( rootPc < 0 ) return 1.0f;
        switch ( ( pc - rootPc + 12 ) % 12 )
        {
        case 0: return 0.0f;
        case 3:
        case 4: return 4.0f;
        case 7: return 3.0f;
        case 10:
        case 11: return 2.0f;
        default: return 1.0f;
        }
    };
    int   want[3], count = 0;
    float weight[3] = {};
    for ( int pc = 0; pc < 12; ++pc )
    {
        if ( m_chord[pc] <= 0.3f ) continue;
        const float w = 10.0f * rank( pc ) + m_chord[pc];   // its rank first, its weight among equals
        int at = count < 3 ? count++ : -1;
        if ( at < 0 )
        {   // the weakest of the three, if this one is stronger
            int weakest = 0;
            for ( int k = 1; k < 3; ++k )
                if ( weight[k] < weight[weakest] ) weakest = k;
            if ( w <= weight[weakest] ) continue;
            at = weakest;
        }
        want[at] = static_cast<int>( BedLow ) + ( ( pc - static_cast<int>( BedLow ) ) % 12 + 12 ) % 12;
        weight[at] = w;
    }
    // The bass rule for the bed too (30.12.2026, with the pedal): under 200 Hz the centre and its fifth alone. The octave
    // from C3 had put a minor seventh at 130 Hz a whole tone under the root at 145 Hz. The others go up an octave.
    if ( const int centre = m_groundPedal ? m_brain.frameCentre() : -1; centre >= 0 )
        for ( int k = 0; k < count; ++k )
            if ( const int above = ( ( want[k] - centre - m_brain.frameBassOffset() ) % 12 + 12 ) % 12;
                 above != 0 && above != 7 && frequencyOf( want[k] ) < ClusterBrain::frameBassTop() )
                want[k] += 12;
    const bool keep = count == 0;   // no chord yet (or none heard): the bed holds what it has
    for ( auto &b : m_bed )
    {
        if ( b.m_note < 0 || b.m_releasing ) continue;
        bool stays = keep;
        for ( int k = 0; k < count; ++k )
            if ( want[k] == b.m_note ) stays = true;
        if ( !stays || bed <= 0.0f )
            b.m_releasing = true;
        else
        {
            b.m_aim = fill;
            if ( fill < 0.005f && b.m_env < 0.002f ) b.m_note = -1;   // gone quiet: its slot is free again
        }
    }
    if ( fill < 0.02f || keep ) return;
    for ( int k = 0; k < count; ++k )
    {
        bool playing = false;
        for ( const auto &b : m_bed )
            if ( b.m_note == want[k] && !b.m_releasing ) playing = true;
        if ( playing ) continue;
        Voice *slot = nullptr;
        for ( auto &b : m_bed )
            if ( b.m_note < 0 )
            {
                slot = &b;
                break;
            }
        if ( slot == nullptr )
            for ( auto &b : m_bed )
                if ( b.m_releasing && ( slot == nullptr || b.m_env < slot->m_env ) ) slot = &b;
        if ( slot == nullptr ) break;
        *slot = Voice{};
        slot->m_note = want[k];
        slot->m_source = 3;
        slot->m_aim = fill;
        slot->m_age = ++m_voiceClock;
        slot->m_untilNext = m_bedRng.uniform() * m_cfg.m_gpuBlock;
        slot->m_pan = 0.6f * m_bedRng.bipolar();
        for ( float &w : slot->m_walk ) w = m_bedRng.bipolar();
    }
}

/**
 * @brief The sub (12.11.2026, Noctuary's Foundation): a sine an octave under the ground (two over 50 Hz), Sub Tone
 *        towards a triangle, gliding to a new ground over about a second; its level is the ground voices' envelope.
 *        Writes m_floorBuf[2] and [3] at a level of one (SubShare).
 * @param[in] n  samples in the block
 */
void Engine::renderSub( int n )
{
    float env = 0.0f;
    for ( const auto &g : m_ground )
        if ( g.m_note >= 0 ) env = std::max( env, g.m_env );
    float *L = m_floorBuf[2].data(), *R = m_floorBuf[3].data();
    if ( env <= 0.0f && m_subLevel < 1e-5f )
    {
        m_subLevel = 0.0f;
        std::fill_n( L, n, 0.0f );
        std::fill_n( R, n, 0.0f );
        return;
    }
    const double fs = m_cfg.m_sampleRate;
    if ( m_groundNote >= 0 )
    {
        // an octave under the ground (32.7-61.7 Hz). Until Phase 7.1 two octaves where that stood over 50 Hz: 26-31
        // Hz, power no ear counts as bass. Not the ground's own pitch either: the units are not tuned yet (Phase
        // 7.2), and a sine in unison with a grain some cents off beats.
        const double want = 0.5 * frequencyOf( m_groundNote );
        if ( m_subHz <= 0.0 ) m_subHz = want;
        // a pedal changes its tone while it is down, as Noctuary's Foundation: a bass that speaks again, not a siren
        const bool moves = m_groundPedal && std::fabs( std::log2( want / m_subHz ) ) > 0.5 / 12.0;
        if ( moves && m_subDuck < 0.1f ) m_subHz = want;
        const float aim = moves && m_subHz != want ? 0.0f : 1.0f;
        m_subDuck += ( aim - m_subDuck ) * ( 1.0f - std::exp( -static_cast<float>( n / fs ) / ( aim < 1.0f ? 0.6f : 2.0f ) ) );
        if ( aim == 1.0f && m_subDuck > 0.999f ) m_subDuck = 1.0f;
        if ( !moves ) m_subHz *= std::pow( want / m_subHz, 1.0 - std::exp( -static_cast<double>( n ) / fs ) );
        env *= m_subDuck;
    }
    if ( m_subHz <= 0.0 ) m_subHz = 40.0;
    const float  tone = m_cur[ParamIdE::SUB_TONE];
    const float  l0 = m_subLevel, dl = ( env - l0 ) / static_cast<float>( n );
    const double inc = m_subHz / fs;
    // Phase 7.3: a quadrature pair, the right 70 degrees behind the left -- a correlation of about a third, 1.7 dB lost
    // in mono (it was one sine in the middle)
    auto shape = [tone]( double ph )
    {
        const float s = static_cast<float>( std::sin( TwoPiD * ph ) );
        const float t = 4.0f * std::fabs( static_cast<float>( ph ) - 0.5f ) - 1.0f;
        return ( 1.0f - tone ) * s + tone * t;
    };
    for ( int i = 0; i < n; ++i )
    {
        m_subPhase += inc;
        if ( m_subPhase >= 1.0 ) m_subPhase -= 1.0;
        const double behind =
            m_subPhase >= SubQuadrature ? m_subPhase - SubQuadrature : m_subPhase - SubQuadrature + 1.0;
        const float level = SubShare * ( l0 + dl * static_cast<float>( i + 1 ) );
        L[i] = level * shape( m_subPhase );
        R[i] = level * shape( behind );
    }
    m_subLevel = env;
}

/**
 * @brief Spread's step (27.11.2026, PLAN_MOTION M15): the shares of the ground's fundamental power its fifth and its
 *        octave take, as two sines between 100 and 215 Hz beside the ground's grains.
 *
 * Measured against the references the strongest low semitone held 22 .. 26 % of the power (theirs 14 .. 21 %) and was
 * the ground's all the time. So the ground shares its power with its fifth (Spread x 0.45 x w5) and its octave (Spread
 * x 0.30 x (0.3 + 0.7 x pieceArc) x w8), the root keeping the rest; w5 and w8 wander slowly, two sines each of periods
 * that never meet (97 and 61 s, 131 and 79 s), no dice. The user's bass rule holds: under 100 Hz the root alone, both
 * folded into 100 .. 215 Hz, an octave that would fold onto the ground itself left out. The fifth only where the tuning
 * has one (within 20 cents of 3:2) and the frame's chord holds it or has no tone a semitone beside it; the octave only
 * where the tuning's lies within 10 cents of 2:1 and no tone of the frame stands a semitone beside the bass. The shares
 * glide over three seconds, the pitches over about one (as the sub's). FloorMatch measures the sines with the ground,
 * so the floor's level stays its business. At Spread 0, the shares gone, nothing is touched.
 * @param[in] n  samples in the block
 * @return true when the block mixes the spread (m_spreadAmp and m_spreadHz set), false when the ground is as before
 */
bool Engine::stepSpread( int n )
{
    const float spread = std::clamp( m_cur[ParamIdE::FLOOR_SPREAD], 0.0f, 1.0f );
    if ( spread <= 0.0f && m_spreadShare[0] < 1e-5f && m_spreadShare[1] < 1e-5f )
    {
        m_spreadShare[0] = m_spreadShare[1] = 0.0f;
        m_spreadAmp[0] = 1.0f;
        m_spreadAmp[1] = m_spreadAmp[2] = 0.0f;
        return false;
    }
    const double fs = m_cfg.m_sampleRate, dt = static_cast<double>( n ) / fs, turn = TwoPiD;
    m_spreadTime += dt;
    const double t = m_spreadTime;
    const float  w5 =
        0.5f + 0.25f * static_cast<float>( std::sin( turn * t / 97.0 ) + std::sin( turn * t / 61.0 + 1.0 ) );
    const float w8 =
        0.5f + 0.25f * static_cast<float>( std::sin( turn * t / 131.0 + 2.0 ) + std::sin( turn * t / 79.0 + 3.0 ) );
    float want[2] = { 0.0f, 0.0f };
    if ( m_groundNote >= 0 )
    {
        const double f0 = frequencyOf( m_groundNote ), f7 = frequencyOf( std::min( m_groundNote + 7, 127 ) ),
                     f12 = frequencyOf( std::min( m_groundNote + 12, 127 ) );
        const bool fifthTuned =
            f0 > 0.0 && f7 > 0.0 && std::fabs( 1200.0 * std::log2( f7 / f0 ) - 701.955 ) <= 20.0;
        const bool octaveTuned =
            f0 > 0.0 && f12 > 0.0 && std::fabs( 1200.0 * std::log2( f12 / f0 ) - 1200.0 ) <= 10.0;
        const uint32_t chord = m_brain.frameTones();   // bit k: k semitones over the frame's centre; 0: no frame
        const int      centre = m_brain.frameCentre();
        const int      base = centre >= 0 ? ( ( m_groundNote - centre ) % 12 + 12 ) % 12 : 0;
        auto           holds = [&]( int k ) { return ( ( chord >> ( ( base + k ) % 12 ) ) & 1u ) != 0u; };
        double         at[2] = { f7, f12 };
        for ( double &f : at )
        {   // into 100 .. 215 Hz; a tuning that gives no finite pitch gives no tone
            if ( !std::isfinite( f ) || f <= 0.0 )
            {
                f = 0.0;
                continue;
            }
            while ( f < 100.0 ) f *= 2.0;
            while ( f >= 215.0 ) f *= 0.5;
        }
        const bool fifthMay = fifthTuned && ( chord == 0u || holds( 7 ) || ( !holds( 6 ) && !holds( 8 ) ) );
        // the octave over 215 Hz would fold onto the ground itself (A2 .. B2): left out there
        const bool octaveMay = octaveTuned && f12 < 215.0 && ( chord == 0u || ( !holds( 1 ) && !holds( 11 ) ) );
        // Smaller shares than Noctuary's 0.45 and 0.30: here the floor's measure reads the bass band alone, so what
        // the fifth and the octave take out of it the floor adds again -- at these shares about a decibel at most --
        // and the ground is grains already, not one sine (its strongest low semitone held 22 .. 26 % before).
        if ( fifthMay && at[0] > 0.0 ) want[0] = spread * 0.30f * w5;
        if ( octaveMay && at[1] > 0.0 )
            want[1] = spread * 0.20f * ( 0.3f + 0.7f * std::clamp( m_brain.pieceArc(), 0.0f, 1.0f ) ) * w8;
        for ( int k = 0; k < 2; ++k )
        {   // A tone never slides: one that is silent takes its pitch at once; one that sounds and is to stand
            // elsewhere (the ground moved, the fold changed) is taken away first and comes back on its new pitch.
            if ( at[k] <= 0.0 ) continue;
            if ( m_spreadHz[k] <= 0.0 || m_spreadShare[k] < 1e-3f )
                m_spreadHz[k] = at[k];
            else if ( std::fabs( std::log2( at[k] / m_spreadHz[k] ) ) > 1.0 / 240.0 )   // five cents
                want[k] = 0.0f;
        }
    }
    const float c = 1.0f - std::exp( -static_cast<float>( dt ) / 3.0f );
    for ( int k = 0; k < 2; ++k ) m_spreadShare[k] += c * ( want[k] - m_spreadShare[k] );
    m_spreadAmp[0] = std::sqrt( std::max( 0.0f, 1.0f - m_spreadShare[0] - m_spreadShare[1] ) );
    m_spreadAmp[1] = std::sqrt( m_spreadShare[0] );
    m_spreadAmp[2] = std::sqrt( m_spreadShare[1] );
    return true;
}

/**
 * @brief Tells the chord masks the partials of the notes sounding (Phase 7.2): the voices', the bed's, the ground's and
 *        a drop's while it sounds -- their first MaskHarmonics under ChordMask::Top, in the conductor's own tuning and
 *        the swarm's shared walk.
 * @param[in] n  samples in the block (a drop's time runs down by it)
 */
void Engine::maskPartials( int n )
{
    const float shared =
        m_cur[ParamIdE::SWARM] * SwarmCents * std::sqrt( 1.0f - SwarmOwnCents * SwarmOwnCents ) * m_globalWalk[2];
    int  count = 0;
    auto add = [this, shared, &count]( int note )
    {
        const float cents = 100.0f * static_cast<float>( note - 69 ) + centsOf( note ) + shared;
        const float f0 = static_cast<float>( ConcertA ) * std::exp2( cents / 1200.0f );
        for ( int h = 1; h <= MaskHarmonics && count < ChordMask::MaxPartials; ++h )
        {
            const float f = f0 * static_cast<float>( h );
            if ( f >= ChordMask::Top ) break;
            m_maskHz[static_cast<size_t>( count++ )] = f;
        }
    };
    for ( const auto &v : m_voices )
        if ( v.m_note >= 0 ) add( v.m_note );
    for ( const auto &b : m_bed )
        if ( b.m_note >= 0 ) add( b.m_note );
    for ( const auto &g : m_ground )
        if ( g.m_note >= 0 ) add( g.m_note );
    for ( const auto &f : m_figVoices )   // the figures' notes (Phase 7.5): their hall is theirs too
        if ( f.m_note >= 0 ) add( f.m_note );
    if ( m_dropLeft > 0.0 && m_dropNote >= 0 )
    {
        add( m_dropNote );
        m_dropLeft -= n;
    }
    m_farMask.setPartials( m_maskHz.data(), count );
    m_sendMask.setPartials( m_maskHz.data(), count );
}

/**
 * @brief The mix of a block (12./13.11.2026, Noctuary's chain). The near plane: the feedback loop's return, the blur,
 *        the ensemble, two delays in series (partly into the far plane), the long loop, a small reverb, the early
 *        reflections of a room. The far plane: its lows dry (Far Low Cut), the rest into the convolution room and,
 *        diffused and saturated a little by the air, into the hall, which turns, steps aside for the near plane band by
 *        band (Unmask), envelops, breathes, loses its middle's lows and narrows; the Haas band on the near plane. The
 *        sum goes round the feedback loop; then bass mono and width, the image, the floor under its own ceiling
 *        (FloorMatch: the ground and the sub by what the rest holds), the tonal balance, the patina, the master, a DC
 *        blocker, the soft clip and the ceiling. Leaves the output in m_fx[0] and m_fx[1].
 * @param[in] n  samples in the block
 */
void Engine::mixDown( int n )
{
    const float  fs = static_cast<float>( m_cfg.m_sampleRate );
    const float *gpu = m_gpuOut.data();
    float       *nl = m_fx[0].data(), *nr = m_fx[1].data(), *fl = m_fx[2].data(), *fr = m_fx[3].data();
    float       *wl = m_fx[4].data(), *wr = m_fx[5].data(), *dl = m_fx[6].data(), *dr = m_fx[7].data();
    float       *lowL = m_fx[8].data(), *lowR = m_fx[9].data(), *gl = m_fx[10].data(), *gr = m_fx[11].data();
    float       *bl = m_fx2[0].data(), *br = m_fx2[1].data(), *rl = m_fx2[2].data(), *rr = m_fx2[3].data();
    float       *ol = m_fx2[4].data(), *orr = m_fx2[5].data(), *fbl = m_fx2[6].data(), *fbr = m_fx2[7].data();
    float       *hallL = m_fx2[8].data(), *hallR = m_fx2[9].data();
    const auto   cur = [this]( ParamIdE id ) { return m_cur[id]; };
    // a level from the last block's to this one's, across the block (no zipper when it is modulated)
    auto ramp = [n]( float from, float to, int i )
    { return from + ( to - from ) * static_cast<float>( i + 1 ) / static_cast<float>( n ); };
    for ( int i = 0; i < n; ++i )
    {
        nl[i] = dl[i] = gpu[i];
        nr[i] = dr[i] = gpu[n + i];
        fl[i] = gpu[2 * n + i];
        fr[i] = gpu[3 * n + i];
        gl[i] = dl[i] + fl[i] + gpu[6 * n + i];   // all the grains, for the loop (the near voices' too)
        gr[i] = dr[i] + fr[i] + gpu[7 * n + i];
    }
    const float *clearL = gpu + 6 * n, *clearR = gpu + 7 * n;   // the near voices (Phase 7.3)
    // a visualiser is told what sounds (ScoreNotes.h): what a stage adds to the planes is what they are after it, less
    // what they were
    const bool   score = m_scoreOn.load( std::memory_order_relaxed );
    float *const planes[4] = { nl, nr, fl, fr };
    auto         keepPlanes = [this, &planes, n]
    {
        for ( int c = 0; c < 4; ++c ) std::copy_n( planes[c], n, m_scoreWas[c].data() );
    };
    auto joined = [this, &planes, n]( ScoreMeter &meter )
    {
        for ( int c = 0; c < 4; ++c ) meter.addChange( planes[c], m_scoreWas[c].data(), n );
    };
    if ( score )
    {
        for ( int c : { 0, 1, 2, 3, 6, 7 } ) m_scoreGrains.add( gpu + c * n, n );
        keepPlanes();
    }
    {   // four sounds of space (02.12.2026, Sky.h: Saturn's radio, the Perseus groan, a star's light, the plasma):
        // into the near and far planes, before the effects, as the grains are
        SkyParams sp;
        sp.m_saturn = cur( ParamIdE::SATURN );
        sp.m_saturnRate = cur( ParamIdE::SATURN_RATE );
        sp.m_saturnBand = cur( ParamIdE::SATURN_BAND );
        sp.m_saturnStorms = cur( ParamIdE::SATURN_STORMS );
        sp.m_perseus = cur( ParamIdE::PERSEUS );
        sp.m_perseusSwell = cur( ParamIdE::PERSEUS_SWELL );
        sp.m_perseusBend = cur( ParamIdE::PERSEUS_BEND );
        sp.m_kepler = cur( ParamIdE::KEPLER );
        sp.m_keplerTransit = cur( ParamIdE::KEPLER_TRANSIT );
        sp.m_keplerDepth = cur( ParamIdE::KEPLER_DEPTH );
        sp.m_keplerFlares = cur( ParamIdE::KEPLER_FLARES );
        sp.m_plasma = cur( ParamIdE::PLASMA );
        sp.m_plasmaWidth = cur( ParamIdE::PLASMA_WIDTH );
        sp.m_plasmaEvents = cur( ParamIdE::PLASMA_EVENTS );
        int                                 chord[ClusterBrain::Slots];
        const int                           count = conductorsSounding( chord );
        const std::function<double( int )> freq = [this]( int note ) { return frequencyOf( note ); };
        if ( layersAtOne( LAYER_SKY, LAYER_SKY + 1 ) )
            m_sky.render( sp, freq, chord, count, m_rootPc, SkyLevel, nl, nr, fl, fr, n );
        else
        {   // the layers' mixer (18.12.2026): the sky alone, then laid in on the line across the block; muted it still
            // runs, so it comes back where it would be
            float *sky[4] = { m_skyBuf[0].data(), m_skyBuf[1].data(), m_skyBuf[2].data(), m_skyBuf[3].data() };
            for ( float *b : sky ) std::fill_n( b, n, 0.0f );
            m_sky.render( sp, freq, chord, count, m_rootPc, SkyLevel, sky[0], sky[1], sky[2], sky[3], n );
            float *const dst[4] = { nl, nr, fl, fr };
            for ( int c = 0; c < 4; ++c )
                for ( int i = 0; i < n; ++i )
                    dst[c][i] += ramp( m_layerFrom[LAYER_SKY], m_layerGain[LAYER_SKY], i ) * sky[c][i];
        }
    }
    if ( score ) joined( m_scoreSky );

    // The feedback loop's return (Noctuary's): what the last block wrote into the ring comes back into the near plane,
    // before the blur, the ensemble, the delays and the reverbs -- "after the reverb back before the filter". Throttled
    // by the mix's own level, so it thickens a drone without taking it over; with Tape the read head wows and flutters.
    const float fbBus = cur( ParamIdE::FB_BUS ), fbTape = cur( ParamIdE::FB_TAPE );
    const bool  fbOn = fbBus > 0.0f;
    if ( fbOn )
    {
        if ( !m_fbWas )
        {   // back on: from silence, not from what it heard last time
            for ( auto &r : m_fbRing ) std::fill( r.begin(), r.end(), 0.0f );
            for ( auto &o : m_fbOs ) o.reset();
            for ( float &v : m_fbLp ) v = 0.0f;
            for ( float &v : m_fbHp ) v = 0.0f;
            m_fbEnv = 0.0f;
            m_fbReg = 1.0f;
        }
        const float regTarget = std::clamp( ( 0.1f - m_fbEnv ) / 0.1f, 0.0f, 1.0f );
        const float wow =
            fbTape > 0.0f
                ? ( 0.003f * m_tapeWow.update( static_cast<float>( n ) / fs, 0.3f, m_auxRng ) * 0.5f + 0.0015f ) *
                      fbTape * fs
                : 0.0f;
        const float *ringL = m_fbRing[0].data(), *ringR = m_fbRing[1].data();
        for ( int i = 0; i < n; ++i )
        {
            float l, r;
            if ( fbTape > 0.0f )
            {
                m_fbFlutter += 6.0 / static_cast<double>( fs );
                if ( m_fbFlutter >= 1.0 ) m_fbFlutter -= 1.0;
                const float delay = wow + 0.0003f * fbTape * fs *
                                              ( 0.5f + 0.5f * std::sin( TwoPi * static_cast<float>( m_fbFlutter ) ) );
                const int   di = static_cast<int>( delay );
                const float fr2 = delay - static_cast<float>( di );
                const int   i0 = ( m_fbW - n + i - di ) & m_fbMask, i1 = ( i0 - 1 ) & m_fbMask;
                l = ringL[i0] + fr2 * ( ringL[i1] - ringL[i0] );
                r = ringR[i0] + fr2 * ( ringR[i1] - ringR[i0] );
            }
            else
            {
                const int idx = ( m_fbW - n + i ) & m_fbMask;
                l = ringL[idx];
                r = ringR[idx];
            }
            const float reg = ramp( m_fbReg, regTarget, i );
            fbl[i] = l * reg;
            fbr[i] = r * reg;
            nl[i] += fbl[i] * fbBus;
            nr[i] += fbr[i] * fbBus;
        }
        m_fbReg = regTarget;
    }

    // The blur: the near plane through the Nebula before anything else hears it, so a grain's attack is wiped into
    // texture and one grain flows into the next.
    const float blurMix = cur( ParamIdE::BLUR );
    if ( blurMix > 0.0f || m_blurMix > 1.0e-4f )
    {
        m_blur.set( cur( ParamIdE::BLUR_SMEAR ) );
        m_blur.process( nl, nr, bl, br, n );
        for ( int i = 0; i < n; ++i )
        {
            const float m = ramp( m_blurMix, blurMix, i );
            nl[i] = nl[i] * ( 1.0f - m ) + bl[i] * m;
            nr[i] = nr[i] * ( 1.0f - m ) + br[i] * m;
        }
    }
    m_blurMix = blurMix;
    // the ensemble, then two delays in series: their echoes onto the near plane and partly into the far
    m_ensemble.set( cur( ParamIdE::ENS_MIX ), cur( ParamIdE::ENS_DEPTH ), cur( ParamIdE::ENS_RATE ) );
    m_ensemble.process( nl, nr, n );
    // Phase 7.3: the near voices join the near plane here, past the blur and the ensemble -- they stay clear; the
    // delays, the near reverb and the early reflections place them, and they are not sent into the hall (their far
    // share is)
    for ( int i = 0; i < n; ++i )
    {
        nl[i] += clearL[i];
        nr[i] += clearR[i];
    }
    m_echo.set( cur( ParamIdE::ECHO_TIME ), cur( ParamIdE::ECHO_TIME_R ), cur( ParamIdE::ECHO_FEEDBACK ),
                cur( ParamIdE::ECHO_CROSS ), cur( ParamIdE::ECHO_DAMP ), 0.0f );
    m_echo.setDuck( cur( ParamIdE::ECHO_DUCK ) );
    m_echo.process( nl, nr, wl, wr, n );
    {
        const float m1 = cur( ParamIdE::ECHO ), t1 = cur( ParamIdE::ECHO_TO_FAR );
        for ( int i = 0; i < n; ++i )
        {
            const float m = ramp( m_prevEcho[0], m1, i ), tf = ramp( m_prevEcho[1], t1, i );
            nl[i] += wl[i] * m;
            nr[i] += wr[i] * m;
            fl[i] += wl[i] * tf;
            fr[i] += wr[i] * tf;
        }
        m_prevEcho[0] = m1;
        m_prevEcho[1] = t1;
    }
    const float m2 = cur( ParamIdE::ECHO2 );
    if ( m2 > 0.0f || m_prevEcho[2] > 0.0f )
    {
        m_echo2.set( cur( ParamIdE::ECHO2_TIME ), cur( ParamIdE::ECHO2_TIME_R ), cur( ParamIdE::ECHO2_FEEDBACK ), 0.5f,
                     cur( ParamIdE::ECHO2_DAMP ), 0.0f );
        m_echo2.setDuck( cur( ParamIdE::ECHO_DUCK ) );
        m_echo2.process( nl, nr, wl, wr, n );
        const float t2 = cur( ParamIdE::ECHO2_TO_FAR );
        for ( int i = 0; i < n; ++i )
        {
            const float m = ramp( m_prevEcho[2], m2, i ), tf = ramp( m_prevEcho[3], t2, i );
            nl[i] += wl[i] * m;
            nr[i] += wr[i] * m;
            fl[i] += wl[i] * tf;
            fr[i] += wr[i] * tf;
        }
        m_prevEcho[3] = t2;
    }
    m_prevEcho[2] = m2;
    // the long loop (Noctuary's and Empyrean's, Rich's way): seconds of delay going round, onto the near plane and
    // partly into the far one
    const float ml = cur( ParamIdE::LOOP_MIX ), toFar = cur( ParamIdE::LOOP_TO_FAR );
    if ( ml > 0.0f || m_prevLoopMix > 0.0f )
    {
        m_loop.set( cur( ParamIdE::LOOP_TIME ), cur( ParamIdE::LOOP_FEEDBACK ), cur( ParamIdE::LOOP_TONE ), LoopDrive );
        m_loop.process( gl, gr, wl, wr, n );
        for ( int i = 0; i < n; ++i )
        {
            const float m = ramp( m_prevLoopMix, ml, i );
            nl[i] += m * wl[i];
            nr[i] += m * wr[i];
            fl[i] += m * toFar * wl[i];
            fr[i] += m * toFar * wr[i];
        }
    }
    m_prevLoopMix = ml;
    // the near plane's room: a small reverb, the early reflections from the dry grains
    m_nearRev.setSpace( 0.3f, 20000.0f, 80.0f );
    m_nearRev.set( 0.6f, cur( ParamIdE::NEAR_DECAY ), 0.5f, 5.0f, false, cur( ParamIdE::NEAR_MIX ) );
    m_nearRev.process( nl, nr, n );
    m_early.setRoom( 14.0f, 0.4f, 1.0f );
    m_early.setSource( 0.0f, 0.3f + 0.6f * cur( ParamIdE::DISTANCE ) );
    m_early.setLevel( cur( ParamIdE::EARLY ) );
    for ( int i = 0; i < n; ++i )
    {   // the early reflections hear the near voices too (in the blur's buffers, free by now)
        bl[i] = dl[i] + clearL[i];
        br[i] = dr[i] + clearR[i];
    }
    m_early.process( bl, br, nl, nr, n );

    // The far plane's lows stand dry beside the hall (Empyrean's Far Low Cut, 11.11.2026): a hall of many seconds
    // makes mud of the bass, and a grain's fundamental loses nothing by standing dry. Taken after the echoes and the
    // loop went into the plane, so their lows stand dry too.
    const float fc = cur( ParamIdE::FAR_LOWCUT );
    if ( fc > 21.0f )
    {
        m_farLp[0].setQ( fc, SqrtHalf, fs );
        m_farLp[1].copyCoefficients( m_farLp[0] );
        for ( int i = 0; i < n; ++i )
        {
            lowL[i] = m_farLp[0].lp( fl[i] );
            lowR[i] = m_farLp[1].lp( fr[i] );
            fl[i] -= lowL[i];
            fr[i] -= lowR[i];
        }
    }
    else
    {
        std::fill_n( lowL, n, 0.0f );
        std::fill_n( lowR, n, 0.0f );
    }

    // The chord mask (Phase 7.2): the far plane held to the partials of the notes sounding -- the room, the hall and the
    // far grains' dry share hear it. Its frame is a pre-delay there, taken off the room's and the hall's own. The
    // plane's lows beside it stay undelayed: late, they would comb against the same grains' near share.
    maskPartials( n );
    const float maskAmount = cur( ParamIdE::CHORD_MASK );
    const float maskMs = 1000.0f * static_cast<float>( ChordMask::N ) / fs;
    m_farMask.set( maskAmount );
    m_farMask.process( fl, fr, n );

    // The room (Noctuary's convolution on his impulses): it hears the far plane through a pre-delay and answers ahead
    // of the hall, partly into it -- the horizon sounds like the same place going on, not a second, foreign one. It
    // runs on for one impulse after its level reached zero, so the tail can finish.
    const float roomLevel = cur( ParamIdE::ROOM );
    const bool  roomOn = roomLevel > 0.0005f || m_roomLevelCur > 0.0005f || m_roomTailLeft > 0;
    if ( roomOn )
    {
        const int pre = std::max( 0, static_cast<int>( cur( ParamIdE::ROOM_PREDELAY ) * 0.001f * fs ) -
                                         m_room.latency() - ChordMask::N );
        for ( int i = 0; i < n; ++i )
        {
            m_roomDelay[0][static_cast<size_t>( m_roomDelayW )] = fl[i];
            m_roomDelay[1][static_cast<size_t>( m_roomDelayW )] = fr[i];
            const int rd = ( m_roomDelayW - pre ) & m_roomDelayMask;
            rl[i] = m_roomDelay[0][static_cast<size_t>( rd )];
            rr[i] = m_roomDelay[1][static_cast<size_t>( rd )];
            m_roomDelayW = ( m_roomDelayW + 1 ) & m_roomDelayMask;
        }
        m_roomTailLeft = roomLevel > 0.0005f ? m_room.tailSamples() : std::max( 0L, m_roomTailLeft - n );
        m_room.process( rl, rr, ol, orr, n );
        const float lpc = 1.0f - std::exp( -TwoPi * cur( ParamIdE::ROOM_TONE ) / fs );
        const float hpc = 1.0f - std::exp( -TwoPi * ( 80.0f / 1.5538f ) / fs );   // its low end out, 12 dB an octave
        const float levelC = 1.0f - std::exp( -1.0f / ( 0.05f * fs ) );
        const float toFarRoom = cur( ParamIdE::ROOM_TO_FAR );
        constexpr float RoomGain = 0.35f;   // Noctuary's: an energy-normalised impulse against the FDN's level
        for ( int i = 0; i < n; ++i )
        {
            m_roomLevelCur += ( roomLevel - m_roomLevelCur ) * levelC;
            m_roomLp[0] += lpc * ( ol[i] - m_roomLp[0] );
            m_roomLp[1] += lpc * ( orr[i] - m_roomLp[1] );
            float tL = m_roomLp[0], tR = m_roomLp[1];
            m_roomHp[0] += hpc * ( tL - m_roomHp[0] );
            const float aL = tL - m_roomHp[0];
            m_roomHp[1] += hpc * ( tR - m_roomHp[1] );
            const float aR = tR - m_roomHp[1];
            m_roomHp[2] += hpc * ( aL - m_roomHp[2] );
            tL = aL - m_roomHp[2];
            m_roomHp[3] += hpc * ( aR - m_roomHp[3] );
            tR = aR - m_roomHp[3];
            ol[i] = tL * m_roomLevelCur * RoomGain;
            orr[i] = tR * m_roomLevelCur * RoomGain;
            fl[i] += ol[i] * toFarRoom;
            fr[i] += orr[i] * toFarRoom;
        }
    }
    else
    {
        m_roomLp[0] = m_roomLp[1] = 0.0f;
        std::fill_n( ol, n, 0.0f );
        std::fill_n( orr, n, 0.0f );
    }

    // the hall's send: the far plane and some of the near grains; the swell of the diffusion; the air
    // (Phase 7.2: the near grains' share masked as the far plane is, in the blur's buffers, free by now)
    const float send = cur( ParamIdE::HALL_SEND ), diffuse = cur( ParamIdE::DIFFUSE );
    for ( int i = 0; i < n; ++i )
    {
        bl[i] = send * dl[i];
        br[i] = send * dr[i];
    }
    m_sendMask.set( maskAmount );
    m_sendMask.process( bl, br, n );
    for ( int i = 0; i < n; ++i )
    {
        hallL[i] = fl[i] + bl[i];
        hallR[i] = fr[i] + br[i];
    }
    m_diffuser.set( diffuse );
    m_diffuser.process( hallL, hallR, n );
    {   // Air saturates (Noctuary's): a dense cluster fired into a hall comes back thickened. A gentle asymmetric
        // shaper -- a touch of second harmonic reads as warmth -- on Diffusion, at four times the rate.
        const float amt = 0.35f * diffuse;
        if ( amt > 0.001f )
        {
            if ( !m_airOn )
                for ( auto &o : m_airOs ) o.reset();
            m_airOn = true;
            const float pre = 1.0f + 2.2f * amt, post = 1.0f / ( 1.0f + 0.55f * amt );
            auto        air = [pre, post]( float x )
            {
                const float a = x * pre, t = std::tanh( a );
                return ( t + 0.06f * a * a * ( a > 0.0f ? 1.0f : -1.0f ) * ( 1.0f - std::fabs( t ) ) ) * post;
            };
            for ( int i = 0; i < n; ++i )
            {
                hallL[i] = m_airOs[0].process( hallL[i], air );
                hallR[i] = m_airOs[1].process( hallR[i], air );
            }
        }
        else
            m_airOn = false;
    }
    m_hall.setMode( std::clamp( static_cast<int>( cur( ParamIdE::HALL_MODE ) + 0.5f ), 0, NumHallModes - 1 ) );
    m_hall.setSpace( 0.4f, cur( ParamIdE::HALL_TAIL_CUT ), 60.0f );
    m_hall.set( cur( ParamIdE::HALL_SIZE ), cur( ParamIdE::HALL_DECAY ), cur( ParamIdE::HALL_DAMP ),
                std::max( 0.0f, cur( ParamIdE::HALL_PREDELAY ) - maskMs ), false, 1.0f );
    m_hall.process( hallL, hallR, n );
    const float rotate = cur( ParamIdE::FAR_ROTATE );
    const float rot = m_rotDrift.update( static_cast<float>( n ) / fs, 0.05f, m_auxRng );
    if ( rotate > 0.0f )
    {   // the background slowly turns: left and right rotate into each other
        const float a = rot * rotate * 0.6f, c = std::cos( a ), sn = std::sin( a );
        for ( int i = 0; i < n; ++i )
        {
            const float l = hallL[i], r = hallR[i];
            hallL[i] = l * c - r * sn;
            hallR[i] = l * sn + r * c;
        }
    }
    // the hall steps aside for the near plane band by band, and the room likewise (the near plane is the side chain)
    m_unmask.set( cur( ParamIdE::UNMASK ), 0.3f, 0.5f );
    m_unmask.process( nl, nr, hallL, hallR, n );
    if ( roomOn )
    {
        m_roomUnmask.set( cur( ParamIdE::UNMASK ), 0.3f, 0.5f );
        m_roomUnmask.process( nl, nr, ol, orr, n );
    }
    // Envelopment (Bradley and Soulodre): the sense of being inside the room lives in late lateral energy under
    // 500 Hz -- the hall's side lifted there by a bell (no phase turn at its centre), up to six decibels.
    const float envelop = cur( ParamIdE::ENVELOP );
    if ( envelop > 0.0f )
    {
        const float lo = EnvelopLow, ratio = 500.0f / lo;
        m_envBell.setQ( std::sqrt( lo * 500.0f ), std::sqrt( ratio ) / std::max( ratio - 1.0f, 0.05f ), fs );
        for ( int i = 0; i < n; ++i )
        {
            const float mid = 0.5f * ( hallL[i] + hallR[i] );
            float       side = 0.5f * ( hallL[i] - hallR[i] ), lp, bp, hp;
            m_envBell.tick( side, lp, bp, hp );
            side += envelop * m_envBell.m_k * bp;
            hallL[i] = mid + side;
            hallR[i] = mid - side;
        }
    }
    // Comodulation: the whole hall breathes to one random envelope, so the ear hears the near plane through it.
    const float comod = cur( ParamIdE::FAR_COMOD );
    if ( comod > 0.0f )
    {
        const float dt = 1.0f / fs;
        for ( int i = 0; i < n; ++i )
        {
            const float m = m_comodDrift.update( dt, 9.0f, m_auxRng );
            const float g = 1.0f - comod * 0.5f * ( 1.0f + m );
            hallL[i] *= g;
            hallR[i] *= g;
        }
    }
    // Mid Low Cut: the hall's middle under the knob belongs to the near plane and the floor; its sides pass.
    const float midLow = cur( ParamIdE::FAR_MID_LOWCUT );
    if ( midLow > 21.0f )
    {
        m_farMidHp[0].setQ( std::clamp( midLow, 20.0f, 1000.0f ), SqrtHalf, fs );
        for ( int i = 0; i < n; ++i )
        {
            const float mid = 0.5f * ( hallL[i] + hallR[i] ), side = 0.5f * ( hallL[i] - hallR[i] );
            float       lp, bp, hp;
            m_farMidHp[0].tick( mid, lp, bp, hp );
            hallL[i] = hp + side;
            hallR[i] = hp - side;
        }
    }
    // the Haas band on the near plane only (the hall has its own width), after the unmask measured it
    m_haas.set( cur( ParamIdE::HAAS ), cur( ParamIdE::HAAS_TIME ) );
    m_haas.process( nl, nr, n );
    // together: the near plane, the hall at the far plane's width, the far grains' dry share, their lows, the room
    const float fw = cur( ParamIdE::FAR_WIDTH );
    for ( int i = 0; i < n; ++i )
    {
        float hL = hallL[i], hR = hallR[i];
        if ( fw != 1.0f )
        {
            const float mid = 0.5f * ( hL + hR ), side = 0.5f * ( hL - hR ) * fw;
            hL = mid + side;
            hR = mid - side;
        }
        nl[i] += hL + FarDry * fl[i] + lowL[i] + ol[i];
        nr[i] += hR + FarDry * fr[i] + lowR[i] + orr[i];
    }

    // The feedback loop, its way out: the mix into the ring, low-passed at Tone, its DC blocked, driven into a soft
    // saturation at four times the rate (in a loop an alias comes round again on every pass); Tape adds an even term
    // and a noise floor that rises with the level.
    if ( fbOn )
    {
        const float lpc = 1.0f - std::exp( -TwoPi * cur( ParamIdE::FB_TONE ) / fs );
        const float envC = 1.0f - std::exp( -1.0f / ( 0.05f * fs ) );
        const float drive = 1.0f + 9.0f * cur( ParamIdE::FB_DRIVE ), comp = 1.0f / std::sqrt( drive );
        const float hpc = 1.0f - TwoPi * 10.0f / fs;
        const float asym = fbTape > 0.0f ? 0.2f * fbTape : 0.0f;
        auto        sat = []( float x )
        {
            x = std::clamp( x, -3.0f, 3.0f );
            const float x2 = x * x;
            return x * ( 27.0f + x2 ) / ( 27.0f + 9.0f * x2 );
        };
        auto curve = [&]( float v ) { return sat( ( v + asym * v * v ) * drive ) * comp; };
        for ( int i = 0; i < n; ++i )
        {
            m_fbLp[0] += lpc * ( nl[i] - m_fbLp[0] );
            m_fbLp[1] += lpc * ( nr[i] - m_fbLp[1] );
            const float xl = m_fbLp[0] - m_fbHp[0] + hpc * m_fbHp[2];
            m_fbHp[0] = m_fbLp[0];
            m_fbHp[2] = xl;
            const float xr = m_fbLp[1] - m_fbHp[1] + hpc * m_fbHp[3];
            m_fbHp[1] = m_fbLp[1];
            m_fbHp[3] = xr;
            m_fbEnv += envC * ( 0.5f * ( std::fabs( nl[i] ) + std::fabs( nr[i] ) ) - m_fbEnv );
            const int idx = ( m_fbW + i ) & m_fbMask;
            m_fbRing[0][static_cast<size_t>( idx )] = m_fbOs[0].process( xl, curve );
            m_fbRing[1][static_cast<size_t>( idx )] = m_fbOs[1].process( xr, curve );
            if ( fbTape > 0.0f )
            {
                const float noise = 0.02f * fbTape * m_fbEnv;
                m_fbRing[0][static_cast<size_t>( idx )] += noise * m_auxRng.bipolar();
                m_fbRing[1][static_cast<size_t>( idx )] += noise * m_auxRng.bipolar();
            }
        }
        m_fbW = ( m_fbW + n ) & m_fbMask;
    }
    m_fbWas = fbOn;

    // the master: bass mono and width, the image
    m_midSide.set( cur( ParamIdE::BASS_MONO ), SideAirDb, cur( ParamIdE::STEREO_WIDTH ) );
    m_midSide.process( nl, nr, n );
    m_image.set( cur( ParamIdE::IMAGE ) );
    m_image.process( nl, nr, n );
    {   // The highs tamed (13.11.2026): presence and air measured on the mix (their share of its power), and as far
        // as they stand over Robert Rich's two first-order high shelves, at 2 and 6 kHz, take the excess away.
        // Feed-forward: it measures before it cuts. (BalanceMatch moves a band by 4 dB at most; Cloud Bowl's air stood
        // 7 dB over his range.) Phase 7.1 (18.11.2026): a dynamic shelf -- aims at his calm medians + 1 dB, up to 10 dB,
        // the follower quick to rise and slow to fall, the cut quick to deepen and slow to give back.
        const float tame = cur( ParamIdE::TAME );
        // both ears' power: the air of a wide mix stands largely in its side (Cloud Bowl's quiet stretch: -27 dB of the
        // whole on both channels, -34 in their middle), and a measure of the middle alone let it through
        m_tameSplit[0].setQ( 1425.0f, SqrtHalf, fs );
        m_tameSplit[1].copyCoefficients( m_tameSplit[0] );
        m_tameSplit[2].setQ( 5700.0f, SqrtHalf, fs );
        m_tameSplit[3].copyCoefficients( m_tameSplit[2] );
        double all = 0.0, over1 = 0.0, over2 = 0.0;
        for ( int i = 0; i < n; ++i )
        {
            float lp, bp, h1l, h1r, h2l, h2r;
            m_tameSplit[0].tick( nl[i], lp, bp, h1l );
            m_tameSplit[1].tick( nr[i], lp, bp, h1r );
            m_tameSplit[2].tick( nl[i], lp, bp, h2l );
            m_tameSplit[3].tick( nr[i], lp, bp, h2r );
            all += static_cast<double>( nl[i] ) * nl[i] + static_cast<double>( nr[i] ) * nr[i];
            over1 += static_cast<double>( h1l ) * h1l + static_cast<double>( h1r ) * h1r;
            over2 += static_cast<double>( h2l ) * h2l + static_cast<double>( h2r ) * h2r;
        }
        // Phase 7.1: the follower rises in a second and a half and falls in eight (it was six seconds both ways), so
        // a bright swell is caught while it lasts and a quiet stretch does not reopen the shelves at once
        const double rise = 1.0 - std::exp( -static_cast<double>( n ) / ( TameRise * fs ) );
        const double fall = 1.0 - std::exp( -static_cast<double>( n ) / ( TameFall * fs ) );
        const double got[3] = { all / n, over1 / n, over2 / n };
        for ( int k = 0; k < 3; ++k )
            m_tamePow[k] += ( got[k] > m_tamePow[k] ? rise : fall ) * ( got[k] - m_tamePow[k] );
        float cut[2] = { 0.0f, 0.0f };
        if ( tame > 0.0f && m_tamePow[0] > 1e-12 )
        {
            const float pres = static_cast<float>(
                10.0 * std::log10( std::max( m_tamePow[1] - m_tamePow[2], 1e-30 ) / m_tamePow[0] ) );
            const float air = static_cast<float>( 10.0 * std::log10( std::max( m_tamePow[2], 1e-30 ) / m_tamePow[0] ) );
            cut[0] = std::clamp( std::min( 0.0f, TamePresAim - pres ) * tame, -TameMaxDb, 0.0f );
            // the presence shelf takes the air down with it: the air's own shelf takes what is left over its aim -- and
            // gives back what the presence shelf took, as far as the air stays under its aim (Phase 7.1: cut only, the
            // set's air fell to -53.7 dB, 14 under Rich's calm median, the presence cut a high shelf from 2 kHz up)
            cut[1] = std::clamp( ( TameAirAim - ( air + m_tameCut[0] ) ) * tame, -TameMaxDb, -m_tameCut[0] );
        }
        const float        second = static_cast<float>( n ) / fs;   // deeper at 4 dB a second, back at 1
        static const float Corner[2] = { 2000.0f, 6000.0f };
        for ( int s = 0; s < 2; ++s )
        {
            const float from = m_tameCut[s];
            m_tameCut[s] += std::clamp( cut[s] - m_tameCut[s], -TameDown * second, TameBack * second );
            if ( std::fabs( from ) < 0.01f && std::fabs( m_tameCut[s] ) < 0.01f )
            {   // off: the shelf's state follows, so it comes in without a step
                const float c = 1.0f - std::exp( -TwoPi * Corner[s] / fs );
                for ( int i = 0; i < n; ++i )
                {
                    m_shelfLp[s][0] += c * ( nl[i] - m_shelfLp[s][0] );
                    m_shelfLp[s][1] += c * ( nr[i] - m_shelfLp[s][1] );
                }
                continue;
            }
            const float c = 1.0f - std::exp( -TwoPi * Corner[s] / fs );
            const float g0 = dbToGain( from ) - 1.0f, g1 = dbToGain( m_tameCut[s] ) - 1.0f;
            for ( int i = 0; i < n; ++i )
            {
                const float k = g0 + ( g1 - g0 ) * static_cast<float>( i + 1 ) / static_cast<float>( n );
                m_shelfLp[s][0] += c * ( nl[i] - m_shelfLp[s][0] );
                m_shelfLp[s][1] += c * ( nr[i] - m_shelfLp[s][1] );
                nl[i] += k * ( nl[i] - m_shelfLp[s][0] );
                nr[i] += k * ( nr[i] - m_shelfLp[s][1] );
            }
        }
    }
    // The floor: the ground and the sub at their own levels, and by Floor as FloorMatch sets them from the rest.
    {
        float *gL = m_floorBuf[0].data(), *gR = m_floorBuf[1].data(), *sL = m_floorBuf[2].data(),
              *sR = m_floorBuf[3].data(), *oL = m_floorBuf[4].data(), *oR = m_floorBuf[5].data();
        // The ground's leveler: its grains differ by the place they read (a strike, a decay two octaves down), and
        // FloorMatch, which follows over seconds, would carry a quiet stretch's lift into the next loud grain (Cloud
        // Bowl rose 12 dB for seconds at a time). Down within 30 ms, up over six seconds (1.5 until Phase 7.1: it
        // lifted a decaying grain by 20 dB in ten seconds, and the next full one came in that loud), to GroundRms
        // times the envelope.
        {
            // and its low pass (24 dB an octave at 1.6 times its fundamental): a struck bowl two octaves down keeps
            // its upper partials, and they filled the low mids instead of the bass (Cloud Bowl: low mids over the
            // references' range, bass under it). Phase 7.1 (18.11.2026): a bare sine is a bass no ear finds on a
            // small speaker, so the harmonics two to four come back beside it, in their own band (1.6-4.5 f0, the
            // fifth harmonic -- a major third, wrong over a minor chord -- notched out) and their own leveler: at the
            // fundamental's gain, but never over -3 dB of it. A ground of units that hold little fundamental (Choir
            // Psalm's voices) was all harmonics with one low pass at 4.5 f0 -- low middle, no bass, and FloorMatch,
            // which can only fill the bass band with it, kept it silent. The harmonics go through oL and oR, which
            // FloorMatch writes only afterwards.
            if ( m_groundNote >= 0 )
            {
                const float f0 = static_cast<float>( frequencyOf( m_groundNote ) );
                const float want = GroundCorner * f0;
                m_groundLpHz = m_groundLpHz <= 0.0f ? want : m_groundLpHz + 0.05f * ( want - m_groundLpHz );
                m_groundLp[0].setQ( m_groundLpHz, 0.5412f, fs );
                m_groundLp[2].setQ( m_groundLpHz, 1.3066f, fs );
                m_groundLp[1].copyCoefficients( m_groundLp[0] );
                m_groundLp[3].copyCoefficients( m_groundLp[2] );
                const float top = m_groundLpHz * ( GroundHarmTop / GroundCorner );
                m_groundHarm[0].setQ( m_groundLpHz, 0.5412f, fs );   // high passes at the fundamental's corner
                m_groundHarm[1].setQ( m_groundLpHz, 1.3066f, fs );
                m_groundHarm[2].setQ( top, 0.5412f, fs );   // low passes at the top
                m_groundHarm[3].setQ( top, 1.3066f, fs );
                for ( int s = 0; s < 4; ++s ) m_groundHarm[4 + s].copyCoefficients( m_groundHarm[s] );
                m_groundNotch[0].setQ( m_groundLpHz * ( GroundNotch / GroundCorner ), GroundNotchQ, fs );
                m_groundNotch[1].copyCoefficients( m_groundNotch[0] );
            }
            double pw = 0.0, ph = 0.0;
            for ( int i = 0; i < n; ++i )
            {
                const float xl = gpu[4 * n + i], xr = gpu[5 * n + i];
                gL[i] = m_groundLp[2].lp( m_groundLp[0].lp( xl ) );
                gR[i] = m_groundLp[3].lp( m_groundLp[1].lp( xr ) );
                float lp, bp, h1, h2;
                m_groundHarm[0].tick( xl, lp, bp, h1 );
                m_groundHarm[1].tick( h1, lp, bp, h2 );
                m_groundNotch[0].tick( m_groundHarm[3].lp( m_groundHarm[2].lp( h2 ) ), lp, bp, h1 );
                oL[i] = lp + h1;
                m_groundHarm[4].tick( xr, lp, bp, h1 );
                m_groundHarm[5].tick( h1, lp, bp, h2 );
                m_groundNotch[1].tick( m_groundHarm[7].lp( m_groundHarm[6].lp( h2 ) ), lp, bp, h1 );
                oR[i] = lp + h1;
                ph += 0.5 * ( static_cast<double>( oL[i] ) * oL[i] + static_cast<double>( oR[i] ) * oR[i] );
            }
            // the fundamental's leveler reads its bass band (56-141 Hz, FloorMatch's meter), not its power: a ground
            // of hollow units read as little bass, FloorMatch raised it over seconds, and the next unit with a full
            // fundamental came in that much too loud (Scan Bow, Breathing Night: the bass 10-14 dB over its half
            // minute at a chord change). The leveler's 30 ms catch it now, before FloorMatch sees anything change.
            for ( int i = 0; i < n; ++i )
            {
                const float meterL = m_groundMeter[0].run( gL[i] ), meterR = m_groundMeter[1].run( gR[i] );
                pw += 0.5 * ( static_cast<double>( meterL ) * meterL + static_cast<double>( meterR ) * meterR );
            }
            const float  pf[2] = { static_cast<float>( pw / n ), static_cast<float>( ph / n ) };
            float *const pows[2] = { &m_groundPow, &m_groundHarmPow };
            for ( int w = 0; w < 2; ++w )
            {
                const float tau = pf[w] > *pows[w] ? 0.03f : GroundLevelerFall;
                *pows[w] += ( 1.0f - std::exp( -static_cast<float>( n ) / ( tau * fs ) ) ) * ( pf[w] - *pows[w] );
            }
            float env = 0.0f;
            for ( const auto &gv : m_ground )
                if ( gv.m_note >= 0 ) env = std::max( env, gv.m_env );
            const float aim = GroundRms * std::sqrt( env );
            // a pure tone at 65-123 Hz reads about half its power in the meter: aimed at that, so the level stays
            const float g1 = m_groundPow > 1e-12f
                                 ? std::min( GroundMaxGain, GroundBassRead * aim / std::sqrt( m_groundPow ) )
                                 : 0.0f;
            const float hg = m_groundHarmPow > 1e-12f
                                 ? std::min( g1, std::sqrt( GroundHarmMax ) * aim / std::sqrt( m_groundHarmPow ) )
                                 : 0.0f;
            const float a = m_groundGain, da = ( g1 - a ) / static_cast<float>( n );
            const float b = m_groundHarmGain, db = ( hg - b ) / static_cast<float>( n );
            m_groundGain = g1;
            m_groundHarmGain = hg;
            const float amp0[3] = { m_spreadAmp[0], m_spreadAmp[1], m_spreadAmp[2] };
            if ( !stepSpread( n ) )
                for ( int i = 0; i < n; ++i )
                {
                    const float k = a + da * static_cast<float>( i + 1 ), kh = b + db * static_cast<float>( i + 1 );
                    gL[i] = k * gL[i] + kh * oL[i];
                    gR[i] = k * gR[i] + kh * oR[i];
                }
            else
            {
                // Spread (PLAN_MOTION M15): the ground's fundamental keeps its share of the power, the fifth and the
                // octave take theirs as sines (a quadrature pair as the sub's). The fundamental's RMS is what its
                // leveler made of it: the meter reads GroundBassRead of a pure tone's amplitude.
                // (ramped across the block from where the last one left it, 27.11.2026: set once a block, every
                // change of the ground's level was a step in two sines -- a tick at every block's edge)
                const float  peak = Sqrt2 * std::sqrt( std::max( m_groundPow, 0.0f ) ) / GroundBassRead;
                const float  peak0 = m_spreadPeak;
                m_spreadPeak = peak;
                const double inc5 = m_spreadHz[0] / fs, inc8 = m_spreadHz[1] / fs, turn = TwoPiD;
                const float  nf = static_cast<float>( n );
                for ( int i = 0; i < n; ++i )
                {
                    const float u = static_cast<float>( i + 1 ) / nf;
                    const float k = a + da * static_cast<float>( i + 1 ), kh = b + db * static_cast<float>( i + 1 );
                    const float ar = amp0[0] + u * ( m_spreadAmp[0] - amp0[0] );
                    const float a5 = amp0[1] + u * ( m_spreadAmp[1] - amp0[1] );
                    const float a8 = amp0[2] + u * ( m_spreadAmp[2] - amp0[2] );
                    m_spreadPhase[0] += inc5;
                    if ( m_spreadPhase[0] >= 1.0 ) m_spreadPhase[0] -= 1.0;
                    m_spreadPhase[1] += inc8;
                    if ( m_spreadPhase[1] >= 1.0 ) m_spreadPhase[1] -= 1.0;
                    const double p5 = m_spreadPhase[0], p8 = m_spreadPhase[1];
                    const double q5 = p5 >= SubQuadrature ? p5 - SubQuadrature : p5 - SubQuadrature + 1.0;
                    const double q8 = p8 >= SubQuadrature ? p8 - SubQuadrature : p8 - SubQuadrature + 1.0;
                    const float  sl = a5 * static_cast<float>( std::sin( turn * p5 ) ) +
                                     a8 * static_cast<float>( std::sin( turn * p8 ) );
                    const float sr = a5 * static_cast<float>( std::sin( turn * q5 ) ) +
                                     a8 * static_cast<float>( std::sin( turn * q8 ) );
                    const float pk = peak0 + u * ( peak - peak0 );
                    gL[i] = k * ( ar * gL[i] + pk * sl ) + kh * oL[i];
                    gR[i] = k * ( ar * gR[i] + pk * sr ) + kh * oR[i];
                }
            }
        }
        renderSub( n );
        const float floor = cur( ParamIdE::FLOOR ), keep = 1.0f - floor;
        const float ground = cur( ParamIdE::GROUND ), sub = cur( ParamIdE::SUB );
        // while the mixer holds anything but the floor down, the match holds the floor's levels: it sets them by what
        // the rest holds, and would take the floor away with it (18.12.2026)
        m_floorMatch.setHold( !layersAtOne( 0, LAYER_FLOOR ) || !layersAtOne( LAYER_SKY, LAYER_SKY + 1 ) );
        m_floorMatch.setTones( m_groundNote >= 0 ? frequencyOf( m_groundNote ) : 0.0, m_subHz );
        if ( floor > 0.0f )
            m_floorMatch.process( nl, nr, gL, gR, sL, sR, oL, oR, n );
        else
        {
            std::fill_n( oL, n, 0.0f );
            std::fill_n( oR, n, 0.0f );
        }
        // The floor's own ceiling (Noctuary's): a sub's peaks swing, and summed straight into the master it was the
        // sub that drove the clipper. Instant to hold a peak, 5 ms to act, half a second to let go. Against the
        // master as set, not as the matrix moves it (Phase 7.3: with the form's swell of +3 .. +6 dB the ceiling sank
        // as much at every crest, and the floor lost 1-4 dB of sub just where the music swelled)
        const float ceiling =
            dbToGain( cur( ParamIdE::SUB_CEILING ) ) / std::max( dbToGain( m_base[ParamIdE::MASTER] ), 1.0e-3f );
        const float hold = std::exp( -1.0f / ( 0.5f * fs ) );
        const float att = 1.0f - std::exp( -1.0f / ( 0.005f * fs ) ), rel = 1.0f - std::exp( -1.0f / ( 0.5f * fs ) );
        const bool  floorAtOne = layersAtOne( LAYER_FLOOR, LAYER_FLOOR + 1 );
        if ( score ) keepPlanes();
        for ( int i = 0; i < n; ++i )
        {   // the floor whole, in place
            oL[i] = keep * ( ground * gL[i] + sub * sL[i] ) + floor * oL[i];
            oR[i] = keep * ( ground * gR[i] + sub * sR[i] ) + floor * oR[i];
        }
        // the bass that rests, and swells with the piece (31.12.2026)
        m_bassRest.process( m_brain.bassPresence(), dbToGain( m_brain.bassSwellDb() ), oL, oR, n, m_cfg.m_sampleRate );
        for ( int i = 0; i < n; ++i )
        {
            const float l = oL[i], r = oR[i];
            const float peak = std::max( std::fabs( l ), std::fabs( r ) );
            m_floorPeak = peak > m_floorPeak ? peak : m_floorPeak * hold;
            const float target = m_floorPeak > ceiling ? ceiling / m_floorPeak : 1.0f;
            m_floorLim += ( target < m_floorLim ? att : rel ) * ( target - m_floorLim );
            if ( floorAtOne )
            {
                nl[i] += l * m_floorLim;
                nr[i] += r * m_floorLim;
            }
            else
            {   // the layers' mixer (18.12.2026): past the floor's ceiling, so its peak holds what it would
                const float gm = ramp( m_layerFrom[LAYER_FLOOR], m_layerGain[LAYER_FLOOR], i );
                nl[i] += l * m_floorLim * gm;
                nr[i] += r * m_floorLim * gm;
            }
        }
        if ( score ) joined( m_scoreFloor );
    }
    // the tonal balance, on everything with the floor in it
    m_balance.set( cur( ParamIdE::BALANCE ) );
    leanBalance( m_balance, BalanceLo, BalanceHi, m_brain.bassPresence(), m_brain.bassSwellDb() );
    m_balance.process( nl, nr, n );
    {   // the mids taken down after the balance (29.11.2026): -3.0 dB at 775 Hz times Balance
        const float dip = -3.0f * std::clamp( cur( ParamIdE::BALANCE ), 0.0f, 1.0f );
        if ( dip != m_midDipDb )
        {
            static const ToneBand Dip[1] = { { ToneBandE::BELL, 775.0f, 1.1f } };
            if ( m_midDipDb > 0.0f ) m_midDip.prepare( m_cfg.m_sampleRate, Dip, 1 );
            m_midDipDb = dip;
            m_midDip.setGains( &m_midDipDb );
        }
    }
    m_midDip.process( m_midDipState, nl, nr, n );
    // the piece's own light and width (31.12.2026)
    m_pieceTone.process( dbToGain( m_brain.toneDb() ), dbToGain( m_brain.wideDb() ), nl, nr, n, m_cfg.m_sampleRate );
    // The patina (Noctuary's): the master's age -- tape wow, lost highs, a noise floor -- with a DC blocker ahead of
    // its own clipper, only while it is on.
    m_patina.set( cur( ParamIdE::PATINA ), cur( ParamIdE::PATINA_WOW ), cur( ParamIdE::PATINA_HISS ),
                  cur( ParamIdE::PATINA_AGE ) );
    const float dcPole = 1.0f - TwoPi * 5.0f / fs;
    if ( m_patina.active() )
    {
        for ( int i = 0; i < n; ++i )
        {
            const float l = nl[i], r = nr[i];
            m_patinaDc[2] = l - m_patinaDc[0] + dcPole * m_patinaDc[2];
            m_patinaDc[3] = r - m_patinaDc[1] + dcPole * m_patinaDc[3];
            m_patinaDc[0] = l;
            m_patinaDc[1] = r;
            nl[i] = m_patinaDc[2];
            nr[i] = m_patinaDc[3];
        }
        m_patina.process( nl, nr, n );
    }
    const float target = dbToGain( cur( ParamIdE::MASTER ) );
    const float step = ( target - m_master ) / static_cast<float>( n );
    for ( int i = 0; i < n; ++i )
    {
        m_master += step;
        nl[i] *= m_master;
        nr[i] *= m_master;
    }
    // a DC blocker (5 Hz) before the ceiling: whatever offset the grains and the hall still make
    for ( int i = 0; i < n; ++i )
    {
        const float l = nl[i], r = nr[i];
        m_dc[2] = l - m_dc[0] + dcPole * m_dc[2];
        m_dc[3] = r - m_dc[1] + dcPole * m_dc[3];
        m_dc[0] = l;
        m_dc[1] = r;
        nl[i] = m_dc[2];
        nr[i] = m_dc[3];
    }
    // Subsonic (29.11.2026): 24 dB/oct under 25 Hz, where a mastering engineer cuts -- nothing to hear down there,
    // but headroom taken, the limiter driven and speaker cones moved for nothing.
    for ( int s = 0; s < n; ++s )
    {
        float lp, bp, hp;
        m_subHpL[0].tick( nl[s], lp, bp, hp );
        m_subHpL[1].tick( hp, lp, bp, nl[s] );
        m_subHpR[0].tick( nr[s], lp, bp, hp );
        m_subHpR[1].tick( hp, lp, bp, nr[s] );
    }
    if ( m_cfg.m_ceiling )
    {   // the soft clip that rounds the sample peaks, then the true-peak limiter for what lies between them
        for ( int i = 0; i < n; ++i )
        {
            nl[i] = softClip( nl[i] );
            nr[i] = softClip( nr[i] );
        }
        m_limiter.process( nl, nr, n );
    }
}

/**
 * @brief The grains through resonators on the chord sounding: three harmonics of every voice's note (1, 1/2, 1/3),
 *        each a band pass of Ring's width at the voice's envelope, on every bus; the resonated sum is brought
 *        to the dry level (a slow power match) and crossfaded in by Resonance at equal power.
 * @param[in,out] bus  near L, near R, far L, far R, clear L, clear R (a near voice's, Phase 7.3), n samples each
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
                if ( r.m_note != v.m_note && r.m_gain < 1e-4f )
                {   // a new voice in this slot: tuned afresh, its memory emptied
                    r = Resonator{};
                    r.m_note = v.m_note;
                    r.m_hz = static_cast<float>( frequencyOf( v.m_note ) ) * ( h + 1 );
                }
                // (a resonance still ringing for the slot's note before is faded out over this block first, 27.11.2026:
                // emptied at once, it stopped between two samples)
                if ( r.m_note == v.m_note && r.m_hz < std::min( 0.45f * fs, 12000.0f ) ) target = v.m_env * Weight[h];
            }
            if ( target <= 0.0f && r.m_gain < 1e-4f )
            {
                r.m_gain = 0.0f;
                continue;
            }
            if ( r.m_q != q )
            {
                const float w0 = TwoPi * r.m_hz / fs;
                const float alpha = std::sin( w0 ) / ( 2.0f * q );
                const float a0 = 1.0f + alpha;
                r.m_b0 = alpha / a0;
                r.m_a1 = -2.0f * std::cos( w0 ) / a0;
                r.m_a2 = ( 1.0f - alpha ) / a0;
                r.m_q = q;
            }
            ++active;
            const float g0 = r.m_gain, dg = ( target - g0 ) / static_cast<float>( n );
            for ( int c = 0; c < ResBuses; ++c )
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
    for ( int c = 0; c < ResBuses; ++c )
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
    // the make-up across the block from where the last one left it (27.11.2026): set once a block, each block's new
    // match was a step in the resonated sum -- with Resonance up, every other jump at a block's edge in the set
    const float gain0 = m_resGain, dgain = ( gain - gain0 ) / static_cast<float>( n );
    float       gr = gain0;
    m_resGain = gain;
    for ( int i = 0; i < n; ++i )
    {
        mix += dm;
        gr += dgain;
        const float dry = std::cos( 0.5f * Pi * mix ), wet = std::sin( 0.5f * Pi * mix ) * gr;
        for ( int c = 0; c < ResBuses; ++c ) bus[c][i] = dry * bus[c][i] + wet * m_resOut[c][i];
    }
    m_resMix = want;
}

/**
 * @brief The voice filter (plan I phase 2, 04.12.2026): Noctuary's VoiceFilter -- fifteen models behind Cutoff,
 *        Resonance, Drive and Morph -- on the voices' buses: near, far and the near voices' clear bus, not the floor.
 *        The GPU sums every grain into those buses, so it is the cloud's filter rather than one per voice, as a
 *        paraphonic synth's: Env Amount follows the newest held voice's envelope (the loudest let go when none is
 *        held), Key Track the voices' mean note weighted by their envelopes, Drift a slow walk of its own. Set once a
 *        block (Noctuary sets its voices' once a block too); switched in or out it crosses over the block.
 * @param[in] n  samples in the block
 */
void Engine::voiceFilter( int n )
{
    const bool on = m_cur[ParamIdE::FILTER_ON] >= 0.5f;
    if ( ( !on && !m_vfWas ) || !m_vf ) return;
    auto &bank = m_vf->m_f;
    const float   fs = static_cast<float>( m_cfg.m_sampleRate );
    float         env = 0.0f, noteSum = 0.0f, weight = 0.0f;
    bool          held = false;
    std::uint32_t newest = 0;
    // the slide (plan I phase 5): with MPE the newest held played note's, else the channel's
    const bool    mpe = m_cur[ParamIdE::MPE_ON] >= 0.5f;
    float         slide = mpe ? 0.0f : m_globalSlide;
    bool          played = false;
    std::uint32_t newestPlayed = 0;
    for ( const auto &v : m_voices )
    {
        if ( v.m_note < 0 ) continue;
        if ( mpe && v.m_source == 0 && !v.m_releasing && ( !played || v.m_age > newestPlayed ) )
        {
            played = true;
            newestPlayed = v.m_age;
            slide = v.m_slide;
        }
        noteSum += v.m_env * static_cast<float>( v.m_note );
        weight += v.m_env;
        if ( !v.m_releasing )
        {
            if ( !held || v.m_age > newest )
            {
                held = true;
                newest = v.m_age;
                env = v.m_env;
            }
        }
        else if ( !held )
            env = std::max( env, v.m_env );
    }
    const float note = weight > 1e-4f ? noteSum / weight : 60.0f;
    walk( m_vfDrift, 0.15f, static_cast<float>( n ) / fs, m_vfRng );
    const float octaves = m_cur[ParamIdE::KEY_TRACK] * ( note - 60.0f ) / 12.0f + m_cur[ParamIdE::FILTER_ENV] * 4.0f * env +
                          m_cur[ParamIdE::FILTER_DRIFT] * std::clamp( m_vfDrift, -2.0f, 2.0f ) +
                          m_cur[ParamIdE::SLIDE_CUTOFF] * slide;
    const float cutoff = std::clamp( m_cur[ParamIdE::CUTOFF] * std::exp2( octaves ), 10.0f, 0.45f * fs );
    const auto  model = static_cast<ambient::FilterModelE>(
        std::clamp( static_cast<int>( std::lround( m_cur[ParamIdE::FILTER_MODEL] ) ), 0, ambient::NumFilterModels - 1 ) );
    if ( on && !m_vfWas )
        for ( auto &f : bank ) f.reset();   // back in: from silence, not from what it heard last time
    for ( auto &f : bank )
        f.set( model, cutoff, m_cur[ParamIdE::FILTER_RESONANCE], m_cur[ParamIdE::FILTER_DRIVE],
               m_cur[ParamIdE::FILTER_MORPH] );
    static constexpr int Pairs[3][2] = { { 0, 1 }, { 2, 3 }, { 6, 7 } };   // near, far, clear
    const bool           cross = on != m_vfWas;
    float               *g = m_gpuOut.data();
    for ( int b = 0; b < 3; ++b )
    {
        float *l = g + Pairs[b][0] * n, *r = g + Pairs[b][1] * n;
        for ( int i = 0; i < n; ++i )
        {
            float yl = 0.0f, yr = 0.0f;
            bank[static_cast<size_t>( b )].tick( l[i], r[i], yl, yr );
            if ( cross )
            {
                const float w = static_cast<float>( i + 1 ) / static_cast<float>( n ), wet = on ? w : 1.0f - w;
                yl = l[i] + ( yl - l[i] ) * wet;
                yr = r[i] + ( yr - r[i] ) * wet;
            }
            l[i] = yl;
            r[i] = yr;
        }
    }
    m_vfWas = on;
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
    {   // Morph A - B (plan I phase 6, Empyrean's): with both slots set and Morph on, the sound is their blend at A - B
        // -- the numbers on their way, a choice at the middle, the corpus from the heavier side, the matrices fading --
        // but for the listener's own knobs; switched in or out, or a slot set anew, it glides over Morph Glide
        bool changed = false;
        if ( const int ver = m_slotVersion.load( std::memory_order_acquire ); ver != m_slotSeen )
        {
            std::unique_lock<std::mutex> lock( m_slotLock, std::try_to_lock );
            if ( lock.owns_lock() )
            {
                m_slots[0] = m_pendingSlots[0];
                m_slots[1] = m_pendingSlots[1];
                m_slotSeen = ver;
                changed = true;
            }
        }
        m_abNow = m_cur[ParamIdE::MORPH_ACTIVE] >= 0.5f && morphSlotSet( 0 ) && morphSlotSet( 1 );
        if ( m_abNow )
        {
            blendMorph( m_slots[0], m_slots[1], std::clamp( m_cur[ParamIdE::MORPH_POS], 0.0f, 1.0f ), m_abOut );
            for ( int i = 0; i < NumParams; ++i )
                if ( !keptByPresets( static_cast<ParamIdE>( i ) ) ) m_cur.m_v[i] = m_abOut.m_values.m_v[i];
        }
        int k = 0;
        for ( ParamIdE id : { ParamIdE::PALETTE, ParamIdE::PALETTE_CLIPS, ParamIdE::PALETTE_SEED, ParamIdE::NEAR_COLOUR } )
            m_abCorpus[static_cast<size_t>( k++ )].store( m_abNow ? m_cur[id] : -1.0f, std::memory_order_relaxed );
        if ( m_abNow != m_abWas || ( m_abNow && changed ) )
            m_glideAsk.store( std::max( 0.05, static_cast<double>( m_cur[ParamIdE::MORPH_GLIDE] ) ),
                              std::memory_order_release );
        m_abWas = m_abNow;
    }
    // A glide (12.11.2026): from the last block's sound to the parameters as they are set now. Its matrix is the one in
    // force before the new one is taken (modulate takes it), merged with the old one where a glide was under way.
    if ( const double g = m_glideAsk.exchange( -1.0, std::memory_order_acq_rel ); g > 0.0 )
    {
        m_glideFrom = m_baseValid ? m_base : m_cur;
        ModRow    merged[MorphRows];
        // (the rows in force: the matrix's, or Morph A - B's blend -- m_rowsUsed, plan I phase 6)
        const int count = m_glideT < 1.0f ? blendRows( m_fromRows, MorphRows, m_rowsUsed, MorphRows,
                                                       morphCurve( m_glideT ), merged, MorphRows )
                                          : blendRows( m_rowsUsed, MorphRows, nullptr, 0, 0.0f, merged, MorphRows );
        for ( int k = 0; k < MorphRows; ++k ) m_fromRows[k] = k < count ? merged[k] : ModRow{};
        m_glideT = 0.0f;
        m_glideRate = static_cast<float>( 1.0 / g );
    }
    if ( m_glideT < 1.0f )
    {
        const float c = morphCurve( m_glideT );
        for ( int i = 0; i < NumParams; ++i )
        {
            const auto id = static_cast<ParamIdE>( i );
            if ( !isCorpusParam( id ) ) m_cur.m_v[i] = morphValue( id, m_glideFrom.m_v[i], m_cur.m_v[i], c );
        }
        m_glideT = std::min( 1.0f, m_glideT + static_cast<float>( dt ) * m_glideRate );
    }
    m_glideView.store( m_glideT, std::memory_order_relaxed );
    m_base = m_cur;
    m_baseValid = true;
    {   // the clock (plan I phase 3): the internal one at Tempo, or the host's -- its tempo, and its place while it plays
        const bool   host = m_cur[ParamIdE::CLOCK_SOURCE] >= 0.5f;
        const double hostBpm = m_hostBpm.load( std::memory_order_relaxed );
        m_clockBpm = host && hostBpm > 0.0 ? static_cast<float>( hostBpm ) : m_cur[ParamIdE::TEMPO];
        const std::int64_t stamp = m_hostStamp.load( std::memory_order_acquire );
        const double       ppq = m_hostPpq.load( std::memory_order_relaxed );
        if ( host && m_hostPlaying.load( std::memory_order_relaxed ) && stamp >= 0 && ppq >= 0.0 )
            m_clockBeats = ppq + static_cast<double>( now - stamp ) / fs * m_clockBpm / 60.0;
        else
            m_clockBeats += dt * m_clockBpm / 60.0;
        m_clockView.store( m_clockBeats, std::memory_order_relaxed );
    }
    modulate( static_cast<float>( dt ) );

    // 0. A panic: everything off at once.
    if ( m_panicAsked.exchange( false ) )
    {
        for ( auto &v : m_voices ) v = Voice{};
        m_pending.clear();
        if ( !m_cardFailed.load( std::memory_order_relaxed ) ) m_gpu.clearGrains();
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
        if ( m_vf )
            for ( auto &f : m_vf->m_f ) f.reset();
        m_glideT = 1.0f;
        m_prevGen = -1;
        m_genFade = 1.0f;
        m_nearRev.clear();
        m_early.clear();
        m_loop.clear();
        m_diffuser.reset();
        m_unmask.reset();
        m_farLp[0].reset();
        m_farLp[1].reset();
        m_floorMatch.reset();
        m_echo2.clear();
        m_blur.prepare( m_cfg.m_sampleRate, 0x5EED5EEDull );
        m_blurMix = 0.0f;
        m_farMask.prepare( m_cfg.m_sampleRate );
        m_sendMask.prepare( m_cfg.m_sampleRate );
        m_dropNote = -1;
        m_dropLeft = 0.0;
        m_room.reset();
        for ( auto &r : m_roomDelay ) std::fill( r.begin(), r.end(), 0.0f );
        m_roomLevelCur = 0.0f;
        m_roomTailLeft = 0;
        m_roomUnmask.reset();
        for ( auto &r : m_fbRing ) std::fill( r.begin(), r.end(), 0.0f );
        m_fbEnv = 0.0f;
        m_fbWas = false;
        m_floorPeak = 0.0f;
        m_floorLim = 1.0f;
        for ( auto &g : m_ground ) g = Voice{};
        for ( auto &g : m_groundR ) g = Voice{};
        for ( auto &b : m_bed ) b = Voice{};
        clearFigures();
        m_leveler.reset();
        m_levGain = 1.0f;
        m_groundNote = -1;
        m_subLevel = m_groundPow = m_groundGain = 0.0f;
        m_spreadShare[0] = m_spreadShare[1] = 0.0f;
        m_spreadAmp[0] = 1.0f;
        m_spreadAmp[1] = m_spreadAmp[2] = 0.0f;
        m_spreadPhase[0] = m_spreadPhase[1] = m_spreadHz[0] = m_spreadHz[1] = m_spreadTime = 0.0; m_spreadPeak = 0.0f;
        for ( auto &f : m_groundLp ) f.reset();
        for ( auto &f : m_groundHarm ) f.reset();
        for ( auto &f : m_groundNotch ) f.reset();
        for ( auto &m : m_groundMeter ) m.clear();
        m_groundHarmPow = m_groundHarmGain = 0.0f;
        std::fill( std::begin( m_dc ), std::end( m_dc ), 0.0f );
        for ( auto &voice : m_res )
            for ( auto &r : voice ) r = Resonator{};
        m_resIn = m_resPow = m_resMix = m_resGain = 0.0f;
        m_dropUntil = 0.0;
        BrainParams off = m_bp;
        off.m_on = false;
        m_brain.update( 0.0, off, -1, []( int ) { return 440.0; }, []( const BrainEvent & ) {} );
        BrainParams off2 = m_bp2;
        off2.m_on = false;
        m_brain2.update( 0.0, off2, -1, []( int ) { return 440.0; }, []( const BrainEvent & ) {} );
    }

    // 1. The corpus: ask for the palette, move to a generation the loader filled; and the room's impulse.
    requestCorpus();
    requestRoom( m_cur[ParamIdE::ROOM] );
    if ( !m_realtime )
    {   // offline a block waits for a load under way, so a bounce hears what it asked for
        for ( int waited = 0; waited < 120000; ++waited )
        {
            {
                std::lock_guard<std::mutex> lock( m_loadMutex );
                const bool                  roomReady = m_wantRoom < 0 || m_readyRoom == m_wantRoom;
                if ( m_external || ( m_library.empty() && m_own.empty() ) || !m_deviceOpen ||
                     ( roomReady && m_loadingKey.empty() && m_readyKey == m_wantKey ) )
                    break;
                if ( m_loaderWaits.load() ) break;   // it waits for this thread's grains to end: render on
            }
            Sleep( 1 );
        }
    }
    if ( const int ready = m_readyGen.exchange( -1 ); ready >= 0 )
    {
        const int old = m_currentGen.load();
        m_currentGen.store( ready );
        if ( old >= 0 && old != ready )
        {   // the grains move over one by one: each birth chooses the new corpus with the fade's share
            m_prevGen = old;
            m_genFade = 0.0f;
            const double rest = m_glideT < 1.0f ? ( 1.0 - m_glideT ) / std::max( m_glideRate, 1e-6f ) : 0.0;
            m_genFadeRate = static_cast<float>( 1.0 / std::max( CorpusFade, rest ) );
        }
    }
    if ( m_prevGen >= 0 )
    {
        m_genFade += static_cast<float>( dt ) * m_genFadeRate;
        if ( m_genFade >= 1.0f )
        {
            m_prevGen = -1;
            m_genFade = 1.0f;
        }
    }
    freeLives( now );

    // 2. Notes, tuning, the conductor.
    applyEvents( now + n );
    refreshTuning();
    stepTuning( dt );
    readBrainParams();
    if ( m_fillAsked.exchange( false ) )
    {
        if ( m_bp.m_on ) m_brain.requestFill();
        if ( m_bp2.m_on ) m_brain2.requestFill();
    }
    {   // the cast (27.11.2026): a new piece's sounds; the guests' values for this block (no guests: nothing drawn)
        const unsigned ready = castReady();
        m_cast.step( m_brain.pieceCount(), m_cur[ParamIdE::CAST_PIECES] >= 0.5f, ready,
                     static_cast<float>( m_brain.piecePhase() ), m_brain.sectionCount() );   // M34: sections
        for ( int k = 0; k < MaxGuests; ++k )
        {
            const GuestPlace &place = m_place[static_cast<size_t>( k )];
            if ( place.m_hash == 0u ) continue;
            ParamValues &gv = m_castCur[static_cast<size_t>( k )];
            gv = m_cur;
            for ( int i = 0; i < NumParams; ++i )
                if ( isGuestParam( static_cast<ParamIdE>( i ) ) ) gv.m_v[i] = place.m_guest.m_values.m_v[i];
            m_castGain[static_cast<size_t>( k )] = dbToGain( place.m_guest.m_levelDb + m_cur[ParamIdE::CAST_LEVEL] );
        }
        m_castView.store( m_cast.a() * 16 + m_cast.b(), std::memory_order_relaxed );
        m_castChanges.store( m_cast.changes(), std::memory_order_relaxed );
        publishCastPicture();   // the Cast page's picture (27.11.2026)
    }
    auto freqOf = [this]( int note ) { return frequencyOf( note ); };
    // Phase 7.5: the two conductors hear each other (Noctuary 20fac56) -- each weighs its choices against the other's
    // notes and, from Consonance 0.5, refuses a semitone, a major seventh or a tritone to them
    m_brain.listenTo( m_brain2On ? &m_brain2 : nullptr, freqOf );
    {   // the family jam's leader, when a follower hears it (plan E3): its notes as further notes of another
        JamSet heard;
        if ( m_jamHeardRing.popNewest( heard ) )
        {
            m_jamHeardCount = heard.m_count;
            for ( int k = 0; k < heard.m_count; ++k ) m_jamHeard[k] = static_cast<double>( heard.m_hz[k] );
        }
    }
    m_brain.hearAlso( m_jamHeard, m_jamHeardCount );
    m_brain.update( dt, m_bp, -1, freqOf,
                    [this]( const BrainEvent &e )
                    {
                        if ( e.m_type == BrainEvent::TypeE::NOTE_ON )
                            startVoice( e.m_note, std::max( e.m_velocity, 0.3f ), 1 );
                        else
                            stopVoice( e.m_note, 1 );
                    } );
    // The family jam: a follower's conductor keeps its root on the leader's pitch class, the nearest note of it
    // (Noctuary's and Empyrean's way: its tuning stays its own).
    if ( const int jr = m_jamRoot.load( std::memory_order_relaxed );
         jr >= 0 && ( ( m_brain.root() % 12 ) + 12 ) % 12 != jr )
    {
        const int r = m_brain.root();
        int       best = r, bestDist = 99;
        for ( int d = -6; d <= 6; ++d )
            if ( ( ( ( r + d ) % 12 ) + 12 ) % 12 == jr && std::abs( d ) < bestDist )
            {
                bestDist = std::abs( d );
                best = r + d;
            }
        m_brain.setRoot( std::clamp( best, 0, 127 ) );
    }
    m_brain2.setRoot( std::clamp( m_brain.root() + m_brain2Interval, 0, 127 ) );
    m_brain2.listenTo( &m_brain, freqOf );
    m_brain2.followFrame( &m_brain );   // the second conductor keeps to the first one's chord (25.11.2026)
    m_brain2.hearAlso( m_jamHeard, m_jamHeardCount );
    m_brain2.update( dt, m_bp2, -1, freqOf,
                     [this]( const BrainEvent &e )
                     {
                         if ( e.m_type == BrainEvent::TypeE::NOTE_ON )
                             startVoice( e.m_note, std::max( e.m_velocity, 0.3f ), 4 );
                         else
                             stopVoice( e.m_note, 4 );
                     } );
    if ( m_jamLead.load( std::memory_order_relaxed ) )
    {   // the family jam's leader (plan E3): what both conductors sound, for the plugin to send when it changed
        JamSet set;
        double one[2 * ClusterBrain::Slots];
        auto   add = [&]( int got )
        {
            for ( int i = 0; i < got && set.m_count < ClusterBrain::HeardMax; ++i )
                set.m_hz[set.m_count++] = static_cast<float>( one[i] );
        };
        add( m_brain.soundingHz( one, 2 * ClusterBrain::Slots, freqOf ) );
        if ( m_brain2On ) add( m_brain2.soundingHz( one, 2 * ClusterBrain::Slots, freqOf ) );
        bool same = set.m_count == m_jamOutPosted.m_count;
        for ( int k = 0; k < set.m_count && same; ++k ) same = set.m_hz[k] == m_jamOutPosted.m_hz[k];
        if ( !same || m_jamOutDirty )
        {
            m_jamOutPosted = set;
            m_jamOutDirty = !m_jamOutRing.push( set );
        }
    }
    // the figures (Phase 7.5), to the chord as both conductors sound it now
    stepFigures(
        dt, [this]( int note, float vel, int fig ) { return startFigureVoice( note, vel, fig ); },
        [this]( int note ) { stopFigureVoice( note ); } );
    stepNear( dt, [this]( const NearNote &e ) { nearEmit( e ); } );   // the near events (26.11.2026)
    m_rootView.store( m_brain.root(), std::memory_order_relaxed );

    // 3. The voices and the drops: this block's births.
    m_requests.clear();
    m_born.clear();
    m_strandsBorn.clear();
    for ( float &w : m_globalWalk ) walk( w, m_cur[ParamIdE::SWARM_RATE] * 0.5f, static_cast<float>( dt ), m_rng );
    buildChord();
    const bool haveCorpus = !m_cardFailed.load( std::memory_order_relaxed ) && m_currentGen.load() >= 0 &&
                            m_gpu.units( m_currentGen.load() ) > 0;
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
    updateGround( dt );
    for ( int k = 0; k < 4; ++k )
    {   // the left halves, then the right (Phase 7.3)
        Voice &g = k < 2 ? m_ground[static_cast<size_t>( k )] : m_groundR[static_cast<size_t>( k - 2 )];
        if ( g.m_note < 0 ) continue;
        if ( haveCorpus && m_cur[ParamIdE::GROUND] + m_cur[ParamIdE::FLOOR] > 0.0f )
            scheduleVoice( k < 2 ? GroundStream + k : GroundStreamR + k - 2, g, n, dt, true, false, k < 2 ? -1 : 1 );
        else
        {   // no corpus, or the ground off: its envelope still runs, so the sub fades with it
            if ( g.m_releasing )
                g.m_env *= std::exp( -6.9f * static_cast<float>( dt ) / 4.0f );
            else
                g.m_env = std::min( 1.0f, g.m_env + static_cast<float>( dt ) / 2.0f );
            if ( g.m_releasing && g.m_env < 0.001f ) g.m_note = -1;
        }
    }
    updateBed( dt );
    for ( int k = 0; k < BedVoices; ++k )
    {
        Voice &b = m_bed[static_cast<size_t>( k )];
        if ( b.m_note < 0 ) continue;
        if ( haveCorpus )
            scheduleVoice( BedStream + k, b, n, dt, false, true );
        else
        {
            b.m_env *= std::exp( -static_cast<float>( dt ) / BedFall );
            if ( b.m_env < 0.001f ) b.m_note = -1;
        }
    }
    for ( int k = 0; k < FigureVoices; ++k )
    {   // the figures' voices (Phase 7.5): near, on streams of their own
        Voice &f = m_figVoices[static_cast<size_t>( k )];
        if ( f.m_note < 0 ) continue;
        if ( haveCorpus )
            scheduleVoice( FigureStream + k, f, n, dt, false, false, 0, true );
        else
        {
            f.m_env *=
                std::exp( -6.9f * static_cast<float>( dt ) / std::max( m_cur[ParamIdE::FIGURE_RELEASE], 0.05f ) );
            if ( f.m_env < 0.001f ) f.m_note = -1;
        }
    }
    {   // the figures stand against the chord's voices together (Empyrean's): a note of theirs as loud as all of them
        // times Level -- not under half a voice (a line over a chord still arriving is heard), not over three
        const float vg = m_cur[ParamIdE::VELOCITY];
        float       power = 0.0f;
        for ( const auto &v : m_voices )
            if ( v.m_note >= 0 )
            {
                const float g = 1.0f - vg + vg * v.m_vel;
                power += v.m_env * g * g;
            }
        m_figMatch += ( std::clamp( std::sqrt( power ), 0.5f, 3.0f ) - m_figMatch ) *
                      ( 1.0f - std::exp( -static_cast<float>( dt ) / 4.0f ) );
    }

    {   // The layers' mixer (18.12.2026, as in Noctuary a384714): Mute silences a layer, a Solo every layer that is not
        // one, Mute wins; each layer on a straight line over LayerFadeSec, which ends exactly at 0 or 1
        const unsigned mute = m_layerMute.load( std::memory_order_relaxed ),
                       solo = m_layerSolo.load( std::memory_order_relaxed );
        const float    step = static_cast<float>( dt ) / LayerFadeSec;
        for ( int k = 0; k < NumLayers; ++k )
        {
            const bool  muted = ( ( mute >> k ) & 1u ) != 0u, soloed = ( ( solo >> k ) & 1u ) != 0u;
            const float t = muted || ( solo != 0u && !soloed ) ? 0.0f : 1.0f;
            m_layerFrom[k] = m_layerGain[k];
            if ( m_layerGain[k] < t )
                m_layerGain[k] = std::min( t, m_layerGain[k] + step );
            else if ( m_layerGain[k] > t )
                m_layerGain[k] = std::max( t, m_layerGain[k] - step );
            m_layerView[k].store( m_layerGain[k], std::memory_order_relaxed );
        }
    }

    // 4. The GPU (the grains' layers by the mixer; the floor's and the sky's are scaled in mixDown).
    bool       rendered = false;
    const bool failNow = m_failAsked.load( std::memory_order_relaxed ) || now >= m_failAt.load( std::memory_order_relaxed );
    const bool toCard = !failNow && !m_cardFailed.load( std::memory_order_relaxed );
    if ( toCard && layersAtOne( 0, LAYER_FLOOR ) )
        rendered = m_gpu.render( m_requests.data(), static_cast<int>( m_requests.size() ), m_highWater, m_gpuOut.data() );
    else if ( toCard )
    {
        float from[GrainGroups], to[GrainGroups];
        for ( int k = 0; k < GrainGroups; ++k )
        {
            const bool grains = k < LAYER_FLOOR;   // the ground's grains are the floor's: scaled with the sub
            from[k] = grains ? m_layerFrom[k] : 1.0f;
            to[k] = grains ? m_layerGain[k] : 1.0f;
        }
        rendered = m_gpu.render( m_requests.data(), static_cast<int>( m_requests.size() ), m_highWater, m_gpuOut.data(),
                                 from, to );
    }
    if ( rendered )
    {
        m_cardMisses = 0;
        keepCard( n );
    }
    else
    {
        if ( !m_cardFailed.load( std::memory_order_relaxed ) &&
             ( failNow || m_gpu.dead() || ++m_cardMisses >= CardMisses ) )
            cardGone( now, failNow ? std::string( "a failure asked for by a test" ) : m_gpu.failure() );
        if ( m_cardFailed.load( std::memory_order_relaxed ) )
            endCard( now, n );
        else
            std::fill( m_gpuOut.begin(), m_gpuOut.end(), 0.0f );
    }
    m_gpuMs.store( 0.98f * m_gpuMs.load( std::memory_order_relaxed ) + 0.02f * m_gpu.lastGpuMs(), std::memory_order_relaxed );
    m_birthRate.store( 0.995f * m_birthRate.load( std::memory_order_relaxed ) +
                           0.005f * static_cast<float>( m_requests.size() / dt ),
                       std::memory_order_relaxed );
    m_liveView.store( static_cast<int>( m_lives.size() ), std::memory_order_relaxed );

    if ( m_strandLog != nullptr && rendered )
        for ( auto &[at, c] : m_strandsBorn )
            if ( at < m_requests.size() && ( m_requests[at].m_flags & ( REQ_STRAND | REQ_FOLLOW ) ) == REQ_STRAND )
            {
                c.m_unit = m_gpu.choices()[at].m_unit;
                c.m_semis = m_gpu.choices()[at].m_semis;
                m_strandLog->push_back( c );
            }
    // what was chosen, for the panel
    if ( const GrainChoice *ch = m_gpu.choices(); rendered && ch != nullptr && !m_born.empty() )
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

    // 4a. The voice filter (plan I): on the voices' buses, before the resonators and the space
    voiceFilter( n );

    // 4b. The resonators on the chord: on every bus but the floor, before the hall (the near voices' clear bus too:
    // past them, a near voice had lost its resonance -- Phase 7.3)
    {
        float *bus[ResBuses] = { m_gpuOut.data(),         m_gpuOut.data() + n,     m_gpuOut.data() + 2 * n,
                                 m_gpuOut.data() + 3 * n, m_gpuOut.data() + 6 * n, m_gpuOut.data() + 7 * n };
        resonate( bus, n );
    }

    {   // how far the grains heard stand: the far plane's share of their power (the Distance source)
        const float *g = m_gpuOut.data();
        double       nearP = 0.0, farP = 0.0;
        for ( int i = 0; i < n; ++i )
        {
            nearP += static_cast<double>( g[i] ) * g[i] + static_cast<double>( g[n + i] ) * g[n + i] +
                     static_cast<double>( g[6 * n + i] ) * g[6 * n + i] +
                     static_cast<double>( g[7 * n + i] ) * g[7 * n + i];
            farP +=
                static_cast<double>( g[2 * n + i] ) * g[2 * n + i] + static_cast<double>( g[3 * n + i] ) * g[3 * n + i];
        }
        if ( nearP + farP > 1e-14 ) m_heardFar = static_cast<float>( farP / ( nearP + farP ) );
    }

    {   // The leveler (13.11.2026): the grains' level (near and far, not the floor) ridden toward its own long average --
        // a recording read from its strike into its decay swung the voices by 20 dB with every envelope full (Cloud
        // Bowl: -38 .. -16 dB in two minutes, 16 LU against Robert Rich's 4.5 .. 7.4). Phase 7.3: beyond a knee of
        // 3 dB and against five minutes, so the form's swells pass (Leveler.h).
        float      *g = m_gpuOut.data();
        double      pw = 0.0;
        for ( int i = 0; i < 4 * n; ++i ) pw += static_cast<double>( g[i] ) * g[i];
        for ( int i = 6 * n; i < 8 * n; ++i ) pw += static_cast<double>( g[i] ) * g[i];   // the near voices'
        const float db = static_cast<float>( 10.0 * std::log10( pw / ( 2.0 * n ) + 1e-20 ) );
        // while the mixer holds a layer of grains down, the leveler holds its gain: it would ride the rest up, and
        // bring it back that much too loud (18.12.2026)
        const float to = layersAtOne( 0, LAYER_FLOOR )
                             ? dbToGain( m_leveler.process( db, static_cast<float>( n / fs ), m_cur[ParamIdE::LEVELER] ) )
                             : m_levGain;
        const float from = m_levGain, step = ( to - from ) / static_cast<float>( n );
        for ( int c : { 0, 1, 2, 3, 6, 7 } )
            for ( int i = 0; i < n; ++i ) g[c * n + i] *= from + step * static_cast<float>( i + 1 );
        m_levGain = to;
    }

    // 5. The mix: the planes, the space, the floor, the master (mixDown).
    mixDown( n );
    if ( m_scoreOn.load( std::memory_order_relaxed ) ) scoreStep( n );
    const float *outL = m_fx[0].data(), *outR = m_fx[1].data();
    {   // what the instrument hears of itself, for the Loudness and Heard Brightness sources; its loudness as before
        // the Master as set (Phase 7.4, 21.11.2026): the Master is the bank's level and the player's volume -- heard
        // after it, a preset levelled 7 dB down heard itself 7 dB quieter, and the Loudness routes and the reservoir
        // (fed by Loudness, clamped at -70 dB) played another piece than the one the bank measured at 0 dB
        const float a = 1.0f - std::exp( -TwoPi * 2000.0f / static_cast<float>( fs ) );
        double      all = 0.0, high = 0.0;
        for ( int i = 0; i < n; ++i )
        {
            const float m = 0.5f * ( outL[i] + outR[i] );
            m_heardLp += a * ( m - m_heardLp );
            const float hp = m - m_heardLp;
            all += static_cast<double>( m ) * m;
            high += static_cast<double>( hp ) * hp;
        }
        m_heardDb = all > 0.0 ? static_cast<float>( 10.0 * std::log10( all / n ) ) - m_base[ParamIdE::MASTER] : -120.0f;
        m_heardBright = all > 1e-12 ? static_cast<float>( high / all ) : 0.0f;
        // Centroid and Flux (Empyrean's sources): every 1024 samples a Hann frame of the output, its power-weighted
        // mean frequency on a log axis from 20 Hz to 20 kHz, and how far its magnitudes moved from the frame before
        const int N = static_cast<int>( m_specRing.size() );
        for ( int i = 0; i < n; ++i )
        {
            m_specRing[static_cast<size_t>( m_specPos )] = 0.5f * ( outL[i] + outR[i] );
            if ( ++m_specPos < N ) continue;
            m_specPos = 0;
            for ( int k = 0; k < N; ++k )
                m_specRe[static_cast<size_t>( k )] =
                    m_specRing[static_cast<size_t>( k )] * ( 0.5f - 0.5f * std::cos( TwoPi * k / N ) );
            m_specFft.forward( m_specRe.data(), m_specRe.data(), m_specIm.data() );
            double pw = 0.0, pf = 0.0, moved = 0.0, sum = 0.0;
            for ( int k = 1; k <= N / 2; ++k )
            {
                const float  re = m_specRe[static_cast<size_t>( k )], im = m_specIm[static_cast<size_t>( k )];
                const float  mag = std::sqrt( re * re + im * im );
                const double pk = static_cast<double>( mag ) * mag;
                pw += pk;
                pf += pk * k * static_cast<double>( fs ) / N;
                moved += std::fabs( mag - m_specPrev[static_cast<size_t>( k )] );
                sum += mag + m_specPrev[static_cast<size_t>( k )];
                m_specPrev[static_cast<size_t>( k )] = mag;
            }
            if ( pw > 1e-14 )
            {
                const double c = std::clamp( pf / pw, 20.0, 20000.0 );
                m_heardCentroid = static_cast<float>( std::log2( c / 20.0 ) / std::log2( 1000.0 ) );
            }
            m_heardFlux = sum > 1e-12 ? static_cast<float>( moved / sum ) : 0.0f;
        }
    }
    const bool  ending = m_cardFailed.load( std::memory_order_relaxed );   // the whole mix with it: sub, sky, tails
    const float fade = CardFadeSec * static_cast<float>( fs );
    for ( int i = 0; i < n; ++i )
    {
        const size_t at = static_cast<size_t>( ( now + i ) & m_ringMask ) * 2;
        const float  g =
            ending ? 0.5f + 0.5f * std::cos( Pi * std::min( 1.0f, static_cast<float>( now + i - m_cardEnd ) / fade ) ) : 1.0f;
        m_ring[at] = g * outL[i];
        m_ring[at + 1] = g * outR[i];
    }
    m_nowView.store( static_cast<double>( now + n ) / fs, std::memory_order_relaxed );
    m_renderPos.store( now + n, std::memory_order_release );
}

}   // namespace granular
