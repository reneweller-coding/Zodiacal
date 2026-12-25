/**
 * @file Grains.h
 * @brief The GPU half of the instrument: the corpus in video memory, the choice of every grain from it, and up to
 *        a quarter of a million grains summed per block.
 *
 * Per block the host sends requests -- each a grain to be born: what it should fit (a pitch-class template, a
 * register, a brightness, a noisiness, an onset), how freely it may be chosen (the temperature), its length, place
 * and window -- and the GPU, in three kernels on one stream:
 *
 *   1. chooses: one thread block per request scans the units of the corpus (all of them, or an even sample of at
 *      most SearchCap -- fewer when a block has many births: a few million units a block in all), scores every unit at every transposition the request allows (the circular correlation of the
 *      unit's chroma with the template, the brightness after the transposition, the noisiness, the onset), adds
 *      Gumbel noise of the request's temperature -- a draw from the softmax, not always the best -- and writes the
 *      winner into the grain's slot. A request that follows its voice's last grain skips the search and reads on in
 *      the same clip instead (the scan of classic granular synthesis). The followers run in a second launch,
 *      after the choices, and only read their voice's anchor -- the one chosen grain per voice and block the host
 *      marks REQ_ANCHOR --, so the result never depends on the order the GPU runs the blocks in;
 *   2. renders: a thread block per 64 slots, a thread per sample; each sums its 64 grains (16-bit stereo, linearly
 *      interpolated, windowed, panned, near and far) and writes its block's partial sum;
 *   3. sums the partial sums into the four output channels (near L, R, far L, R).
 *
 * The host decides which slot a grain takes and when it is free again (the lengths are known), so nothing is read
 * back but the output and, per request, what was chosen (for the panel).
 *
 * The corpus lives twice (generations 0 and 1): a new palette is uploaded into the one no grain reads while the
 * other plays on, and new grains move to it once it is there.
 * @author Rene Weller
 */
#pragma once

