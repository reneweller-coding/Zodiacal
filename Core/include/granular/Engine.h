/**
 * @file Engine.h
 * @brief The instrument: voices that are clouds of grains, the conductor that plays them, the corpus that feeds them,
 *        the drops, the hall and the echo -- rendered ahead of the audio callback by a worker thread.
 *
 * The audio callback never waits for the GPU (Empyrean's design, measured there in Phase 0): a worker renders the
 * timeline in GPU blocks (128 samples) into a ring and keeps it filled ahead of what the callback has taken; offline
 * (a DAW's bounce, the renderer, the tests) process() renders the same blocks itself.
 *
 * Per block the worker: applies the notes that are due, lets the conductor (Noctuary's ClusterBrain) decide, moves
 * every voice's envelope and swarm, schedules its grains' births (Poisson, Hawkes bursts or an even pulse), writes a
 * request per birth -- what it should fit: the voice's note or the whole chord, a brightness, a noisiness; how freely
 * it may be chosen; its length, window, place and distance --, lets the GPU choose and render (Grains.h), sends the
 * far grains through the hall, adds the echo and the master.
 *
 * The mix (12./13.11.2026, Noctuary's chain): the feedback loop's return and the blur on the near plane, the
 * ensemble, two delays in series (their echoes partly receding into the far plane), the long loop, a small reverb,
 * the early reflections of a room; the far plane's lows stand dry beside the hall (Far Low Cut), the rest goes into
 * the convolution room (Noctuary's impulses) and, diffused and saturated a little by the air, into the hall; the hall
 * turns, steps aside for the near plane (Unmask), envelops, breathes, loses its middle's lows and narrows; the Haas
 * band spreads the near plane. The mix goes round the feedback loop. Under all of it the floor: the ground voice --
 * long, slow grains on the root in the octave from C2, on a bus of its own -- and a sine an octave under it, both set
 * by FloorMatch to the bass and sub shares of Robert Rich's masters, under a ceiling of their own. Then bass mono and
 * width, the image, the tonal balance, the patina, the master, the soft clip and the ceiling.
 *
 * The corpus is loaded by a thread of its own when the palette changes and goes up into the generation no grain
 * reads; the voices move to it at the next grain. Offline, a block waits for a load that is under way, so a bounce
 * always hears the palette it asked for.
 *
 * Threads: setParam() from any thread; noteOn(), noteOff(), allNotesOff() and process() from the audio thread;
 * prepare(), release() and setRealtime() from one control thread while process() is not running.
 * @author Rene Weller
 */
#pragma once

#include "granular/Balance.h"
#include "granular/BassRest.h"
#include "granular/PieceTone.h"
#include "granular/Floor.h"
#include "granular/Blur.h"
#include "granular/Cast.h"
#include "granular/ClusterBrain.h"
#include "granular/Convolution.h"
#include "granular/Corpus.h"
#include "granular/Dsp.h"
#include "granular/Effects.h"
#include "granular/Grains.h"
#include "granular/Image.h"
#include "granular/Sky.h"
#include "granular/Leveler.h"
#include "granular/Limiter.h"
#include "granular/Modulation.h"
#include "granular/Morph.h"
#include "granular/Near.h"
#include "granular/Oversample.h"
#include "granular/Params.h"
#include "granular/ScoreNotes.h"
#include "granular/Constants.h"
#include "granular/Tuning.h"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

namespace granular
{

/**
 * @brief Noctuary's voice filters on the voices' buses (plan I phase 2; Engine.cpp): kept out of this header, as their
 *        SIMD paths follow the flags of the core, not of whoever includes the engine.
 */
struct VoiceFilterBank;

constexpr int MaxVoices = 24;              ///< voices (clouds) at once
constexpr int DropStream = MaxVoices;      ///< the drops' stream on the GPU
constexpr int GroundStream = MaxVoices + 1;   ///< the ground voices' streams (two: one fades as the next comes)
constexpr int BedVoices = 6;                  ///< the bed's voices: three notes, three fading
constexpr int GroundStreamR = MaxVoices + 3;         ///< the ground's right halves' streams (Phase 7.3)
constexpr int BedStream = MaxVoices + 5;             ///< the bed's first stream
constexpr int FigureVoices = 8;                      ///< the figures' voices (Phase 7.5): never a chord voice
constexpr int FigureStream = MaxVoices + 5 + BedVoices;             ///< the figures' first stream
constexpr int Streams = MaxVoices + 5 + BedVoices + FigureVoices;   ///< streams the GPU remembers
constexpr int MaxStrands = 12;                                      ///< strands a voice has at most (30.11.2026)
constexpr int StrandStream = Streams;                               ///< the strands' streams, MaxStrands a voice
constexpr int AllStreams = Streams + MaxVoices * MaxStrands;        ///< every stream the GPU remembers
constexpr int MaxFigures = 4;                                       ///< figures at most (Phase 7.5, Empyrean's)
constexpr int FigureNotes = 6;                                      ///< notes a figure has at most
constexpr int FigureAvoid = FigureNotes + 2;   ///< pitches a figure's note may be told to avoid (Empyrean d9c2fc3)

/** @brief How an engine is laid out; fixed between prepare() and release(). */
struct EngineConfig
{
    double        m_sampleRate = DefaultSampleRate;   ///< the host's rate; the GPU renders at it
    int           m_maxHostBlock = 1024;              ///< the largest block process() is asked for
    int           m_gpuBlock = 128;                   ///< samples per GPU block, a power of two
    int           m_maxGrains = 262144;               ///< grains alive at once at most
    int           m_maxRequests = 2048;               ///< births per block at most
    size_t        m_corpusBytes = 768u << 20;         ///< bytes of audio a palette may take on the card
    int           m_loaderThreads = 4;                ///< clips decoded at once
    double        m_sunClock = 0.0;                   ///< the night's clock at the start, seconds since 1970 (0: now)
    float         m_lookaheadMs = 10.0f;              ///< how far beyond two host blocks the worker renders ahead
    bool          m_realtimeGpuClass = true;          ///< raise the GPU scheduling class to REALTIME
    bool          m_ceiling = true;                   ///< the true-peak limiter (off only to measure levels)
    std::uint64_t m_seed = 0x5EEDu;                   ///< the dice
};

/** @brief One grain as the panel draws it. */
struct GrainDot
{
    float m_pan = 0.0f;      ///< -1 left .. 1 right
    float m_pitch = 60.0f;   ///< the note it sounds near (MIDI), its unit's note transposed
    float m_length = 0.1f;   ///< seconds
    float m_gain = 0.0f;     ///< its level, 0 .. 1
    float m_far = 0.0f;      ///< its far share
    double m_born = 0.0;     ///< seconds of the timeline it began at
    int   m_unit = -1;       ///< its unit, -1 when it read on from its voice's last
    int   m_clip = -1;       ///< its clip
    int   m_voice = -1;      ///< its voice, DropStream for a drop
    int   m_source = 0;      ///< who plays it (21.11.2026, plan E1): a GrainSourceE
    int   m_sound = 0;       ///< its voice's sound (27.11.2026, the cast): 0 home, 1 .. 3 a guest's place
};

/**
 * @brief The cast as the panel's Cast page draws it (27.11.2026): this piece's two sounds, which places are seated,
 *        and the conductors' notes that sound with the sound each plays (Engine::castPicture; the guests' names come
 *        from Engine::castName).
 */
struct CastPicture
{
    static constexpr int MaxNotes = 16;   ///< notes it holds at most
    bool  m_on = false;                   ///< Cast is on
    int   m_a = 0;                        ///< this piece's sound A (the first conductor's, or the low notes): 0 home
    int   m_b = 0;                        ///< and B (the second's, or the high notes)
    int   m_piece = 0;                    ///< the pieces the first conductor has played
    int   m_grade = -1;                   ///< the piece's kind: 0 still, 1 field, 2 pendulum, 3 loop; -1 no frame
    float m_phase = 0.0f;                 ///< how far through the piece, 0 .. 1
    float m_arc = 0.0f;                   ///< its form's height there, 0 .. 1
    bool  m_seated[4] = { true, false, false, false };   ///< per place 1 .. 3: a guest sits there (0: home)
    bool  m_waiting[4] = {};                             ///< per place: a new guest waits for the old one's voices
    int   m_count = 0;                                   ///< notes below
    int   m_note[MaxNotes] = {};                         ///< the conductors' notes that sound, MIDI
    int   m_sound[MaxNotes] = {};                        ///< the sound each plays: 0 home, 1 .. 3 a place
    int   m_source[MaxNotes] = {};                       ///< its conductor, 1 or 2
    float m_gain[MaxNotes] = {};                         ///< its envelope, 0 .. 1
};

/** @brief Who plays a grain (GrainDot::m_source; 21.11.2026, plan E1, after Empyrean's "who plays"). */
enum GrainSourceE : int
{
    GRAIN_PLAYED = 0,      ///< a key played by hand or by the host
    GRAIN_CONDUCTOR = 1,   ///< the conductor
    GRAIN_GROUND = 2,      ///< the ground voice (and its sine's grains)
    GRAIN_BED = 3,         ///< the bed under thin passages
    GRAIN_SECOND = 4,      ///< the second conductor (Brain 2)
    GRAIN_DROP = 5,        ///< a drop
    GRAIN_FIGURE = 6       ///< a figure
};

/**
 * @brief The layers' mixer (18.12.2026, as in Noctuary 1296098): the parts of the sound that Mute and Solo act on.
 *        The first six are grains and are scaled on the GPU by the layer each grain carries (GrainGroupShift); the
 *        floor (the ground's grains, the sub, Spread's sines) and the sky are scaled where they join the mix.
 */
enum LayerE : int
{
    LAYER_CONDUCTOR = 0,   ///< the conductor's notes (its guests' too)
    LAYER_SECOND = 1,      ///< the second conductor's (Brain 2)
    LAYER_PLAYED = 2,      ///< the keys, by hand or from the host
    LAYER_FIGURES = 3,     ///< the figures and the near events
    LAYER_DROPS = 4,       ///< the drops
    LAYER_BED = 5,         ///< the bed under thin passages
    LAYER_FLOOR = 6,       ///< the floor: the ground, the sub and Spread's sines
    LAYER_SKY = 7,         ///< the four sounds of space (Saturn, Perseus, the star, the plasma)
    NumLayers = 8          ///< how many
};
static_assert( NumLayers <= GrainGroups, "every layer has a group on the GPU" );
/**
 * @param[in] layer  a LayerE
 * @return its name as the mixer shows it ("" out of range)
 */
const char *layerName( int layer );

/** @brief Where the corpus stands, for the panel. */
struct CorpusStatus
{
    /** @brief Where a corpus stands. */
    enum class StateE
    {
        NONE,      ///< nothing asked for yet
        LOADING,   ///< a palette is being read
        READY,     ///< the palette asked for plays
        NO_LIBRARY ///< Noctuary's library was not found
    };
    StateE      m_state = StateE::NONE;   ///< where it stands
    int         m_done = 0;               ///< clips read of the load under way
    int         m_total = 0;              ///< clips to read
    int         m_clips = 0;              ///< clips of the playing corpus
    int         m_units = 0;              ///< its units (places a grain can start)
    double      m_seconds = 0.0;          ///< its audio, seconds
    int         m_failed = 0;             ///< clips that could not be read
    std::string m_palette;                ///< the palette playing, by name ("" none)
    std::string m_wanted;                 ///< the palette asked for that could not be had ("" all well): the one playing
                                          ///< plays on
    std::string m_why;                    ///< and why
    std::string m_key;                    ///< what it was made from
    std::string m_library;                ///< where the library is
};
/**
 * @brief What is missing of the corpus and what plays instead, in one short line for the panel (25.12.2026: a palette
 *        whose clips are not on the disk left the old one playing without a word).
 * @param[in] s  where the corpus stands
 * @return the line, empty when nothing is missing
 */
std::string corpusNote( const CorpusStatus &s );
/** @var CorpusStatus::StateE::NONE
 *  @brief Nothing asked for yet. */
/** @var CorpusStatus::StateE::LOADING
 *  @brief A palette is being read. */
/** @var CorpusStatus::StateE::READY
 *  @brief The palette asked for plays. */
/** @var CorpusStatus::StateE::NO_LIBRARY
 *  @brief Noctuary's library was not found. */

/** @brief The corpus as the panel draws it: per unit its place on the map and its clip. */
struct CorpusMap
{
    std::vector<float> m_bright;     ///< per unit, 0 .. 1
    std::vector<float> m_noise;      ///< per unit, 0 .. 1
    std::vector<float> m_pitch;      ///< per unit, 0 .. 1: the share one harmonic series explains (one note high)
    std::vector<int>   m_category;   ///< per unit, its clip's category
    std::vector<int>   m_clipOf;     ///< per unit, its clip
    std::vector<std::string> m_clipNames;   ///< per clip, its file name
    std::uint64_t      m_version = 0;   ///< changes with every new corpus
};

/** @brief A strand's choice, for the tools (Engine::logStrands; 25.12.2026): where it begins and how far it reads. */
struct StrandChoice
{
    double m_at = 0.0;             ///< seconds of the timeline it began at
    int    m_note = 0;             ///< its voice's note, MIDI
    int    m_voice = 0;            ///< its voice
    int    m_unit = -1;            ///< the unit it begins at
    float  m_semis = 0.0f;         ///< its transposition, cents of its voice in it ...
    float  m_cents = 0.0f;         ///< ... and those cents (a tuning, the detune): without them, and with the unit's own
                                   ///< tune, it is the whole number of semitones its pitch classes moved by
    float  m_begin = 0.0f;         ///< the share of its life over when it begins (a voice's first strands: staggered)
    float  m_from = 0.0f;          ///< seconds of its clip from the unit to where its second grain reads on ...
    float  m_way = 0.0f;           ///< ... and it moves on by from there over its life, negative backwards
    float  m_life = 0.0f;          ///< seconds it lives from there
    float  m_noise = 0.0f;         ///< the noisiness asked for
    float  m_template[12] = {};    ///< the pitch classes asked for
};

/** @brief How the engine runs, for the panel and the tools. */
struct EngineStats
{
    int   m_live = 0;           ///< grains alive
    float m_birthsPerSecond = 0.0f;   ///< grains born per second (smoothed)
    float m_gpuMs = 0.0f;       ///< the GPU's time per block (smoothed)
    int   m_underruns = 0;      ///< callbacks the worker could not fill
    int   m_dropped = 0;        ///< births dropped (no slot, too many in a block)
    int   m_voices = 0;         ///< voices sounding
    int   m_conductor = 0;      ///< of them, the conductor's (21.11.2026, plan E1)
    int   m_second = 0;         ///< the second conductor's
    int   m_played = 0;         ///< played by hand or by the host
    int   m_figures = 0;        ///< figure notes sounding (their own voices, not among m_voices)
    int   m_guests = 0;         ///< of the voices, the ones a guest plays (27.11.2026, the cast)
    int   m_castA = 0;          ///< the piece's sound A (0 home, 1 .. 3 a guest's place)
    int   m_castB = 0;          ///< and B
    int   m_castChanges = 0;    ///< casts made for new pieces since prepare
};

/** @brief The instrument (see the file comment). */
class Engine
{
public:
    Engine();
    ~Engine();
    Engine( const Engine & ) = delete;              ///< owns the GPU and threads
    Engine &operator=( const Engine & ) = delete;   ///< owns the GPU and threads

