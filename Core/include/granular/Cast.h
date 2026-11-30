/**
 * @file Cast.h
 * @brief The cast (27.11.2026, PLAN_MOTION M1-M3 in Noctuary's docs): up to three guest presets lend their sound to
 *        some of the conductors' notes, and the cast changes with every piece the harmonic frame plays.
 *
 * Words: home is the preset that is loaded; a guest another preset that lends its sound; a sound what one note is made
 * of (0 home, 1 .. 3 a guest's place); the cast which sound plays whose notes.
 *
 * What a guest brings is its clips (its palette, at most GuestClips of them, loaded behind home's and chosen only by
 * its own notes' grains) and its grain shape (isGuestParam: what makes one grain and how a voice's grains are chosen and
 * move); everything else -- the envelope's times, both conductors and the frame, the planes, the space, every effect,
 * the master, the floor, the modulation -- stays home's. Nothing on the card is engine-wide per preset but the corpus,
 * so every factory preset can be a guest.
 *
 * CastDirector decides which two sounds a piece has (A and B, M2) and which of them a new note takes (M3), from a
 * random stream of its own: with no guests it never draws, and the instrument plays as before, sample for sample.
 * @author Rene Weller
 */
#pragma once

#include "granular/Dsp.h"
#include "granular/Params.h"

#include <cstdint>
#include <string>
#include <vector>

namespace granular
{

constexpr int MaxGuests = 3;    ///< guests an engine keeps beside home
constexpr int GuestClips = 24;  ///< clips of a guest's palette loaded at most (the card's corpus: 64 of home's, the
                                ///< near colour's 8 and three guests' 24 stay under 768 MB)

/** @brief A guest as the layer above the engine hands it over: another preset's raw values and its level. */
struct CastGuest
{
    std::string m_name;            ///< its name (for the note log)
    ParamValues m_values;          ///< its values as the bank has them (unmodulated)
    float       m_levelDb = 0.0f;  ///< its notes' level against home's, dB (castGuests: 0 -- the grains are levelled)
};

/**
 * @brief Whether a parameter belongs to a guest's sound (its grain shape) rather than to home.
 * @param[in] id  the parameter
 * @return true for the grain, selection and swarm parameters a guest brings
 */
bool isGuestParam( ParamIdE id );

/**
 * @brief The pool by the preset map (M8): the preset's 3rd, 8th and 16th nearest neighbour on the map (the nearest
 *        two are near twins).
 * @param[in]  preset  the factory preset
 * @param[out] out     receives up to MaxGuests presets
 * @return how many (0 without a map)
 */
int mapCastPool( int preset, int *out );

/**
 * @brief The pool of a journey's step (M8): the journey's other steps, the nearest first -- the next, the one before,
 *        the one after next, ... -- skipping the home preset and repeats.
 * @param[in]  steps  the steps' preset names, in order
 * @param[in]  step   the step playing
 * @param[out] out    receives up to MaxGuests presets
 * @return how many
 */
int journeyCastPool( const std::vector<std::string> &steps, int step, int *out );

/**
 * @brief Guests from factory presets: their values, at home's level (the grains are levelled per unit; m_levelDb 0).
 * @param[in] home     home's factory preset, -1 none (kept for the callers; the level does not depend on it)
 * @param[in] presets  the guests' factory presets
 * @param[in] n        how many
 * @return the guests
 */
std::vector<CastGuest> castGuests( int home, const int *presets, int n );

/** @brief Who plays which note: sounds A and B per piece (M2), and a new note's sound (M3). */
class CastDirector
{
public:
    /**
     * @brief Back to the opening: A home, B none, no piece seen.
     * @param[in] seed  the cast's own dice
     */
    void reset( std::uint64_t seed );
    /**
     * @brief Once a block, before notes start: takes the guests that can play now, and a new piece's cast.
     * @param[in] pieces     the first conductor's pieceCount()
     * @param[in] perPiece   Cast Pieces: a new cast with every piece (else A home, B the first guest)
     * @param[in] ready      bit k set: guest place k (1 .. 3) can play
     * @param[in] phase      how far through its piece the conductor stands, 0 .. 1 (A changes sides in the middle)
     * @param[in] sections   the first conductor's sectionCount(): a new section gives B another guest (M34)
     */
    void step( int pieces, bool perPiece, unsigned ready, float phase, int sections = 0 );
    /**
     * @brief The sound of a new conductor's note (M3).
     * @param[in] second     the second conductor's note
     * @param[in] brain2On   the second conductor plays
     * @param[in] note       MIDI note
     * @param[in] split      the split pitch (the register's middle)
     * @param[in] share      Registers: the share of notes cast by register
     * @param[in] ready      bit k set: guest place k can play
     * @return 0 home, 1 .. 3 a guest's place
     */
    int choose( bool second, bool brain2On, int note, float split, float share, unsigned ready );
    /** @return sound A (0 home) */
    int a() const { return m_a; }
    /** @return sound B (0 home: no guest yet) */
    int b() const { return m_b; }
    /** @return casts made since reset (a new piece's) */
    int changes() const { return m_changes; }

private:
    int pick( unsigned ready, int notA, int notB );

    Rng m_rng;            ///< the cast's dice (nobody else's)
    int m_a = 0;          ///< sound A: the first conductor's, the low register's
    int m_b = 0;          ///< sound B: the second conductor's, the high register's
    int m_piece = -1;     ///< the piece the cast was made for, -1 none yet
    int m_section = 0;    ///< the section of the piece B was drawn for (M34)
    int m_changes = 0;    ///< casts made since reset
    bool  m_aWaits = false;  ///< A changes sides in this piece, at m_aAt (27.11.2026)
    float m_aAt = 0.5f;      ///< the piece's phase where it does
};

}   // namespace granular