#include "granular/Corpus.h"
#include "granular/Constants.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace granular
{

constexpr int GrainsPerBlock = 64;     ///< slots one render block sums
constexpr int SearchCap = 65536;       ///< units one request scores at most (an even sample of a larger corpus)
constexpr int OutChannels = 8;         ///< near L, near R, far L, far R, floor L, floor R, clear L, clear R
/// The layers' mixer (18.12.2026, as in Noctuary 1296098): a grain carries its layer in bits 8 .. 11 of its request's
/// m_bus (GrainRequest::m_bus), and render() may scale each layer's grains by a gain ramped across the block
constexpr int GrainGroups = 8;
constexpr int GrainGroupShift = 8;     ///< where the layer stands in m_bus (its low byte is the bus)

/** @brief How the GPU half is laid out; fixed while it is open. */
struct GrainConfig
{
    double sampleRate = DefaultSampleRate;      ///< the engine's rate
    int    blockSize = 128;           ///< samples per block, a power of two, 32 .. 256
    int    maxGrains = 262144;        ///< slots
    int    maxRequests = 2048;        ///< births per block at most
    int    maxStreams = 64;           ///< voices whose last grain is remembered (for the scan)
    size_t corpusBytes = 768u << 20;  ///< bytes of audio per generation
    bool   spinWait = false;          ///< spin while the GPU works instead of sleeping on an event
};

/** @brief A request's flags. */
enum RequestFlagE : std::int32_t
{
    REQ_FOLLOW = 1,     ///< read on from the voice's last grain instead of choosing anew
    REQ_REVERSE = 2,    ///< play the grain backwards
    REQ_OCTAVE = 4,     ///< move the grain into the register of m_centre
    REQ_ANCHOR = 8,     ///< a chosen grain that its voice's followers read on from (one per voice and block)
    REQ_ALIGN = 16,     ///< start where the source's partial at m_alignHz (or an octave of it) has the voice's
                        ///< running phase m_alignPhase (the cloud, 30.11.2026)
    REQ_STRAND = 32,    ///< a strand's grain (30.11.2026): m_stream is the strand's; chosen, it starts the strand there;
                        ///< following, it reads on where the strand's last grain goes on best (WSOLA, see m_hop)
    REQ_PATH = 64,      ///< a strand's choice is weighed over the whole stretch it will read (25.12.2026): m_scan is
                        ///< then the seconds of the clip it moves on by over its life, m_hop the share of its life that
                        ///< is over when it begins
};

/** @brief A grain to be born (uploaded per block; 176 bytes). */
struct GrainRequest
{
    float         m_template[12];   ///< the pitch classes it should fit, C first (all 0: anything fits)
    float         m_centre;         ///< the MIDI note it should sound near (REQ_OCTAVE)
    float         m_harmony;        ///< how much the template counts
    float         m_shift;          ///< semitones it may be transposed to fit
    float         m_bright;         ///< the brightness wanted, 0 .. 1
    float         m_noise;          ///< the noisiness wanted, 0 .. 1
    float         m_onset;          ///< the onset wanted, 0 .. 1
    float         m_onsetWeight;    ///< how much the onset counts
    float         m_focus;          ///< how much brightness and noisiness count
    float         m_temperature;    ///< the Gumbel noise's scale: 0 the best, larger any
    float         m_cents;          ///< cents added to the transposition (detune, tuning, the swarm)
    float         m_length;         ///< its length, samples
    float         m_gainL;          ///< left gain (pan and level)
    float         m_gainR;          ///< right gain
    float         m_far;            ///< the share that goes far (into the hall)
    float         m_shape;          ///< the window's lean, -1 .. 1
    float         m_flat;           ///< the window's plateau, 0 .. 1
    float         m_sourceWidth;    ///< how much of the clip's own stereo it keeps
    float         m_scan;           ///< REQ_FOLLOW: seconds of the clip to move on from the voice's anchor (REQ_PATH:
                                    ///< the whole way)
    float         m_spray;          ///< seconds of jitter round where it is read
    std::int32_t  m_slot;           ///< the slot it takes
    std::int32_t  m_stream;         ///< its voice (for REQ_FOLLOW)
    std::int32_t  m_onsetSample;    ///< the sample of the block it starts on
    std::int32_t  m_flags;          ///< RequestFlagE
    std::uint32_t m_seed;           ///< its dice
    std::int32_t  m_bus;            ///< 0 the near and far buses (by m_far), 1 the floor's (the ground voice), 2 a near
                                    ///< voice's: its near share on the clear bus (Phase 7.3), its far share far;
                                    ///< bits 8 .. 11 its layer for the mixer (GrainGroupShift), 0 .. GrainGroups-1
    std::int32_t  m_gen;           ///< the generation it chooses from (12.11.2026: a glide fades between two)
    std::int32_t  m_unitLo;         ///< the first unit it may choose from (26.11.2026: the near events' colour) ...
    std::int32_t  m_unitHi;         ///< ... and one past the last; m_unitHi <= m_unitLo: every unit
    float         m_alignHz;        ///< REQ_ALIGN: its voice's pitch as heard (the note, its tuning and swarm), Hz
    float         m_alignPhase;     ///< REQ_ALIGN: the voice's running phase of m_alignHz at the onset, cycles
                                    ///< modulo eight (three octaves down still know where they are)
    float         m_alignOverlap;   ///< REQ_ALIGN: how many of the voice's grains overlap (their level in phase);
                                    ///< REQ_PATH: what the dice count among the stretches (StrandPathDice)
    float         m_hop;            ///< REQ_STRAND following: samples since its strand's last grain began; m_alignHz
                                    ///< then holds its voice's pitch (the span it may move by to fit)
};
static_assert( sizeof( GrainRequest ) == 176, "one request is 176 bytes" );

/** @brief The dice among the 256 stretches a strand may read against the dice among the places (25.12.2026): the
 *         stretches' costs lie further apart, and the smaller this is, the fewer of a palette's clips are heard. Eight
 *         held, tonal presets rendered for a minute each, against the choice until 1.0.1: at 3 the strands come from
 *         0.66 as many clips (the effective number), at 6 from 0.75, at 10 from 0.81; but at 10 1.6 % of them read past
 *         their clip's end and 0.6 % die away by more than 6 dB, at 6 0.7 and 0.1 % (11.5 and 11.4 % before). */
constexpr float StrandPathDice = 6.0f;

/** @brief What the GPU chose for a request (read back for the panel). */
struct GrainChoice
{
    std::int32_t m_unit;    ///< the unit chosen, -1 when the grain followed its voice
    std::int32_t m_clip;    ///< its clip
    float        m_semis;   ///< its transposition, semitones
    float        m_score;   ///< its score (higher fits better)
};

/** @brief The GPU half (see the file comment). */
class GrainEngine
{
public:
    GrainEngine();
    ~GrainEngine();
    GrainEngine( const GrainEngine & ) = delete;              ///< owns the GPU's memory
    GrainEngine &operator=( const GrainEngine & ) = delete;   ///< owns the GPU's memory

    /**
     * @brief Opens the card and allocates everything.
     * @param[in]  config  the layout
     * @param[out] error   receives the reason when it fails (may be null)
     * @return true when it can render
     */
    bool open( const GrainConfig &config, std::string *error );
    /** @brief Frees everything; open() may be called again. */
    void close();
    /** @return whether open() succeeded */
    bool isOpen() const;
    /** @return the layout open() was given */
    const GrainConfig &config() const;
    /** @return the card's name */
    std::string deviceName() const;

    /**
     * @brief Uploads a corpus into a generation (from any thread; that generation must not be read by a live grain
     *        nor be the one requests choose from).
     * @param[in]  corpus  the corpus
     * @param[in]  gen     0 or 1
     * @param[out] error   receives the reason when it fails (may be null)
     * @param[in]  stop    looked at before every piece of 8 MB (may be null): once true the upload fails there, the
     *                     generation empty -- the card is about to be freed (25.12.2026)
     * @return true when it is there
     */
    bool upload( const CorpusData &corpus, int gen, std::string *error, const std::atomic<bool> *stop = nullptr );
    /**
     * @brief How many units a generation holds.
     * @param[in] gen  0 or 1
     * @return its units, 0 when empty
     */
    int units( int gen ) const;

    /**
     * @brief Renders one block: the births, then every live grain.
     * @param[in]  requests  the births, count of them
     * @param[in]  count     how many (at most maxRequests)
     * @param[in]  highWater one past the highest slot in use
     * @param[out] out       receives OutChannels x blockSize samples, channel after channel
     * @param[in]  layerFrom the layers' mixer (18.12.2026): each layer's gain at the block's start, GrainGroups of
     *                       them (null: every layer at one)
     * @param[in]  layerTo   and at its end; the grains are scaled on the line between. All ones -- the mixer at rest
     *                       -- run the kernel as before, to the bit
     * @return false when the GPU failed (failure() says why, dead() whether it is gone for good)
     */
    bool render( const GrainRequest *requests, int count, int highWater, float *out, const float *layerFrom = nullptr,
                 const float *layerTo = nullptr );
    /**
     * @brief What the last render() chose, one per request.
     * @return the choices, as many as that render's requests
     */
    const GrainChoice *choices() const;
    /** @return what CUDA said when a render() failed, empty while none has */
    std::string failure() const;
    /** @return whether the card stays gone (a driver reset, the card lost): only a new process gets it back */
    bool dead() const;
    /** @brief Forgets every live grain and every voice's last place (a panic). */
    void clearGrains();
    /** @return the GPU's time for the last block, ms */
    float lastGpuMs() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;   ///< everything on the device
};

/**
 * @brief Raises this process's GPU scheduling class to REALTIME (Empyrean's Phase 0: the only class that kept other
 *        processes' GPU work from delaying the blocks).
 * @return the NTSTATUS, 0 when it took
 */
long raiseGpuClass();

}   // namespace granular