    /**
     * @brief Opens the GPU, builds everything and, in real-time mode, starts the worker.
     * @param[in]  config  the layout
     * @param[out] error   receives the reason when it fails (may be null)
     * @return true when the engine can play
     */
    bool prepare( const EngineConfig &config, std::string *error );
    /** @brief Stops the threads and frees the GPU; prepare() may be called again. */
    void release();
    /** @return true when prepare() succeeded */
    bool prepared() const { return m_prepared; }
    /**
     * @brief Real time (a worker renders ahead) or offline (process() renders what it needs itself).
     * @param[in] realtime  true for live playing
     */
    void setRealtime( bool realtime );
    /** @return true in real-time mode */
    bool realtime() const { return m_realtime; }
    /** @return how many samples everything is delayed by (the host compensates) */
    int latencySamples() const;
    /** @return the card's name */
    std::string deviceName() const { return m_gpu.deviceName(); }
    /**
     * @brief Why the graphics card stopped while the engine played (25.12.2026): a driver reset or a lost card ends the
     *        sound over CardFadeSec, the engine then stays silent and does not touch the card again. CUDA does not come
     *        back within a process, so prepare() refuses from then on: the program has to be started again. Any thread
     *        but the audio thread.
     * @return CUDA's words, empty while all is well
     */
    std::string cardError() const;
    /** @brief The next block as if the card had failed (the tests). */
    void failCard() { m_failAsked.store( true ); }
    /**
     * @brief The same after a while (the plugin's GRANULAR_FAIL_CARD).
     * @param[in] seconds  how far the sound is to come from here
     */
    void failCardAfter( double seconds )
    {
        m_failAt.store( m_outPos.load() + static_cast<std::int64_t>( seconds * m_cfg.m_sampleRate ) );
    }
    /** @brief How long the sound takes to end when the card fails, seconds. */
    static constexpr float CardFadeSec = 4.0f;

    /**
     * @brief Sets a parameter (any thread).
     * @param[in] id     the parameter
     * @param[in] value  its plain value
     */
    void setParam( ParamIdE id, float value );
    /**
     * @brief A parameter's value.
     * @param[in] id  the parameter
     * @return its value
     */
    float param( ParamIdE id ) const;
    /**
     * @brief Sets every parameter.
     * @param[in] values  the values
     */
    void setParams( const ParamValues &values );

    /**
     * @brief A key goes down (audio thread).
     * @param[in] note      MIDI note
     * @param[in] velocity  0 .. 1
     * @param[in] offset    sample of the coming process() block it belongs to
     * @param[in] channel   its MIDI channel, 1 .. 16 (with MPE its own; plan I phase 5), 0 none
     */
    void noteOn( int note, float velocity, int offset, int channel = 0 );
    /**
     * @brief A key comes up (audio thread).
     * @param[in] note     MIDI note
     * @param[in] offset   sample of the coming process() block
     * @param[in] channel  its MIDI channel (with MPE only that channel's note lets go), 0 none
     */
    void noteOff( int note, int offset, int channel = 0 );
    /**
     * @brief The hand on the played notes (plan I phase 5; audio thread): with MPE a channel's bend, pressure and slide
     *        are its notes' own (channel 1, the master, moves them all), without it any channel's move every played note.
     * @param[in] channel  the MIDI channel, 1 .. 16
     * @param[in] kind     0 the pitch bend (-1 .. 1), 1 pressure (0 .. 1), 2 the slide (CC 74, 0 .. 1)
     * @param[in] value    the value
     * @param[in] offset   sample of the coming process() block
     */
    void expression( int channel, int kind, float value, int offset );
    /**
     * @brief How far a played note sounds off its key now: its bend and its portamento (the tests; offline only).
     * @param[in] note  MIDI note
     * @return cents, 0 when none plays it
     */
    float playedCents( int note ) const;
    /** @brief Every played note let go (audio thread). */
    void allNotesOff();
    /** @brief Everything silent at once: voices, grains, hall, echo (any thread; takes effect at the next block). */
    void panic();
    /** @brief The conductor fills its chord at once (any thread). */
    void requestFill() { m_fillAsked.store( true ); }

    /**
     * @brief The family jam, following (21.11.2026, as Empyrean and Noctuary): the leader's root, which the conductor's
     *        root is held on (its nearest note of that pitch class); the tuning stays its own. Any thread.
     * @param[in] pitchClass  0 .. 11, -1 when no leader is heard
     */
    void setJamRoot( int pitchClass ) { m_jamRoot.store( pitchClass, std::memory_order_relaxed ); }
    /**
     * @brief The family jam, following with "Hear leader" on (plan E3): the notes the leader sounds, weighed by both
     *        conductors as each weighs the other's (ClusterBrain::hearAlso) from the next block on, until the next call
     *        that changes them. The plugin's audio thread calls it every block; with @p n 0 the conductors choose as
     *        they always did. Wait-free: a changed set goes through a small ring to the render thread (when that is
     *        full, the next call tries again).
     * @param[in] hz  the notes, Hz
     * @param[in] n   how many (at most ClusterBrain::HeardMax are kept)
     */
    void setJamHeard( const double *hz, int n );
    /**
     * @brief The family jam, leading (plan E3): whether the render thread publishes what the conductors sound, for
     *        jamNotes(). Any thread; off by default (nothing is published, nothing changes).
     * @param[in] on  true while leading
     */
    void setJamLead( bool on ) { m_jamLead.store( on, std::memory_order_relaxed ); }
    /**
     * @brief The family jam, leading (plan E3): the notes both conductors sounded after the newest block the render
     *        thread published (setJamLead()). Wait-free; for one reader, the plugin's audio thread.
     * @param[out] hz   receives the notes, Hz
     * @param[in]  cap  room in @p hz
     * @return how many
     */
    int jamNotes( float *hz, int cap );

    /**
     * @brief Renders n samples (audio thread).
     * @param[out] L  left
     * @param[out] R  right
     * @param[in]  n  samples
     */
    void process( float *L, float *R, int n );

