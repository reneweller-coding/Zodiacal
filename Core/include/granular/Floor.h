/**
 * @file Floor.h
 * @brief The floor under the music: the low voices' levels set by what the rest of the music holds (see FloorMatch).
 *
 * Beside Balance.h, whose band meters it reads with, and a file of its own since 24.12.2026: the balance is the
 * family's, the same everywhere; the floor is this instrument's, tuned to its own low voices.
 * @author Rene Weller
 */
#pragma once
#include "granular/Balance.h"
#include <array>

namespace granular
{

/**
 * @brief The floor (21.10.2026): the Foundation's two voices set so that the music stands where Ultimae's does -- the
 *        bass band (56-141 Hz) at a share of the whole, and the sub under it at its own.
 *
 * Measured as played, Noctuary's built-ins kept a median 95 % of their power under 150 Hz, most of it under 56 Hz
 * (the Foundation an octave or two under the music, about 20 dB over it), and a quarter of them under 8 % -- no floor
 * at all; Ultimae's masters keep their floor between 56 and 141 Hz (-3.8 dB of the whole) and a sub not far under it
 * (-6.8 dB; read as -2.4 and -26 dB until 11.11.2026, see BalanceMatch above). So the Foundation as it is (the first
 * voice) is joined by a second on its pitch class in the bass (56 .. 112 Hz: octaves above a deep Foundation, below a
 * high one); and both are set by what the rest of the music holds.
 *
 * Feed-forward: what is measured is the rest (everything but the floor) and each voice's own power per band at a level
 * of one; the levels that bring the whole's two shares to their aims follow from two equations in two unknowns, no
 * voice below silence -- the bass first (Zodiacal's Phase 7.1, 18.11.2026): the first voice fills the bass band, the
 * second then only what the sub band still lacks, twice round. Solved together, the sub's aim held the bass down: a
 * ground at 65-123 Hz reads 7-12 % of its power in the sub meter, over an aim of -24 dB (0.4 %) by itself, and the
 * closed form kept it near silence (Choir Psalm's ground at -40..-60 dB, its bass 4 dB under Rich's). Gated and averaged as BalanceMatch (100 ms blocks, the blocks within 8 dB of the
 * loudest of the last minute, about four seconds). The levels glide at 2.5 dB a second, decided at a block's end and
 * ramped over the next, so they change at the same samples whatever the host's block size. And the floor follows the
 * music's presence: its levels times the rest's amplitude over the last half second against its gated average, so
 * it is silent before the first note, swells in with the music and fades with its tail.
 */
class FloorMatch
{
public:
    static constexpr int Voices = 2;   ///< the Foundation as it is, and the one above it in the bass

    /**
     * @brief Sets the rate and clears everything.
     * @param[in] sampleRate  the sample rate in Hz
     */
    void prepare( double sampleRate );

    /** @brief Clears the averages and returns both levels to where they begin. */
    void reset();

    /**
     * @brief The aims: the whole's share in the bass band and under it.
     * @param[in] bassDb  the bass band's share (56-141 Hz), dB of the whole
     * @param[in] subDb   the sub's (under 56 Hz)
     */
    void setAims( float bassDb, float subDb );

    /**
     * @brief The pitches the two voices play, for reading them right (24.12.2026).
     *
     * The band meters are crossovers: they share a broad signal out between the bands, but a single tone in a band an
     * octave wide they read low, and by how much hangs on the note -- 0.50 of its power at 65 Hz, 0.57 at 92, 0.37 at
     * 123. So the floor stood 2.4 to 4.3 dB over what it was meant to add, C and B a different bass, and the aims were
     * set lower to make up for the mean. Noctuary scales its voices' readings to their whole power (27.11.2026); here
     * the ground keeps harmonics up to 500 Hz that are not bass, so the readings are divided by what the meters read of
     * the tone itself.
     * @param[in] firstHz   the first voice's fundamental, Hz (0: none now, the last stands)
     * @param[in] secondHz  the second's
     */
    void setTones( double firstHz, double secondHz );

    /**
     * @brief Measures the rest and writes the floor: both voices at their levels.
     * @param[in]  restL  the rest of the music, left
     * @param[in]  restR  and right
     * @param[in]  aL     the first voice at a level of one, left
     * @param[in]  aR     and right
     * @param[in]  bL     the second, left
     * @param[in]  bR     and right
     * @param[out] outL   the floor, left
     * @param[out] outR   and right
     * @param[in]  n      the number of samples
     */
    void process( const float *restL, const float *restR, const float *aL, const float *aR, const float *bL,
                  const float *bR, float *outL, float *outR, int n );

    /**
     * @param[in] voice  0 the Foundation as it is, 1 the one above it
     * @return its level now, dB against one
     */
    float levelDb( int voice ) const { return m_db[static_cast<size_t>( voice )]; }
    /**
     * @brief Holds the levels where they are (18.12.2026, the layers' mixer): while a layer of the rest is muted or
     *        another soloed, what the rest holds is not the music, and the floor would follow it away.
     * @param[in] hold  true: the blocks go by unmeasured, the levels stay; false: as always
     */
    void setHold( bool hold ) { m_hold = hold; }

private:
    /** @brief A block's end: the gate, the averages, the aims and the next block's ramp. */
    void block();

    /**
     * @brief The power gains that bring the whole's shares to their aims, from the averages.
     * @param[out] x  the first voice's power gain (negative: no aim, keep the level)
     * @param[out] y  the second's
     */
    void solve( double &x, double &y ) const;

    double                       m_rate = DefaultSampleRate;   ///< the sample rate
    double                       m_bassAim = 0.35;       ///< the bass band's share aimed at (power ratio)
    double                       m_subAim = 0.002;       ///< the sub's
    double                       m_toneHz[Voices] = {};  ///< the voices' pitches (setTones())
    double                       m_toneRead[Voices] = { 1.0, 1.0 };   ///< what the meters read of such a tone, 0 .. 1
    BandMeter                    m_restMeter[2][2];      ///< the rest's meters: [sub, bass][left, right]
    BandMeter                    m_voiceMeter[Voices][2][2];   ///< each voice's: [voice][sub, bass][left, right]
    std::array<double, 3>        m_blockRest{};          ///< this block's rest: sub, bass, all
    std::array<double, 3>        m_avgRest{};            ///< and its gated averages
    double                       m_fastRest = 0.0;       ///< the rest's power over the last half second (not gated)
    double                       m_blockVoice[Voices][3] = {};   ///< this block's voices at one: sub, bass, all
    double                       m_avgVoice[Voices][3] = {};     ///< and their gated averages
    std::array<float, Voices>    m_db{};                 ///< the levels now, dB
    std::array<float, Voices>    m_from{};               ///< this block's levels at its start (linear)
    std::array<float, Voices>    m_to{};                 ///< and at its end
    double                       m_loudest = 0.0;        ///< the rest's loudest block of the last minute (decaying)
    int                          m_count = 0;            ///< samples in this block so far
    int                          m_blockLength = 4800;   ///< samples a block (100 ms)
    float                        m_avgCoef = 0.0f;       ///< the averages' step per gated block (about 4 s)
    float m_voiceCoef = 0.0f;   ///< the voices' (about 20 s, Phase 7.1: at 4 s it chased a ground's decay)
    float                        m_fastCoef = 0.0f;      ///< the presence's step per block (half a second)
    bool                         m_heard = false;        ///< a gated block has been averaged
    bool                         m_hold = false;         ///< setHold(): the levels held, the blocks unmeasured
};

}   // namespace granular
