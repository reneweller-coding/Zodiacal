/**
 * @file JourneyWalk.h
 * @brief A journey as the instrument plays it: which step begins, and what a step does to the sound -- its preset, its
 *        glide, its key and its cast. One place for the plug-in, the command line (zodi_render --journey) and the
 *        render program (Tools/renderapp), so that a night rendered is the night the instrument would have played
 *        (25.12.2026; until then the plug-in's timer held these rules alone).
 *
 * Journey.h has the file format and the player (when a step begins, how long it glides); this has the rest: the
 * step's preset out of the bank, the key by journeyKey (a step never moves it by a semitone or a tritone), and the cast
 * from the journey's other steps. The near events need no rule of their own: they are parameters of the preset like
 * any other and come with it.
 * @author Rene Weller
 */
#pragma once

#include "granular/Cast.h"
#include "granular/Journey.h"
#include "granular/Morph.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace granular
{

class Engine;

/** @brief What a step of a journey asks of the instrument (JourneyWalk::advance). */
struct JourneyMove
{
    JourneyStep            m_step;          ///< the journey's line, as it is written
    int                    m_index = -1;    ///< the step's place in the journey
    int                    m_preset = -1;   ///< the factory preset; -1 the bank has none of that name: the sound stays
    MorphState             m_sound;         ///< its sound, in the key the step is played in
    double                 m_glide = 0.0;   ///< seconds of the glide into it
    std::vector<CastGuest> m_guests;        ///< the guests of its cast
};

/** @brief Plays a journey step by step; the owner says how much time has passed and does what a step asks. */
class JourneyWalk
{
public:
    /**
     * @brief The presets the player never wants again: no step plays them and no cast invites them.
     * @param[in] names  their names, as the bank spells them
     */
    void setNeverAgain( std::vector<std::string> names );
    /**
     * @brief Whether a preset is marked "never again".
     * @param[in] preset  the factory preset
     * @return true when it is
     */
    bool neverAgain( int preset ) const
    {
        return preset >= 0 && static_cast<size_t>( preset ) < m_never.size() && m_never[static_cast<size_t>( preset )];
    }
    /**
     * @brief Begins a journey; the next advance() brings its first step at once.
     * @param[in] journey  the journey
     * @param[in] seed     the dice of its dwells and glides (0: a fixed one)
     * @param[in] step     the step to begin with
     */
    void start( const Journey &journey, std::uint64_t seed, int step = 0 );
    /** @brief Ends it; the sound stays where it is. */
    void stop() { m_player.stop(); }
    /** @brief Makes it begin again at its end, or end there (JourneyPlayer::setCyclic). @param[in] on  round and round */
    void setCyclic( bool on ) { m_player.setCyclic( on ); }
    /** @return the player: its step, what is left of it, its passes */
    const JourneyPlayer &player() const { return m_player; }
    /** @return true while a journey is under way */
    bool running() const { return m_player.running(); }
    /**
     * @brief Lets time pass.
     *
     * A step after the first keeps the key when its own lies a semitone or a tritone from it (journeyKey, 27.11.2026,
     * PLAN_MOTION M10). It is judged against the Root knob, not the conductor's sounding root: the knob is the key the
     * step before was set to and the one this step's replaces; the conductor's root wanders from it (Root Every, the
     * chords' own roots) and would make a journey's key depend on the moment of the hop.
     * @param[in]  seconds  since the last call
     * @param[in]  root     the key now: the Root parameter, 0 .. 11
     * @param[out] move     receives what the step asks, when one begins
     * @return true when a step begins
     */
    bool advance( double seconds, int root, JourneyMove &move );
    /**
     * @brief The guests round a home preset (27.11.2026, PLAN_MOTION M8): in a journey its other steps, the nearest
     *        first; else the preset's 3rd, 8th and 16th neighbour on the map. Those marked "never again" stay out.
     * @param[in] home     the factory preset that plays, -1 none (a player's own): no guests
     * @param[in] journey  it is the journey's step (ignored while none runs)
     * @return the guests
     */
    std::vector<CastGuest> guests( int home, bool journey ) const;

private:
    JourneyPlayer            m_player;     ///< which step, how long
    std::vector<std::string> m_steps;      ///< the steps' presets (the cast's pool)
    std::vector<bool>        m_never;      ///< per factory preset: never again
    int                      m_hops = 0;   ///< steps played since the start (the first keeps its own key)
};

/**
 * @brief Puts a move on an engine directly, as the renderers do (the plug-in sets the host's parameters instead, which
 *        reach the engine with the next block). A move whose preset the bank does not have leaves the sound alone; the
 *        listener's own knobs (keptByPresets) stay in either case.
 * @param[in,out] engine  the engine, between two blocks
 * @param[in]     move    the move
 * @param[in]     atOnce  true: no glide, and the conductor fills its chord -- a render's first step, which has nothing
 *                        to glide from
 */
void playMove( Engine &engine, const JourneyMove &move, bool atOnce );

/**
 * @brief How long a journey lasts from its first step to the end of its last, walked with the dice it will be played
 *        with.
 * @param[in] journey  the journey
 * @param[in] seed     the dice
 * @param[in] passes   how many times it is played (at least 1), whether it goes round by itself or not
 * @param[in] never    presets marked "never again"
 * @return seconds
 */
double journeyLength( const Journey &journey, std::uint64_t seed, int passes, const std::vector<std::string> &never );

/** @brief How a journey is rendered (JourneyRender). */
struct JourneyRenderSetup
{
    std::uint64_t            m_seed = 1;              ///< the dice: the journey's dwells and the engine's notes
    int                      m_passes = 1;            ///< how many times it is played
    bool                     m_cast = true;           ///< the cast's guests play (the Cast switch)
    int                      m_maxBlock = 4096;       ///< the largest block render() is asked for
    double                   m_loadSeconds = 300.0;   ///< the longest wait for the first palette
    std::vector<std::string> m_never;                 ///< presets marked "never again"
    std::vector<std::string> m_recordings;            ///< the player's own recordings (files, folders) in place of every
                                                      ///< step's palette, as with "Keep them for every preset"
};

/**
 * @brief A journey rendered offline: an engine of its own and the walk beside it (zodi_render --journey, Zodiacal
 *        Journeys). The first step plays from the first sample, its chord filled -- a file has nothing to glide from --
 *        every other as the instrument does it.
 */
class JourneyRender
{
public:
    /**
     * @brief Opens the engine on the journey's first step and waits for its palette.
     * @param[in]  journey  the journey
     * @param[in]  setup    how
     * @param[out] why      receives why it cannot render (ok() is then false)
     */
    JourneyRender( const Journey &journey, const JourneyRenderSetup &setup, std::string &why );
    ~JourneyRender();
    JourneyRender( const JourneyRender & ) = delete;
    JourneyRender &operator=( const JourneyRender & ) = delete;
    /** @return true when it can render */
    bool ok() const { return m_ok; }
    /** @return its length in seconds: the dwells as the dice draw them */
    double seconds() const { return m_seconds; }
    /**
     * @brief The next samples. A step that begins in them begins with them; the one after the journey's end does not.
     * @param[out] left    receives left
     * @param[out] right   receives right
     * @param[in]  frames  how many (at most m_maxBlock)
     * @return true when a step began: move() is it
     */
    bool render( float *left, float *right, int frames );
    /** @return the step that plays */
    const JourneyMove &move() const { return m_move; }
    /** @return what is missing of the recordings and what plays instead (corpusNote), "" when nothing is */
    std::string note() const;
    /** @return the engine (its notes, its state) */
    Engine &engine() { return *m_engine; }

private:
    std::unique_ptr<Engine> m_engine;          ///< the instrument offline (on the heap: it is large)
    JourneyWalk             m_walk;            ///< when a step begins, and what it does
    JourneyMove             m_move;            ///< the step that plays
    double                  m_seconds = 0.0;   ///< the length
    double                  m_time = 0.0;      ///< seconds rendered
    bool                    m_ok = false;      ///< the engine is open and has its palette
};

}   // namespace granular