    /**
     * @brief Asks for the corpus the parameters name now and waits until it plays (tools and tests).
     * @param[in] seconds  how long to wait at most
     * @return true when it is there
     */
    bool waitCorpus( double seconds );
    /**
     * @brief Plays a corpus made elsewhere instead of the palette's (the tests: clips made in memory). The palette
     *        parameters are then ignored until the next call with an empty corpus.
     * @param[in] corpus  the corpus (moved)
     * @return true when it was uploaded
     */
    bool useCorpus( CorpusData &&corpus );
    /**
     * @brief The player's own recordings in place of the preset's palette (25.12.2026): sound files, or folders of them
     *        (Recordings.h), cut and analysed as the library's clips are; Clips and Draw say how many excerpts and
     *        which. The loader reads them; until they are there, and when they are gone, the palette plays
     *        (corpusStatus() says so). The guests keep their palettes, Near Colour its instruments.
     * @param[in] paths  files and folders, UTF-8; none: the palette again
     * @param[in] again  read them again even if they are the same (the player chose the folder once more)
     */
    void setRecordings( const std::vector<std::string> &paths, bool again = false );
    /** @return the recordings asked for, empty while the palette plays */
    std::vector<std::string> recordings() const;
    /** @return where the corpus stands */
    CorpusStatus corpusStatus() const;
    /**
     * @brief The corpus as the panel draws it.
     * @param[out] out  receives it when its version differs from out's
     * @return true when out was changed
     */
    bool corpusMap( CorpusMap &out ) const;
    /**
     * @brief The grains born since a moment, for the panel.
     * @param[out] out    receives them (appended)
     * @param[in]  since  seconds of the timeline
     * @return the timeline's time now, seconds
     */
    double grainDots( std::vector<GrainDot> &out, double since ) const;
    /** @return how it runs */
    EngineStats stats() const;
    /**
     * @brief The notes sounding (for the panel's keys).
     * @param[out] notes   receives up to MaxVoices notes
     * @param[out] gains   receives their envelopes
     * @param[out] sounds  receives their sounds, 0 home, 1 .. 3 a guest's place (may be null; the cast, 27.11.2026)
     * @return how many
     */
    int sounding( int *notes, float *gains, int *sounds = nullptr ) const;
    /**
     * @brief The ground as a pedal (30.12.2026, as Noctuary's Foundation): under the harmonic frame the ground and the
     *        sub stand on the frame's centre instead of the lowest voice, and the sub goes to a new one in a dip instead
     *        of a slide.
     *
     * After the lowest voice the ground moved 257 times an hour over 72 hours of the conductor's logs and stood on the
     * centre 55 % of the time, on its fifth 29 %; the sub slid after it under 62 Hz, where the rule for the bass asks
     * for the centre alone. On since that evening, by Rene's ear; off for comparisons.
     * @param[in] on  true: a pedal; false: after the lowest voice
     */
    void setGroundPedal( bool on ) { m_groundPedal = on; }
    /**
     * @brief The kinds of piece the conductors play (30.12.2026): ordinary ones, or the figures written out for deep and
     *        for mystic pieces (ClusterBrain::Figure), as far as the tuning holds them. From the next piece on; the
     *        first after reset() too.
     * @param[in] kind    0 ordinary, 1 Deep, 2 Mystic, 3 Dark, 4 Light, 5 Auto; -1 as the Harmony knob says (the default)
     * @param[in] figure  only this one, 1 .. ClusterBrain::Figures, for tests and samples; 0: drawn
     */
    void setPieces( int kind, int figure = 0 )
    {
        m_pieceKindForced = kind;
        m_bp.m_figure = m_bp2.m_figure = figure;
    }
    /**
     * @brief How long this preset is still heard before a journey's next step has taken over (JourneyPlayer::stay();
     *        31.12.2026): a piece that begins is cut to it, so that a step does not end in the middle of one. The render
     *        thread, every block while a journey plays.
     * @param[in] seconds  that long from now; 0: nothing is known, the pieces are as long as they are drawn
     */
    void setStay( double seconds ) { m_bp.m_stay = m_bp2.m_stay = seconds; }
    /**
     * @brief Listens to the layers of the sound for scoreNotes() and scoreLayers(), or stops. Any thread. It changes not
     *        a sample; while it is off it costs nothing.
     * @param[in] on  whether to listen
     */
    void setScoreMeters( bool on )
    {
        if ( on && !m_scoreOn.load( std::memory_order_relaxed ) )   // what sounded when it last listened is long over
            for ( ScoreView &s : m_scoreView ) s.m_hz.store( 0.0f, std::memory_order_relaxed );
        m_scoreOn.store( on, std::memory_order_relaxed );
    }
    /**
     * @brief The notes that sound, for a visualiser (25.12.2026, ScoreNotes.h): the voices', the figures' and near
     *        events', the drops and the floor's. The bed sounds the chord's own notes, so it is a layer only. Any thread.
     * @param[out] out   receives them
     * @param[in]  most  room in out
     * @return how many were written
     */
    int scoreNotes( ScoreNote *out, int most ) const;
    /**
     * @brief The mixer's eight layers as they stand, for the same: the grains as they came from the card, shared out by
     *        their notes, the floor and the sky each by itself.
     * @param[out] out  receives ScoreLayers entries, a LayerE each
     */
    void scoreLayers( ScoreLayer *out ) const;
    /**
     * @brief The cast's pool (27.11.2026, PLAN_MOTION M1/M8): up to MaxGuests guests, from the next block on. A guest's
     *        place is given to another preset only while no voice plays it (the request waits otherwise); its clips
     *        load behind home's. An empty pool: no guests, and the instrument plays as before. Any thread but the
     *        audio thread (it copies).
     * @param[in] guests  the guests (more than MaxGuests: the first ones)
     */
    void setCastPool( const std::vector<CastGuest> &guests );
    /**
     * @brief Every conductor's note on one sound (the tests and the render tool's level check), -1 the cast's own way.
     * @param[in] sound  0 home, 1 .. 3 a guest's place, -1 none forced; held to -1 .. MaxGuests (castSound shifts
     *                   a mask by it)
     */
    void forceCast( int sound )
    {
        m_castForce.store( sound < -1 ? -1 : sound > MaxGuests ? MaxGuests : sound, std::memory_order_relaxed );
    }
    /**
     * @brief A guest place's preset as it plays now (the note log).
     * @param[in] sound  1 .. 3
     * @return its name, empty when the place is empty
     */
    std::string castName( int sound ) const;
    /**
     * @brief The cast as the panel's Cast page draws it, as the last block left it (27.11.2026). Any thread.
     * @return the picture
     */
    CastPicture castPicture() const;
    /** @return the guests the card's limit cut (all or part of their clips) since the engine was made */
    int castTrimmed() const { return m_castTrimmed.load( std::memory_order_relaxed ); }
    /**
     * @return the clips the loader has read from disk since the engine was made; a part of the corpus kept from a
     *         load before (home's palette, a guest) is not read again (27.11.2026)
     */
    int corpusClipsRead() const { return m_partClipsRead.load( std::memory_order_relaxed ); }
    /** @return the conductor's root (MIDI) */
    int conductorRoot() const { return m_rootView.load( std::memory_order_relaxed ); }
    /** @return the figures' notes played since prepare (Phase 7.5) */
    int figureNotes() const { return m_figPlayed.load( std::memory_order_relaxed ); }
    /** @return of them, the ones that began a semitone, a major seventh or a tritone from a conductor's note */
    int figureClashes() const { return m_figClash.load( std::memory_order_relaxed ); }
    /** @return of them, the ones on a note a conductor sounds */
    int figureChordTones() const { return m_figTones.load( std::memory_order_relaxed ); }
    /**
     * @brief Of the figures' notes since prepare, those that would have begun on a pitch a figure still sounded and
     *        were moved to the nearest free note that fits the chord, or left out where none did (20.11.2026, Empyrean
     *        d9c2fc3). Any thread.
     * @param[out] left  receives the ones left out
     * @return the ones moved
     */
    int figureMoved( int &left ) const
    {
        left = m_figLeft.load( std::memory_order_relaxed );
        return m_figMoved.load( std::memory_order_relaxed );
    }
    /** @return the near events begun since prepare (26.11.2026) */
    int nearEvents() const { return m_nearEventsView.load( std::memory_order_relaxed ); }
    /** @return the near events' notes begun since prepare, a Phrase's slides and a Sequence's ghosts among them */
    int nearNotes() const { return m_nearNotes.load( std::memory_order_relaxed ); }
    /**
     * @brief Which of the conductors' arrival repairs are on (plan F1b, 20.11.2026; ClusterBrain's BrainParams::m_arrive,
     *        a sum of its Arrive bits): 0 the conductors as they were, 15 (all four) by default since 20.11.2026 as in
     *        Noctuary. Taken at the next block; no parameter, no preset sets it.
     * @param[in] mask  the bits
     */
    void setArriveMask( int mask ) { m_arriveMask.store( mask, std::memory_order_relaxed ); }
    /** @return the arrival repairs in force (setArriveMask) */
    int arriveMask() const { return m_arriveMask.load( std::memory_order_relaxed ); }
    /**
     * @brief Seeds the conductors and the figures as prepare() does, without the GPU (20.11.2026): what
     *        granular_brain_audit calls before auditConductor() on an engine that is never prepared. prepare() calls it,
     *        so an audit and a render with the same seed begin from the same dice.
     * @param[in] seed  the dice (EngineConfig::m_seed)
     */
    void seedConductors( std::uint64_t seed );
    /**
     * @brief The conductors on their own clock with nothing rendered (Phase 7.5, as Noctuary's): an hour of their notes
     *        in a second, the way the selftest measures how they choose. Reads the parameters as set, unmodulated; not
     *        while the engine renders. A requestFill() before it is taken at the first step, as a render takes it.
     * @param[in] seconds  how long
     * @param[in] dt       the step, seconds
     * @param[in] sink     receives the time, the conductor (1 the first, 2 the second, 3 the figures) and the event
     */
    void auditConductor( double seconds, double dt,
                         const std::function<void( double, int, const BrainEvent & )> &sink );
    /**
     * @brief A note's pitch as the tuning in force plays it.
     * @param[in] note  MIDI note
     * @return Hz
     */
    double frequencyOf( int note ) const;

