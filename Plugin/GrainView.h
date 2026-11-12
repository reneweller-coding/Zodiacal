/**
 * @file GrainView.h
 * @brief The picture of what plays: on the left the corpus as a map (every unit by its noisiness and brightness, in
 *        its category's colour, lit where the GPU has just chosen it), on the right the cloud (every grain born, by
 *        its place in the stereo field and its pitch, fading as it ends; the drops in cold light), and a line on the
 *        corpus and the engine.
 * @author Rene Weller
 */
#pragma once

#include "granular/Engine.h"

#include <juce_gui_basics/juce_gui_basics.h>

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

private:
    /** @brief Takes the new grains and the corpus, and repaints (30 times a second). */
    void timerCallback() override;
    /** @brief Draws the corpus's units into the map's cached picture. */
    void drawMap();

    granular::Engine                   &m_engine;     ///< what it shows
    granular::CorpusMap                  m_map;        ///< the corpus's units
    juce::Image                          m_mapImage;   ///< the map, drawn once per corpus and size
    std::deque<granular::GrainDot>       m_dots;       ///< the grains of the last seconds
    std::vector<granular::GrainDot>      m_fresh;      ///< the ones just taken
    std::vector<double>                  m_lit;        ///< per unit: when it was last chosen
    double                               m_now = 0.0;  ///< the engine's time
    double                               m_since = 0.0;   ///< the newest grain taken
    juce::String                         m_line;       ///< the corpus and the engine, in words
    juce::Rectangle<int>                 m_mapArea;    ///< where the map is
    juce::Rectangle<int>                 m_cloudArea;  ///< where the cloud is
};
