/**
 * @file GrainView.h
 * @brief The picture of what plays: on the left the corpus as a map (every unit by its noisiness and brightness, in
 *        its category's colour, lit where the GPU has just chosen it; across by rank since 04.12.2026: nearly every
 *        unit measures noise 0, and they all stood on the left edge), on the right the cloud (every grain born, by
 *        its place in the stereo field and its pitch, fading as it ends, in the colour of who plays it -- the
 *        conductor, brain 2, the figures, a key, the ground and bed, the drops -- with a legend; 21.11.2026, plan E1),
 *        a line on the corpus and the engine and one on the notes sounding by who began them. On the Harmony pages
 *        the left place shows the notes instead (04.12.2026, Noctuary's roll): a bar a note in the colour of the
 *        sound it plays, its name where it begins, the notes sounding now named at the right edge.
 * @author Rene Weller
 */
#pragma once

#include "granular/Engine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cstdint>
#include <deque>
#include <vector>

/** @brief The picture (see the file comment). */
class GrainView final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief Watches an engine.
     * @param[in] engine  the engine (outlives the view)
     */
    explicit GrainView( granular::Engine &engine );
    /**
     * @brief Draws the map, the cloud and the line.
     * @param[in,out] g  the graphics context
     */
    void paint( juce::Graphics &g ) override;
    /** @brief Remakes the map's picture for the new size. */
    void resized() override;
    /**
     * @brief The notes in the left place instead of the corpus (the Harmony pages).
     * @param[in] on  true: the notes; false: the corpus
     */
    void showNotes( bool on );
    /**
     * @brief Takes a control into the map's top right corner (the player's recordings, OwnSounds); it goes with the map.
     * @param[in] c  the control (outlives the view, or leaves it first)
     */
    void placeCorner( juce::Component &c );

private:
    /** @brief Takes the new grains and the corpus, and repaints (30 times a second). */
    void timerCallback() override;
    /** @brief Draws the corpus's units into the map's cached picture. */
    void drawMap();
    /** @brief Each unit's place across: the rank of its noise, ties by how far it is from one note (m_x). */
    void rankAcross();
    /** @brief The conductors' notes sounding now into the roll's newest column (15 times a second). */
    void takeNotes();
    /**
     * @brief The roll in the left place.
     * @param[in,out] g  where
     */
    void paintNotes( juce::Graphics &g );

    granular::Engine                   &m_engine;     ///< what it shows
    granular::CorpusMap                  m_map;        ///< the corpus's units
    std::vector<float>                   m_x;          ///< per unit, its place across, 0 .. 1 (rankAcross)
    juce::Image                          m_mapImage;   ///< the map, drawn once per corpus and size
    std::deque<granular::GrainDot>       m_dots;       ///< the grains of the last seconds
    std::vector<granular::GrainDot>      m_fresh;      ///< the ones just taken
    std::vector<double>                  m_lit;        ///< per unit: when it was last chosen
    double                               m_now = 0.0;  ///< the engine's time
    double                               m_since = 0.0;   ///< the newest grain taken
    juce::String                         m_line;       ///< the corpus and the engine, in words
    juce::String                         m_who;        ///< the notes sounding, by who plays them (plan E1)
    juce::String                         m_warn;       ///< what of the corpus is missing and what plays instead
    juce::Component                     *m_corner = nullptr;   ///< the control in the map's corner (placeCorner)
    juce::Rectangle<int>                 m_mapArea;    ///< where the map is
    juce::Rectangle<int>                 m_cloudArea;  ///< where the cloud is
    static constexpr int                 RollCols = 240;   ///< the roll's columns: 16 s at 15 Hz
    bool                                 m_notes = false;  ///< the notes in the left place (showNotes)
    /// the roll's ring of columns: per note at each tick 0 silent, 1 home's sound, 2 .. 4 a guest's
    std::vector<std::array<std::uint8_t, 128>> m_roll = std::vector<std::array<std::uint8_t, 128>>( RollCols );
    int                                  m_rollHead = 0;   ///< the column written next
    int                                  m_rollLo = 36;    ///< the bottom of the range in view (widened as notes come)
    int                                  m_rollHi = 84;    ///< its top
    int                                  m_tick = 0;       ///< the timer's ticks (the roll takes every second)
};