    /**
     * @brief Sets the modulation matrix (any thread; taken at the next block).
     * @param[in] text  the rows as Modulation.h writes them
     */
    void setModText( const std::string &text );
    /** @return the matrix as text */
    std::string modText() const;
    /**
     * @brief The mod wheel (CC 1).
     * @param[in] v  0 .. 1
     */
    void setWheel( float v ) { m_wheel.store( v, std::memory_order_relaxed ); }
    /**
     * @brief Channel pressure.
     * @param[in] v  0 .. 1
     */
    void setPressure( float v ) { m_pressure.store( v, std::memory_order_relaxed ); }
    /**
     * @brief The layers' mixer (18.12.2026, as in Noctuary a384714): which layers are muted and which soloed -- a
     *        listening aid, as a desk's Mute and Solo are, and not a parameter.
     *
     * A muted layer falls silent; while any layer is soloed, every layer that is not falls silent too, and Mute wins
     * over Solo. Each layer fades to its new gain in a straight line over LayerFadeSec. Nothing of it is a parameter,
     * so presets, projects and the undo history never see it. While a layer of grains is held down the leveler and
     * the floor's match hold their levels (they would ride the rest up and bring it back too loud). With nothing
     * muted or soloed every sample is as it was. Any thread; read once per GPU block.
     * @param[in] muteMask  bit k set: LayerE k muted (bits past NumLayers are ignored)
     * @param[in] soloMask  bit k set: LayerE k soloed
     */
    void setLayerMix( unsigned muteMask, unsigned soloMask );
    /**
     * @brief How a strand is chosen (25.12.2026): by the whole stretch it will read (the rule), or by the one place it
     *        begins at, as until 1.0.1. The environment's ZODIACAL_PATH=0 is the old choice from the start, for
     *        listening against it. Any thread; the next strand takes it.
     * @param[in] on  true: by the stretch
     */
    void setPathChoice( bool on ) { m_pathChoice.store( on, std::memory_order_relaxed ); }
    /**
     * @brief What the dice count when a strand is chosen by its stretch (zodi_render --path-dice, to measure it; the
     *        instrument leaves it at StrandPathDice). Any thread; the next strand takes it.
     * @param[in] weight  0: the best stretch always; larger: more of the palette's clips, more strands with a fault
     */
    void setPathDice( float weight ) { m_pathDice.store( weight, std::memory_order_relaxed ); }
    /**
     * @brief Writes down every strand chosen from here on (the tools; offline, between two process() calls).
     * @param[in] to  receives them (null: none any more)
     */
    void logStrands( std::vector<StrandChoice> *to ) { m_strandLog = to; }
    /** @return the corpus playing without its audio, null when none does (the tools) */
    std::shared_ptr<const CorpusData> corpusInfo() const;
    /** @return the mute mask setLayerMix() was last given */
    unsigned layerMuteMask() const { return m_layerMute.load( std::memory_order_relaxed ); }
    /** @return the solo mask setLayerMix() was last given */
    unsigned layerSoloMask() const { return m_layerSolo.load( std::memory_order_relaxed ); }
    /**
     * @brief A layer's gain from the mixer as the last block left it (for the tests and the panel).
     * @param[in] layer  a LayerE
     * @return 0 silent .. 1 as it is
     */
    float layerGain( int layer ) const
    {
        return layer >= 0 && layer < NumLayers ? m_layerView[layer].load( std::memory_order_relaxed ) : 1.0f;
    }
    /** @brief How long Mute or Solo takes to fade a layer out or in, seconds: a straight line. */
    static constexpr float LayerFadeSec = 0.1f;
    /**
     * @brief The host's clock for Clock Source Host (plan I phase 3): its tempo and, while it plays, where it stands.
     *        Audio thread, before process().
     * @param[in] bpm      its tempo, 0 when unknown
     * @param[in] ppq      its position in quarter notes, negative when unknown
     * @param[in] playing  it plays
     */
    void setHostClock( double bpm, double ppq, bool playing );
    /** @return the clock's beats as the last block left them (for the panel and the tests) */
    double clockBeats() const { return m_clockView.load( std::memory_order_relaxed ); }
    /**
     * @brief Where a parameter plays after the matrix, on its normalised axis (for the knobs' live rings).
     * @param[in] id  the parameter
     * @return 0 .. 1
     */
    float playedNorm( ParamIdE id ) const;
    /**
     * @brief A modulation source's value now (for the panel).
     * @param[in] s  the source
     * @return its value
     */
    float sourceValue( ModSourceE s ) const;

    /**
     * @brief Glides from the sound of the last block to the parameters and the matrix as they are set from now on
     *        (12.11.2026, after Empyrean's beginMorph): the host calls this first and then sets the new sound. The
     *        numbers move in their own domains (Morph.h), a choice changes at the middle, the old matrix fades out as
     *        the new one fades in; a new corpus is faded in grain by grain over what is left of the glide.
     * @param[in] seconds  the glide (0.05 at least)
     */
    void beginGlide( double seconds );
    /**
     * @brief A morph slot (plan I phase 6, Empyrean's setMorphSlot): one of the two sounds Morph's A - B blends
     *        between, every parameter and the matrix. Any thread but the audio thread (it copies); taken at the next
     *        block, gliding over Morph Glide when Morph plays.
     * @param[in] slot     0 (A) or 1 (B)
     * @param[in] values   the parameters
     * @param[in] modText  the matrix as text
     */
    void setMorphSlot( int slot, const ParamValues &values, const std::string &modText );
    /**
     * @brief Whether a morph slot holds a sound.
     * @param[in] slot  0 (A) or 1 (B)
     * @return true once setMorphSlot gave it one
     */
    bool morphSlotSet( int slot ) const { return m_slotSet[slot & 1].load( std::memory_order_relaxed ); }
    /** @return 0 .. 1 of the glide under way, 1 when none */
    float glidePosition() const { return m_glideView.load( std::memory_order_relaxed ); }

    /**
     * @brief The floor's levels as FloorMatch sets them (for tests and the panel; read without a lock).
     * @param[in] voice  0 the ground, 1 the sub
     * @return dB against their level of one
     */
    float floorDb( int voice ) const { return m_floorMatch.levelDb( voice ); }

    /**
     * @brief The ground's own levelers (Phase 7.1; for the render's trace, read without a lock).
     * @param[in] harmonics  false its fundamental's gain, true its harmonics'
     * @return the gain in dB
     */
    float groundGainDb( bool harmonics ) const
    {
        return 20.0f * std::log10( std::max( harmonics ? m_groundHarmGain : m_groundGain, 1e-6f ) );
    }

private:
    /** @brief A note event from the audio thread. */
    struct Event
    {
        int          m_type;          ///< 0 on, 1 off, 2 all off, 3 bend, 4 pressure, 5 slide (plan I phase 5)
        int          m_note;          ///< the note (an expression's: its channel)
        float        m_vel;           ///< its velocity (an expression's: its value)
        std::int64_t m_stamp;         ///< the timeline sample it belongs to
        int          m_channel = 0;   ///< a note's MIDI channel, 0 none
    };
    /**
     * @brief A strand of a voice (30.11.2026): one place of one recording read on without a seam (Grains.cu
     *        wsolaStart), fading in and out over its life; a voice's strands, staggered, are its cloud.
     */
    struct Strand
    {
        bool   m_live = false;       ///< it has begun
        double m_age = 0.0;          ///< samples since it began, at the block's start
        double m_life = 0.0;         ///< samples it lives
        double m_untilNext = 0.0;    ///< samples to its next grain
        float  m_cents = 0.0f;       ///< its own detune
        float  m_pan = 0.0f;         ///< its place, off its voice's
        float  m_far = 0.0f;         ///< its far share
        int    m_bus = 0;            ///< its bus
        int    m_gen = -1;           ///< the generation it reads in
        float  m_oct = 0.0f;         ///< the octave it drew
        bool   m_octave = false;     ///< moved to its voice's register (REQ_OCTAVE)
        bool   m_choose = true;      ///< its next grain chooses (it begins)
        bool   m_reverse = false;    ///< it reads backwards (Reverse, 01.12.2026)
        double m_read = 0.0;         ///< seconds of its clip it has moved on by, summed grain by grain (25.12.2026)
    };
    /** @brief One voice: a cloud of grains round a note. */
    struct Voice
    {
        Strand m_strands[MaxStrands];   ///< its strands (30.11.2026), when the engine plays strands
        int    m_note = -1;          ///< its note, -1 free
        int           m_source = 0;   ///< 0 played, 1 the conductor, 2 the ground, 3 the bed, 4 the second conductor
        float  m_vel = 1.0f;         ///< its velocity
        float         m_aim = 0.0f;         ///< a bed voice: the level its envelope moves to
        bool          m_peaked = false;     ///< a figure's note: its attack is over (Phase 7.5)
        int           m_channel = 0;        ///< a played note's MIDI channel (plan I phase 5), 0 none
        float         m_mpeBend = 0.0f;     ///< its own bend with MPE, -1 .. 1
        float         m_press = 0.0f;       ///< its own pressure with MPE, 0 .. 1
        float         m_slide = 0.0f;       ///< its own slide with MPE, 0 .. 1
        float         m_offCents = 0.0f;    ///< cents off its note in the last block: bend and portamento (the tests)
        float         m_porta = 0.0f;       ///< a chord voice's portamento (plan I): cents off its note now ...
        float         m_portaRate = 0.0f;   ///< ... and how fast that goes to 0, cents a second
        float         m_bend = 0.0f;        ///< a near event's note (26.11.2026): cents off its note now ...
        float         m_bendTo = 0.0f;      ///< ... where its slide goes ...
        float         m_bendRate = 0.0f;    ///< ... and how fast, cents a second
        float         m_dist = 0.0f;        ///< a near event's note: where it stands, 0 at the ear .. 1 the horizon ...
        float         m_distTo = 0.0f;      ///< ... where it moves ...
        float         m_distRate = 0.0f;    ///< ... and how fast, a second
        float         m_relMul = 1.0f;      ///< a near event's note: its gate, a share of Figure Release
        float         m_bloom = 1.0f;       ///< a near event's note: a Sequence's bloom, a factor (brighter over 1)
        int           m_sound = 0;          ///< the cast (27.11.2026): 0 home, 1 .. 3 the guest's place it plays
        std::uint32_t m_guest = 0;          ///< that guest's corpus (its hash; 0 home): where its grains choose
        float         m_brightMul = 1.0f;   ///< a conductor's note (27.11.2026, Form and Vary): its brightness, a factor
        float         m_farAdd = 0.0f;      ///< ... its plane, farther by this
        float         m_formGain = 1.0f;    ///< ... how much softer or louder than the preset it began
        float         m_detuneMul = 1.0f;   ///< ... its detune, a factor
        float         m_attackMul = 1.0f;   ///< ... its attack, a factor
        float         m_swellDb = 0.0f;     ///< ... its slow swell's depth, dB (0: none)
        float         m_swellRate = 0.0f;   ///< ... its rate, turns a second
        float         m_swellPhase = 0.0f;  ///< ... and where it stands, radians
        bool   m_releasing = false;  ///< let go
        float  m_env = 0.0f;         ///< its envelope, 0 .. 1
        double m_untilNext = 0.0;    ///< samples to its next birth
        double m_phase = 0.0;        ///< its cloud oscillator's phase, cycles modulo eight (30.11.2026)
        float  m_excite = 0.0f;      ///< the Hawkes process's excitation, births per second
        float  m_walk[4] = {};       ///< its own swarm: pan, brightness, pitch, density
        float  m_pan = 0.0f;         ///< where it stands
        int           m_plane = 1;          ///< 0 near, 1 middle, 2 far (Phase 7.3: chosen when its note begins)
        std::int64_t m_anchor = -1;      ///< the timeline sample of its last chosen grain (its followers' anchor), -1 none
        std::uint32_t m_tmplHash = 0;    ///< its template's hash (a new chord makes it choose anew)
        int           m_anchorGen = -1;   ///< the generation its anchor chose from
        std::uint32_t m_age = 0;         ///< when it began (for stealing the oldest)
        float         m_heardHz = 0.0f;     ///< the pitch it sounded at in the last block (scoreNotes)
        float         m_heardGain = 0.0f;   ///< ... and how loud, 1 a voice at full
        int           m_kind = 1;           ///< a figure's voice: 0 a near Note, 1 a tune, 2 a sequence step, 3 its ghost
    };
    /** @brief A grain's life, for freeing its slot. */
    struct Life
    {
        std::int64_t m_end;    ///< the timeline sample after which its slot is free
        int          m_slot;   ///< its slot
        int          m_gen;    ///< its generation
        /**
         * @brief The heap's order: the earliest end on top.
         * @param[in] o  the other
         * @return true when this ends later
         */
        bool operator<( const Life &o ) const { return m_end > o.m_end; }
    };

    void startWorker();
    void stopWorker();
    void cardGone( std::int64_t now, const std::string &why );
    void keepCard( int n );
    void endCard( std::int64_t now, int n );
    void workerLoop();
    void loaderLoop();
    bool takeCard( std::uint32_t device, bool made );
    void leaveCard();
    void renderBlock();
    void applyEvents( std::int64_t until );
    void startVoice( int note, float vel, int source, int channel = 0 );
    void stopVoice( int note, int source, int channel = 0 );
    /** @brief Works out the tuning in force from the scale, the root and Purity. */
    void refreshTuning();
    void stepTuning( double dt );
    void readBrainParams();
    void requestCorpus();
    void requestRoom( float level );
    void loadRoom( int index, const std::string &library, std::uint32_t device );
    void loadFailed( std::uint32_t device, const std::string &key, const std::string &name, const std::string &why );
    void scheduleVoice( int index, Voice &v, int n, double dt, bool ground = false, bool bed = false, int side = 0,
                        bool figure = false );
    int conductorsSounding( int *notes ) const;
    double centsApart( int a, int b ) const;
    bool rubs( int a, int b ) const;
    float figureFit( int note, const int *chord, int n ) const;
    int drawFigureNote( int around, const int ( &avoid )[FigureAvoid], bool chordTone, int centre, const int *chord,
                        int n );
    double figurePace() const;
    float figureHold( double pace ) const;
    double figureRing( double pace ) const;
    bool figureSounds( int note ) const;
    int figureCentre( int i ) const;
    void composeFigure( int i, const int *chord, int n );
    void stepFigures( double dt, const std::function<bool( int, float, int )> &on,
                      const std::function<void( int )> &off );
    bool startFigureVoice( int note, float vel, int figure );
    void stopFigureVoice( int note );
    void clearFigures();
    void readNearParams();
    void stepNear( double dt, const std::function<void( const NearNote & )> &emit );
    void nearEmit( const NearNote &e );
    void startNearVoice( const NearNote &e );
    void unitRange( GrainRequest &q, int gen, int voice ) const;
    int guestSlotIn( int gen, std::uint32_t guest ) const;
    void takeCast();
    unsigned castReady() const;
    int castSound( int note, int source );
    void updateGround( double dt );
    void updateBed( double dt );
    void renderSub( int n );
    bool stepSpread( int n );
    void mixDown( int n );
    void maskPartials( int n );
    void scheduleDrops( int n );
    void modulate( float dt );
    void resonate( float *const *bus, int n );
    void voiceFilter( int n );
    void pushRequest( const GrainRequest &r, int gen, int voice, float pan, float centre, float length, float gain );
    void freeLives( std::int64_t now );
    int  takeSlot();
    void buildChord();
    int birthGen();
    void makeTemplate( int note, float chordShare, float *out ) const;
    /**
     * @brief A stamp for an event at a callback offset.
     * @param[in] offset  sample of the coming process() block
     * @return the timeline sample
     */
    std::int64_t stampFor( int offset ) const;
    /**
     * @brief A note's tuning against 12-TET.
     * @param[in] note  MIDI note
     * @return cents
     */
    float centsOf( int note ) const;

    EngineConfig m_cfg;                       ///< the layout
    GrainEngine  m_gpu;                       ///< the GPU half
    bool         m_prepared = false;          ///< prepare() succeeded
    bool         m_realtime = false;          ///< a worker renders ahead
    int          m_latency = 0;               ///< samples the worker keeps ahead

    std::array<std::atomic<float>, NumParams> m_params;   ///< the parameters as set
    ParamValues                               m_cur;      ///< as this block reads them

    // the timeline and the ring
    std::vector<float>        m_ring;                 ///< rendered stereo, interleaved
    std::int64_t              m_ringMask = 0;         ///< frames in the ring - 1
    std::atomic<std::int64_t> m_renderPos{ 0 };       ///< the next frame the worker renders
    std::atomic<std::int64_t> m_outPos{ 0 };          ///< the next frame process() hands out
    std::thread               m_worker;               ///< the worker
    std::atomic<bool>         m_running{ false };     ///< the worker runs
    std::atomic<int>          m_underruns{ 0 };       ///< callbacks not filled
    float                     m_lastOut[2] = {};      ///< process(): the last sample handed out, left and right ...
    float                     m_dryGain = 1.0f;       ///< ... and its way back in after a callback not filled

    // the card failing (25.12.2026)
    static constexpr int      KeepFrames = 4096;      ///< samples of the card's output kept (a power of two): 85 ms
    std::atomic<bool>         m_cardFailed{ false };  ///< it has: nothing goes to the card any more
    std::string               m_cardError;            ///< cardError() (under m_loadMutex)
    std::atomic<bool>         m_failAsked{ false };   ///< failCard()
    std::atomic<std::int64_t> m_failAt{ INT64_MAX };  ///< failCardAfter() as a timeline sample
    int                       m_cardMisses = 0;       ///< blocks in a row the card did not render
    std::int64_t              m_cardEnd = 0;          ///< the timeline sample it failed at
    std::atomic<std::int64_t> m_silentFrom{ INT64_MAX };   ///< from this timeline sample on there is silence
    std::vector<float>        m_keep;                 ///< its last output, OutChannels rings of KeepFrames
    int                       m_keepAt = 0;           ///< where they are written

    // events
    static constexpr std::uint32_t QueueSize = 4096;   ///< events in flight (a power of two)
    std::array<Event, QueueSize> m_queue;              ///< the queue from the audio thread
    std::atomic<std::uint32_t>   m_qHead{ 0 };         ///< written by the audio thread
    std::atomic<std::uint32_t>   m_qTail{ 0 };         ///< read by the renderer
    std::vector<Event>           m_pending;            ///< events taken, not due yet
    std::atomic<bool>            m_panicAsked{ false };   ///< panic() was called
    std::atomic<bool>            m_fillAsked{ false };    ///< requestFill() was called

    // voices, conductor, tuning
    std::array<Voice, MaxVoices> m_voices;          ///< the voices
    std::uint32_t                m_voiceClock = 0;  ///< counts voice starts
    ClusterBrain                 m_brain;           ///< the conductor
    BrainParams                  m_bp;              ///< its parameters
    ClusterBrain                 m_brain2;          ///< the second conductor, in the background (Phase 7.5)
    BrainParams                  m_bp2;             ///< its parameters: the first one's, its own pace and register
    bool                         m_brain2On = false;       ///< it plays
    int                          m_brain2Interval = -12;   ///< its root against the first one's, semitones
    FixedScale                   m_scale;           ///< the scale in force
    int                          m_scaleIndex = -1; ///< which
    int                          m_scaleSerial = 0; ///< counts its changes, its key's too (BrainParams::m_scaleSerial)
    int                          m_pieceKindForced = -1;   ///< setPieces()'s kind; -1: the Harmony knob's
    BassRest                     m_bassRest;        ///< the floor without its lows, while the bass rests
    int                          m_rootPc = -1;     ///< its root
    float                        m_chord[12] = {};  ///< the chord sounding, pitch-class weights
    float                        m_globalWalk[4] = {};   ///< the swarm all voices share
    Rng                          m_rng;             ///< the dice
    double                       m_dropUntil = 0.0; ///< samples to the next drop
    std::atomic<int>             m_rootView{ 48 };  ///< the conductor's root, for the panel

    // the family jam (21.11.2026, as Empyrean's Engine; plan E3)
    std::atomic<int> m_jamRoot{ -1 };   ///< the jam leader's root (pitch class), -1 none
    /** @brief A set of notes for the jam's rings. */
    struct JamSet
    {
        int   m_count = 0;                         ///< notes in m_hz
        float m_hz[ClusterBrain::HeardMax] = {};   ///< Hz
    };
    /** @brief A wait-free ring of note sets for one writer and one reader; the reader keeps the newest. */
    struct JamRing
    {
        std::array<JamSet, 4>      m_items{};     ///< the slots
        std::atomic<std::uint32_t> m_head{ 0 };   ///< the next slot to write (the writer's)
        std::atomic<std::uint32_t> m_tail{ 0 };   ///< the next slot to read (the reader's)
        /**
         * @brief Writes @p s; false when full.
         * @param[in] s  the set
         * @return false when the ring is full
         */
        bool push( const JamSet &s )
        {
            const std::uint32_t h = m_head.load( std::memory_order_relaxed );
            if ( h - m_tail.load( std::memory_order_acquire ) >= m_items.size() ) return false;
            m_items[h % m_items.size()] = s;
            m_head.store( h + 1, std::memory_order_release );
            return true;
        }
        /**
         * @brief Reads every set waiting into @p s, so the newest stays; false when none was waiting.
         * @param[out] s  receives the newest set
         * @return false when the ring was empty
         */
        bool popNewest( JamSet &s )
        {
            bool any = false;
            for ( std::uint32_t t = m_tail.load( std::memory_order_relaxed ); t != m_head.load( std::memory_order_acquire );
                  ++t )
            {
                s = m_items[t % m_items.size()];
                m_tail.store( t + 1, std::memory_order_release );
                any = true;
            }
            return any;
        }
    };
    JamRing           m_jamHeardRing;            ///< audio thread -> render thread: the leader's notes (setJamHeard)
    JamSet            m_jamHeardPosted;          ///< audio thread: the set it posted last
    bool              m_jamHeardDirty = false;   ///< audio thread: a set still to post (the ring was full)
    double            m_jamHeard[ClusterBrain::HeardMax] = {};   ///< render thread: the leader's notes, Hz
    int               m_jamHeardCount = 0;       ///< render thread: how many (0 unless a follower hears the leader)
    std::atomic<bool> m_jamLead{ false };        ///< leading: the render thread publishes its notes (setJamLead)
    JamRing           m_jamOutRing;              ///< render thread -> audio thread: the notes it sounds (jamNotes)
    JamSet            m_jamOutPosted;            ///< render thread: the set it published last
    bool              m_jamOutDirty = false;     ///< render thread: a set still to publish (the ring was full)
    JamSet            m_jamOutLast;              ///< audio thread: the newest set taken (jamNotes)

    // the floor (12.11.2026)
    std::array<Voice, 2> m_ground;              ///< the ground voices: the one sounding, the one fading (left)
    std::array<Voice, 2> m_groundR;             ///< and their right halves: their own grains, the same note
    int                  m_groundNote = -1;     ///< the ground's note, -1 none
    double               m_groundHeld = 0.0;    ///< seconds since the ground last moved
    double               m_subPhase = 0.0;      ///< the sub's phase, 0 .. 1
    double               m_subHz = 0.0;         ///< its frequency, glided (0: not yet)
    float                m_subLevel = 0.0f;     ///< its envelope (the ground's)
    float                m_subDuck = 1.0f;      ///< the dip a pedal's sub changes its tone in, 1 at rest
    bool                 m_groundPedal = true;  ///< setGroundPedal()
    float                m_groundPow = 0.0f;    ///< the ground bus's power, followed (its leveler)
    float                m_groundGain = 0.0f;   ///< the leveler's gain at the last block's end
    Svf                  m_groundLp[4];         ///< the ground's low pass: two stages, left and right
    Svf                  m_groundHarm[8];       ///< its harmonics' band: two high, two low passes; left, right
    Svf                  m_groundNotch[2];      ///< and their notch on the fifth harmonic, left and right
    BandMeter            m_groundMeter[2];      ///< its fundamental's bass band (56-141 Hz), left and right
    float                m_groundHarmPow = 0.0f;    ///< the harmonics' power, followed (their own leveler)
    float                m_groundHarmGain = 0.0f;   ///< and its gain at the last block's end
    float                m_groundLpHz = 0.0f;   ///< its corner, glided
    // Spread (27.11.2026, PLAN_MOTION M15): the ground's fifth and octave, two sines in 100 .. 215 Hz
    float  m_spreadShare[2] = {};                     ///< the fifth's and the octave's share of the ground's power
    float  m_spreadAmp[3] = { 1.0f, 0.0f, 0.0f };     ///< amplitudes of root, fifth, octave at the last block's end
    double m_spreadPhase[2] = {};                     ///< the fifth's and the octave's phase, 0 .. 1
    float  m_spreadPeak = 0.0f;                       ///< the sines' amplitude at the last block's end (ramped)
    double m_spreadHz[2] = {};                        ///< their frequencies, glided (0: not yet)
    double m_spreadTime = 0.0;                        ///< seconds the spread has run, for its slow wanders
    FloorMatch           m_floorMatch;          ///< sets the floor's two levels by what the rest holds
    std::vector<float>   m_floorBuf[6];         ///< ground L R, sub L R, the floor out L R

    // the bed, the leveler, the tamed highs (13.11.2026)
    std::array<Voice, BedVoices> m_bed;                  ///< the bed's voices

    // the figures (Phase 7.5, Empyrean's of 11.11.2026): the near tones
    /** @brief A figure: a short motif on a loop of its own length. */
    struct Figure
    {
        int                            m_count = 0;     ///< its notes (0: not composed)
        int                            m_most = 0;      ///< the Notes knob it was composed with
        int                            m_centre = 60;   ///< the register it was composed in
        std::array<int, FigureNotes>   m_note{};        ///< their pitches, MIDI
        std::array<float, FigureNotes> m_vel{};         ///< their strengths, 0 .. 1
        std::array<float, FigureNotes> m_at{};          ///< where each begins, in paces from the loop's start
        double                         m_clock = 0.0;   ///< seconds into its loop
        double                         m_wait = 0.0;    ///< seconds before it enters
        int                            m_next = 0;      ///< its next note
        float                          m_pan = 0.0f;    ///< where it stands
    };
    /** @brief A figure's note sounding until it is let go. */
    struct FigureHeld
    {
        int   m_note = -1;     ///< MIDI, -1 none
        float m_left = 0.0f;   ///< seconds until it is let go
        float m_hold = 0.0f;   ///< seconds it is held for in all (figureHold)
    };
    /** @brief A figure's note let go (Empyrean d9c2fc3): its pitch is still heard until it has fallen 22 dB. */
    struct FigureGone
    {
        int   m_note = -1;     ///< MIDI, -1 none
        float m_left = 0.0f;   ///< seconds until it is 22 dB down (FigureRing of the Figure Release it was let go with)
    };
    std::array<Figure, MaxFigures>  m_figs;                 ///< the figures
    std::array<FigureHeld, 12>      m_figHeld;              ///< their notes held
    std::array<FigureGone, 16>      m_figGone;              ///< their notes ringing out (figureSounds)
    void letFigureGo( FigureHeld &h, const std::function<void( int )> &off );
    std::array<Voice, FigureVoices> m_figVoices;            ///< the voices that play them, near
    int                             m_figActive = 0;        ///< how many play (0: none composed)
    float                           m_figMatch = 1.0f;      ///< the chord's voices together (their power's root)
    Rng                             m_figRng;               ///< their dice, from the seed alone
    Rng                             m_bedRng;               ///< the bed's dice, from the seed alone (01.12.2026)
    std::atomic<int>                m_figPlayed{ 0 };       ///< notes they played since prepare
    std::atomic<int>                m_figClash{ 0 };        ///< of them, the ones that rubbed against a conductor's
    std::atomic<int>                m_figTones{ 0 };        ///< of them, the ones on a conductor's note
    std::atomic<int>                m_figMoved{ 0 };        ///< notes moved off a pitch a figure still sounded
    std::atomic<int>                m_figLeft{ 0 };         ///< notes left out because nothing near was free
    std::atomic<int>                m_arriveMask{ 15 };     ///< the arrival repairs (setArriveMask): all four
    // the near events (26.11.2026, Noctuary's Near.h): a Phrase or a Sequence on the figure voices
    NearEvents                   m_near;                  ///< the scheduler
    NearParams                   m_np;                    ///< its settings, this block's
    std::atomic<int>             m_nearEventsView{ 0 };   ///< events begun since prepare (nearEvents())
    std::atomic<int>             m_nearNotes{ 0 };        ///< notes begun since prepare (nearNotes())
    bool                         m_nearHolds = false;     ///< it asked the conductors to hold (so it lets them go once)
    GrainLeveler                 m_leveler;              ///< the grains' level toward its long average (Leveler.h)
    float                        m_levGain = 1.0f;       ///< the leveler's gain at the last block's end
    // the voice filter (plan I phase 2, 04.12.2026): Noctuary's, on the near, far and clear buses
    std::unique_ptr<VoiceFilterBank> m_vf;              ///< one filter per bus pair (made by prepare)
    // the clock (plan I phase 3)
    std::atomic<double>       m_hostBpm{ 0.0 };       ///< the host's tempo, 0 unknown
    std::atomic<double>       m_hostPpq{ -1.0 };      ///< its position at m_hostStamp, quarter notes; negative unknown
    std::atomic<std::int64_t> m_hostStamp{ -1 };      ///< the timeline sample that position belongs to
    std::atomic<bool>         m_hostPlaying{ false }; ///< it plays
    std::atomic<double>       m_clockView{ 0.0 };     ///< m_clockBeats for the panel
    double                    m_clockBeats = 0.0;     ///< the clock: beats since prepare (or the host's position)
    float                     m_clockBpm = 90.0f;     ///< its tempo this block
    bool                      m_noteStarted = false;  ///< a voice began since the last modulate (Retrigger)
    // the tuning (plan I phase 4)
    double m_refA4 = ConcertA;           ///< A4
    bool   m_snapKeys = true;         ///< the keys snap to the scale's degrees
    float  m_purity = 1.0f;           ///< 0 twelve equal steps .. 1 the scale's ratios
    double m_pitchMul = 1.0;          ///< the transposition and the tide, a factor on every pitch
    double m_transposeCur = 0.0;      ///< the transposition, octaves, glided toward Transpose's
    float  m_tideWalk = 0.0f;         ///< the tide's slow walk
    Rng    m_tideRng;                 ///< its dice (nobody else's)
    int    m_lastNote[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };   ///< per source, its last note (Portamento)
    // the hands (plan I phase 5)
    float m_chanBend[17] = {};      ///< with MPE, each channel's bend, -1 .. 1 (a note begun on it takes it)
    float m_chanPress[17] = {};     ///< each channel's pressure
    float m_chanSlide[17] = {};     ///< each channel's slide
    float m_globalBend = 0.0f;      ///< the wheel (without MPE any channel's; with it the master channel's)
    float m_globalPress = 0.0f;     ///< pressure, the same
    float m_globalSlide = 0.0f;     ///< the slide, the same
    // Morph A - B (plan I phase 6)
    std::mutex                        m_slotLock;                   ///< guards m_pendingSlots
    MorphState                        m_pendingSlots[2];            ///< the slots as set (setMorphSlot)
    std::atomic<int>                  m_slotVersion{ 0 };           ///< bumped by setMorphSlot
    int                               m_slotSeen = 0;               ///< the version the render thread took
    std::atomic<bool>                 m_slotSet[2];                 ///< a slot holds a sound
    MorphState                        m_slots[2];                   ///< the render thread's copies
    MorphState                        m_abOut;                      ///< their blend this block
    bool                              m_abWas = false;              ///< A - B played in the last block
    bool                              m_abNow = false;              ///< it plays in this one (modulate takes its rows)
    std::array<std::atomic<float>, 4> m_abCorpus;   ///< the blend's palette, clips, draw, near colour; -1 none
    ModRow                            m_rowsUsed[MorphRows] = {};   ///< the rows the matrix played last (a glide's start)
    bool                             m_vfWas = false;   ///< it was in during the last block
    float                            m_vfDrift = 0.0f;  ///< its cutoff's slow walk
    Rng                              m_vfRng;           ///< that walk's dice (nobody else's)
    Svf    m_tameSplit[4];         ///< the tamer's measures: high passes at 1425 and 5700 Hz, L and R
    double m_tamePow[3] = {};      ///< the mix's power, over 1425 and over 5700 Hz, followed
    float  m_tameCut[2] = {};      ///< the two shelves' cuts, dB, gliding
    float  m_shelfLp[2][2] = {};   ///< the shelves' one-pole low passes, left and right

    // grains
    std::vector<GrainRequest>                 m_requests;     ///< this block's births
    std::vector<GrainDot>                     m_born;         ///< and what they are, for the panel
    std::atomic<bool>                         m_pathChoice{ true };       ///< setPathChoice()
    std::atomic<float>                        m_pathDice{ StrandPathDice };   ///< setPathDice()
    std::vector<StrandChoice>                *m_strandLog = nullptr;      ///< logStrands()
    std::vector<std::pair<size_t, StrandChoice>> m_strandsBorn;           ///< this block's, with their request (the log)
    std::priority_queue<int, std::vector<int>, std::greater<int>> m_free;   ///< free slots, lowest first
    std::priority_queue<Life>                 m_lives;        ///< live grains by end
    std::vector<std::uint8_t>                 m_used;         ///< per slot: in use
    int                                       m_highWater = 0;   ///< one past the highest slot in use
    std::atomic<int>                          m_genLive[2];   ///< live grains per generation
    std::vector<float>                        m_gpuOut;       ///< the GPU's four channels
    std::atomic<int>                          m_dropped{ 0 }; ///< births dropped
    std::atomic<int>                          m_liveView{ 0 };   ///< grains alive, for the panel
    std::atomic<float>                        m_birthRate{ 0.0f };   ///< births per second, smoothed
    std::atomic<float>                        m_gpuMs{ 0.0f };       ///< GPU ms per block, smoothed

    // the cast (27.11.2026, PLAN_MOTION M1-M3)
    /** @brief A guest's place: the preset in it and what its clips are. */
    struct GuestPlace
    {
        CastGuest     m_guest;            ///< the guest
        std::uint32_t m_hash = 0;         ///< its corpus key's hash, 0: the place is empty
        std::string   m_key;              ///< its corpus key
        int           m_palette = 0;      ///< its palette
        int           m_clips = 0;        ///< its clips (GuestClips at most)
        int           m_seed = 0;         ///< its draw
    };
    CastDirector                     m_cast;                         ///< who plays which note
    std::mutex                       m_castMutex;                    ///< guards m_castPending
    std::vector<CastGuest>           m_castPending;                  ///< a pool set, not taken yet
    std::atomic<bool>                m_castDirty{ false };           ///< m_castPending waits
    std::atomic<int>                 m_castForce{ -1 };              ///< forceCast()
    std::atomic<int>                 m_castTrimmed{ 0 };             ///< castTrimmed()
    std::array<GuestPlace, MaxGuests> m_placeWant;                   ///< the places as the pool asks (render thread)
    std::array<GuestPlace, MaxGuests> m_place;                       ///< the places as they play (render thread)
    mutable std::mutex               m_castNameMutex;                ///< guards m_castNames
    std::array<std::string, MaxGuests> m_castNames;                  ///< the places' presets, for castName()
    std::array<ParamValues, MaxGuests> m_castCur;                    ///< per place: this block's values with its grain
    std::array<float, MaxGuests>     m_castGain{};                   ///< per place: its notes' gain
    std::array<std::atomic<std::uint32_t>, 2 * MaxGuests> m_genGuest{};   ///< per generation and place: its guest's hash
    std::array<std::atomic<int>, 2 * MaxGuests> m_genGuestLo{};      ///< ... its first unit
    std::array<std::atomic<int>, 2 * MaxGuests> m_genGuestHi{};      ///< ... one past its last
    std::atomic<int>                 m_homeHi[2] = { 0, 0 };         ///< per generation: one past home's last unit
                                                                     ///< where guests follow (0: no guests)
    std::array<GuestPlace, MaxGuests> m_wantGuests;                  ///< the places the corpus asked for has (loader)
    std::atomic<int>                 m_castChanges{ 0 };             ///< casts made for new pieces, for stats()
    std::atomic<int>                 m_castView{ 0 };                ///< sound A x 16 + sound B, for stats()
    std::atomic<int>                 m_picHead{ 0 };      ///< castPicture(): the grade + 1, Cast on, seats, packed
    std::atomic<int>                 m_picPiece{ 0 };     ///< castPicture(): the piece
    std::atomic<float>               m_picPhase{ 0.0f };  ///< castPicture(): its phase
    std::atomic<float>               m_picArc{ 0.0f };    ///< castPicture(): its form's height
    std::atomic<int>                 m_picCount{ 0 };     ///< castPicture(): notes
    std::array<std::atomic<std::uint32_t>, CastPicture::MaxNotes> m_picNotes{};   ///< castPicture(): packed notes
    /** @brief Publishes castPicture()'s values (render thread, at a block's start). */
    void publishCastPicture();
    Rng                              m_varyRng;                      ///< Vary's dice (nobody else's; none drawn at 0)

    // the corpus
    std::thread                    m_loader;                   ///< the loader thread
    mutable std::mutex             m_loadMutex;                ///< guards the fields the loader shares
    std::condition_variable        m_loadCv;                   ///< wakes the loader
    bool                           m_loaderQuit = false;       ///< the loader should end
    std::string                    m_wantKey;                  ///< the corpus asked for
    int                            m_wantPalette = 0;          ///< its palette
    int                            m_wantClips = 0;            ///< its clip count
    int                            m_wantSeed = 0;             ///< its draw
    int                               m_wantColour = 0;           ///< its near colour (26.11.2026; NearColourNames)
    std::vector<std::string>       m_own;                      ///< the player's recordings (setRecordings), none: the palette
    std::vector<std::string>       m_wantOwn;                  ///< and those of the corpus asked for
    std::atomic<int>               m_ownVersion{ 0 };          ///< counts setRecordings(); 0 while there are none
    int                            m_ownCount = 0;             ///< what it counts with
    std::atomic<int>                  m_nearLo[2] = { 0, 0 };     ///< per generation: the near colour's first unit ...
    std::atomic<int>                  m_nearHi[2] = { 0, 0 };     ///< ... and one past its last (none: equal)
    std::string                    m_loadingKey;               ///< the corpus being read
    std::string                    m_readyKey;                 ///< the corpus playing
    std::atomic<int>               m_currentGen{ -1 };         ///< the generation births choose from, -1 none
    std::atomic<int>               m_readyGen{ -1 };           ///< a generation the loader has filled
    CorpusProgress                 m_progress;                 ///< the load under way
    std::shared_ptr<const CorpusData> m_corpusInfo;            ///< the playing corpus without its audio
    std::atomic<std::uint64_t>     m_corpusVersion{ 0 };       ///< counts corpora
    std::string                    m_library;                  ///< where the library is
    bool                           m_external = false;         ///< useCorpus() replaced the palette
    // what the last load could not have (25.12.2026, for corpusStatus(); under m_loadMutex)
    std::string                    m_playName;                 ///< the palette playing, by name
    std::string                    m_failName;                 ///< the one asked for that did not come, "" all well
    std::string                    m_failWhy;                  ///< and why
    std::map<std::string, std::shared_ptr<const CorpusData>> m_parts;   ///< parts kept from loads before, by key
                                                                       ///< (the loader thread's alone)
    std::string                    m_partsLibrary;             ///< the library they were read from
    std::vector<char>              m_there;                    ///< loader: the catalogue's clips it holds (clipsThere)
    std::string                    m_thereStamp;               ///< loader: the library, and its folders' times, then
    std::atomic<int>               m_partClipsRead{ 0 };       ///< corpusClipsRead()
    std::atomic<bool>              m_loaderWaits{ false };     ///< the loader waits for grains of the old corpus to end
    // who has the card (25.12.2026): release() used to free it while the loader copied a palette onto it, and a load
    // that ended during prepare() counted as the new device's
    std::atomic<std::uint32_t>    m_device{ 0 };              ///< counts the devices opened and let go: what a load
                                                              ///< of an earlier one ends with is thrown away
    bool                          m_deviceOpen = false;       ///< the loader may work for it (under m_loadMutex)
    bool                          m_onCard = false;           ///< a corpus is going up (under m_loadMutex)
    std::atomic<bool>             m_cardOff{ true };          ///< the upload under way should stop
    int                               m_wantRoom = -1;    ///< the room's impulse asked for, -1 none (under m_loadMutex)
    int                               m_readyRoom = -1;   ///< the one loaded (under m_loadMutex)
    std::mutex                        m_roomMutex;        ///< prepare() and the loader's setImpulse, one at a time

    // modulation
    Modulators                                    m_mods;                 ///< the sources
    ModRow              m_rows[MorphRows];       ///< the matrix (a blend's may hold more than ModRows)
    ModRow              m_fromRows[MorphRows];   ///< the matrix a glide leaves
    std::atomic<double> m_glideAsk{ -1.0 };      ///< beginGlide's seconds, -1 none
    std::atomic<float>  m_glideView{ 1.0f };     ///< the glide's position, for the panel
    ParamValues         m_glideFrom;             ///< the sound a glide leaves (before the matrix)
    ParamValues         m_base;                  ///< the last block's sound before the matrix
    bool                m_baseValid = false;     ///< m_base holds a block's sound
    float               m_glideT = 1.0f;         ///< 0 .. 1 of the glide, 1 none
    float               m_glideRate = 0.0f;      ///< its share a second
    int                 m_prevGen = -1;          ///< the corpus a fade leaves, -1 none
    float               m_genFade = 1.0f;        ///< 0 .. 1 of the births that choose the new one
    float               m_genFadeRate = 0.0f;    ///< its share a second
    mutable std::mutex                            m_modMutex;             ///< guards m_modPending and m_modText
    std::string                                   m_modPending;           ///< rows set, not taken yet
    std::string                                   m_modText;              ///< the rows in force, as text
    std::atomic<bool>                             m_modDirty{ false };    ///< m_modPending waits
    std::atomic<float>                            m_wheel{ 0.0f };        ///< the mod wheel
    std::atomic<float>                            m_pressure{ 0.0f };     ///< channel pressure
    float                                         m_lastVelocity = 0.0f;  ///< the last note's velocity
    bool                                          m_phraseStart = false;  ///< a note arrived into silence
    bool                                          m_chordChanged = false; ///< the chord changed
    std::uint32_t                                 m_chordHash = 0;        ///< the chord's hash
    float                                         m_heardDb = -120.0f;    ///< the last block's level
    float                                         m_heardBright = 0.0f;   ///< and its share above 2 kHz
    float                                         m_heardLp = 0.0f;       ///< the brightness split's low pass
    float              m_heardFar = 0.5f;        ///< the far plane's share of the grains' power, the last block
    float              m_heardCentroid = 0.0f;   ///< the energy's centre heard, 0 .. 1
    float              m_heardFlux = 0.0f;       ///< the change heard, 0 .. 1
    std::vector<float> m_specRing;               ///< the output's last SpecN samples (mono), for the two above
    int                m_specPos = 0;            ///< where the ring is written
    std::vector<float> m_specPrev;               ///< the last frame's magnitudes
    std::vector<float> m_specRe;                 ///< a frame's real parts
    std::vector<float> m_specIm;                 ///< and imaginary
    RealFft            m_specFft{ 1024 };        ///< their transform
    float              m_roughness = 0.0f;       ///< the chord's roughness, 0 .. 1
    int                m_roughTick = 0;          ///< blocks until it is found again
    float              m_randomNote = 0.0f;      ///< the last note's draw, -1 .. 1
    bool               m_dropFell = false;       ///< a drop fell in this block
    double             m_sunTime = 0.0;          ///< the night's clock, seconds since 1970 (UTC)
    double             m_latitude = 45.0;        ///< where the instrument is, degrees north
    double             m_longitude = 0.0;        ///< and east
    float              m_night = 0.0f;           ///< the night there, 0 .. 1
    int                m_nightTick = 0;          ///< blocks until the sun is looked at again
    std::array<std::atomic<float>, NumParams>     m_played;               ///< every parameter as played, normalised
    std::array<std::atomic<float>, NumModSources> m_sourceView;           ///< every source, for the panel

    static constexpr int ResBuses = 6;   ///< near, far and (Phase 7.3) the near voices' clear bus, L and R each
    /** @brief One resonator: a band pass on one harmonic of one voice, on the grain buses. */
    struct Resonator
    {
        int   m_note = -1;        ///< the voice's note it is tuned to, -1 idle
        float m_hz = 0.0f;        ///< its frequency
        float m_q = 0.0f;         ///< its Q
        float m_b0 = 0.0f;        ///< band pass: b0 (b2 = -b0, b1 = 0)
        float m_a1 = 0.0f;        ///< feedback 1
        float m_a2 = 0.0f;        ///< feedback 2
        float m_x1[ResBuses] = {};   ///< per bus: the last input
        float m_x2[ResBuses] = {};   ///< the one before
        float m_y1[ResBuses] = {};   ///< the last output
        float m_y2[ResBuses] = {};   ///< the one before
        float m_gain = 0.0f;      ///< its level now
    };
    Resonator          m_res[MaxVoices][3];    ///< three harmonics per voice
    std::vector<float> m_resOut[ResBuses];     ///< the resonators' sum per bus
    float              m_resIn = 0.0f;         ///< the dry power, smoothed
    float              m_resPow = 0.0f;        ///< the resonated power, smoothed
    float              m_resMix = 0.0f;        ///< the mix in force, glided
    float              m_resGain = 0.0f;       ///< the resonated sum's make-up at the last block's end (ramped)

    // effects
    Reverb             m_hall;                 ///< the hall the far grains go into
    StereoDelay        m_echo;                 ///< the echo
    Reverb             m_nearRev;              ///< the near plane's small reverb
    EarlyRoom          m_early;                ///< the near plane's early reflections
    LongLoop           m_loop;                 ///< the long loop
    Diffuser           m_diffuser;             ///< the far plane's swell before the hall
    Unmask             m_unmask;               ///< the hall stepping aside for the near plane
    Svf                m_farLp[2];             ///< Far Low Cut's low pass, left and right
    MidSide            m_midSide;              ///< bass mono and width
    ImageMatch         m_image;                ///< the width per band
    /** @brief The balance's ranges, dB of the whole (where they come from: prepare()): the lower edges. */
    static constexpr float BalanceLo[BalanceMatch::Bands] = { -26.0f, -6.6f, -4.3f, -10.8f, -25.1f, -40.0f };
    /** @brief And the upper ones. */
    static constexpr float BalanceHi[BalanceMatch::Bands] = { -14.0f, -5.1f, -1.8f, -4.9f, -20.9f, -38.0f };
    BalanceMatch       m_balance;              ///< the tonal balance
    TruePeakLimiter    m_limiter;              ///< the ceiling
    /// The mids taken down after the tonal balance (29.11.2026, as Noctuary's): a bell at 775 Hz, Q 1.1, -3 dB times
    /// Balance. By ear its mids carried 47 .. 50 % of the loudness (Choir Psalm, Haze Drone) against Robert Rich's 44 %: the milder of Noctuary's two (hoerprobe2911 B).
    ToneEq             m_midDip;
    ToneEq::State      m_midDipState;           ///< its filters' memory
    PieceTone          m_pieceTone;             ///< the piece's light and width on the whole mix (31.12.2026)
    float              m_midDipDb = 1.0f;       ///< its gain now (1: not set yet)
    // The Subsonic (29.11.2026, Noctuary's): a fourth-order Butterworth high-pass at 25 Hz, two second-order stages
    Svf                m_subHpL[2];             ///< its two stages, left
    Svf                m_subHpR[2];             ///< its two stages, right
    std::vector<float> m_fx[12];    ///< near L R, far L R, wet L R, dry near L R, far low L R, all grains L R
    std::vector<float> m_fx2[10];   ///< blur L R, room in L R, room out L R, feedback in L R, hall L R
    float              m_prevLoopMix = 0.0f;   ///< the long loop's mix of the last block
    float              m_master = 1.0f;        ///< the master gain, glided
    float              m_dc[4] = {};           ///< the output's DC blocker: last in and out, left and right

    // the rest of Noctuary's chain (13.11.2026)
    Nebula             m_blur;                  ///< the near plane's spectral smear
    float              m_blurMix = 0.0f;        ///< its mix at the last block's end
    ChordMask          m_farMask;               ///< the far plane held to the chord's partials (Phase 7.2)
    ChordMask          m_sendMask;              ///< the near grains' send to the hall, likewise
    std::vector<float> m_maskHz;                ///< the partials the masks are told, ChordMask::MaxPartials
    int                m_dropNote = -1;         ///< the last drop's note (the masks hear it while it sounds)
    double             m_dropLeft = 0.0;        ///< samples it still sounds
    Ensemble           m_ensemble;              ///< the near plane's chorus
    StereoDelay        m_echo2;                 ///< the second delay, in series
    float              m_prevEcho[4] = {};      ///< the delays' mix and to-far at the last block's end
    HaasBand           m_haas;                  ///< the near plane's Haas band
    Oversampler4       m_airOs[2];              ///< the air's saturation ahead of the hall, four times the rate
    bool               m_airOn = false;         ///< it ran the last block
    Rng                m_auxRng;                ///< the drifts' dice (the grains' stay untouched)
    Sky                m_sky;                   ///< four sounds of space (02.12.2026, Sky.h), on their own dice
    Drifter            m_rotDrift;              ///< the far plane's turning
    Drifter            m_comodDrift;            ///< its breathing
    Drifter            m_tapeWow;               ///< the feedback tape's wow
    Svf                m_envBell;               ///< Envelop's bell on the far side
    Svf                m_farMidHp[2];           ///< Mid Low Cut's high pass on the far middle (one used, one spare)
    Convolver          m_room;                  ///< the convolution room
    Unmask             m_roomUnmask;            ///< the room stepping aside for the near plane
    std::vector<float> m_roomDelay[2];          ///< its pre-delay ring, left and right
    int                m_roomDelayMask = 0;     ///< ring length - 1
    int                m_roomDelayW = 0;        ///< where the ring is written
    float              m_roomLevelCur = 0.0f;   ///< its level, glided
    long               m_roomTailLeft = 0;      ///< samples its tail still sounds after the level went to 0
    float              m_roomLp[2] = {};        ///< its tail cut, left and right
    float              m_roomHp[4] = {};        ///< its low cut (two one-poles), left and right
    std::vector<float> m_fbRing[2];             ///< the feedback loop's ring, left and right
    int                m_fbMask = 0;            ///< ring length - 1
    int                m_fbW = 0;               ///< where the ring is written
    float              m_fbLp[2] = {};          ///< the loop's tone, left and right
    float              m_fbHp[4] = {};          ///< its DC blocker: last in and out, left and right
    float              m_fbEnv = 0.0f;          ///< the mix's level, followed (the loop's throttle)
    float              m_fbReg = 1.0f;          ///< the throttle at the last block's end
    double             m_fbFlutter = 0.0;       ///< the tape's flutter phase
    bool               m_fbWas = false;         ///< the loop ran the last block
    Oversampler4       m_fbOs[2];               ///< the loop's saturation, four times the rate
    Patina             m_patina;                ///< the master's age
    float              m_patinaDc[4] = {};      ///< the DC blocker ahead of it
    float              m_floorPeak = 0.0f;      ///< the floor's ceiling: its peak, held
    float              m_floorLim = 1.0f;       ///< and its gain
    /** @var std::atomic\<unsigned\> m_layerMute
     *  @brief The layers' mixer (setLayerMix): the muted layers as bits; m_layerSolo the soloed ones. Written from any
     *         thread, read once per GPU block (renderBlock). */
    std::atomic<unsigned> m_layerMute{ 0u }, m_layerSolo{ 0u };   ///< m_layerSolo: the soloed layers as bits
    /// each layer's gain from the mixer at the end of this GPU block (m_layerFrom: at its start); both all ones at rest
    float m_layerGain[NumLayers] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    float m_layerFrom[NumLayers] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };   ///< at the block's start
    std::atomic<float> m_layerView[NumLayers] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };   ///< layerGain()
    std::vector<float> m_skyBuf[4];   ///< the sky alone while the mixer fades it (near L R, far L R)

    // what sounds, for a visualiser (25.12.2026, ScoreNotes.h)
    static constexpr int ScoreDrops = 4;   ///< drops told about at once
    /** @brief A note as scoreNotes() shows it, written once a block. */
    struct ScoreView
    {
        std::atomic<float>         m_hz{ 0.0f };     ///< its pitch, 0 silent
        std::atomic<float>         m_gain{ 0.0f };   ///< how loud
        std::atomic<std::uint32_t> m_born{ 0 };      ///< which of its slot's notes
        std::atomic<int>           m_layer{ 0 };     ///< its LayerE
        std::atomic<int>           m_kind{ 1 };      ///< a figure's: Voice::m_kind
    };
    /** @brief A drop that sounds. */
    struct ScoreDrop
    {
        float         m_hz = 0.0f;     ///< its pitch
        float         m_gain = 0.0f;   ///< its level
        std::int64_t  m_from = 0;      ///< the timeline sample it began at
        std::int64_t  m_to = 0;        ///< ... and ends at
        std::uint32_t m_born = 0;      ///< its number
    };
    void scoreStep( int n );
    std::atomic<bool> m_scoreOn{ false };        ///< a visualiser listens (setScoreMeters)
    ScoreMeter        m_scoreGrains;             ///< all the grains but the floor's
    ScoreMeter        m_scoreFloor;              ///< the floor
    ScoreMeter        m_scoreSky;                ///< the sky
    std::vector<float> m_scoreWas[4];            ///< the planes before a part joined them (near, far; left, right)
    std::atomic<float> m_scoreGroundHz{ 0.0f };   ///< the floor's pitch, 0 none
    ScoreDrop         m_scoreDrops[ScoreDrops];  ///< the last drops
    std::uint32_t     m_scoreDropCount = 0;      ///< drops so far
    ScoreView         m_scoreView[MaxVoices + FigureVoices + BedVoices + ScoreDrops];   ///< the notes
    /**
     * @param[in] first  the first layer
     * @param[in] last   one past the last
     * @return whether the layers first .. last-1 stand at one through this block
     */
    bool layersAtOne( int first, int last ) const;

    // the panel's grains
    mutable std::mutex     m_dotMutex;         ///< guards m_dots
    std::vector<GrainDot>  m_dots;             ///< the last grains born (a ring)
    size_t                 m_dotHead = 0;      ///< where the next is written
    std::atomic<double>    m_nowView{ 0.0 };   ///< the timeline's time, seconds
};

}   // namespace granular
