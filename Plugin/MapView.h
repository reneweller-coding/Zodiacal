/**
 * @file MapView.h
 * @brief The Map and Journeys pages (12.11.2026, after Empyrean's): every preset a point on the map -- across dark to
 *        bright, up still to moving, coloured by its mood --, a cursor that plays the blend of the presets round it,
 *        the routes that walk it; and the journeys, presets in a row that glide one into the next.
 * @author Rene Weller
 */
#pragma once

#include "Frame.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** @brief The map itself: the points, the cursor, the route, the presets round the cursor. */
class MapView final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief Draws the processor's map.
     * @param[in] proc  the processor
     */
    explicit MapView( ZodiacalProcessor &proc );

    /**
     * @brief Draws the map.
     * @param[in] g  the context
     */
    void paint( juce::Graphics &g ) override;
    /** @brief The points are drawn again for the new size. */
    void resized() override;
    /**
     * @brief Left: the cursor goes there (onto a point near it) and plays; right or middle: the view moves.
     * @param[in] e  the mouse
     */
    void mouseDown( const juce::MouseEvent &e ) override;
    /**
     * @brief The cursor follows, or the view.
     * @param[in] e  the mouse
     */
    void mouseDrag( const juce::MouseEvent &e ) override;
    /**
     * @brief The preset under the mouse is named.
     * @param[in] e  the mouse
     */
    void mouseMove( const juce::MouseEvent &e ) override;
    /**
     * @brief No preset named.
     * @param[in] e  the mouse
     */
    void mouseExit( const juce::MouseEvent &e ) override;
    /**
     * @brief Zooms round the mouse.
     * @param[in] e      the mouse
     * @param[in] wheel  the wheel
     */
    void mouseWheelMove( const juce::MouseEvent &e, const juce::MouseWheelDetails &wheel ) override;
    /**
     * @brief The whole map again.
     * @param[in] e  the mouse
     */
    void mouseDoubleClick( const juce::MouseEvent &e ) override;

private:
    /** @brief Repaints when the cursor, the route or the neighbours moved. */
    void timerCallback() override;
    /** @brief Draws every point of the view into the cache. */
    void drawPoints();
    /**
     * @brief A place on the map on the screen.
     * @param[in] x  across, 0 .. 1
     * @param[in] y  up, 0 .. 1
     * @return the screen point
     */
    juce::Point<float> toScreen( float x, float y ) const;
    /**
     * @brief A screen point on the map.
     * @param[in] p  the screen point
     * @return across and up, 0 .. 1
     */
    juce::Point<float> toMap( juce::Point<float> p ) const;
    /**
     * @brief The preset whose point is within reach of a screen point.
     * @param[in] p      the screen point
     * @param[in] reach  pixels
     * @return the preset, -1 none
     */
    int presetAt( juce::Point<float> p, float reach ) const;

    ZodiacalProcessor     &m_proc;                             ///< the processor
    juce::Rectangle<float> m_view{ 0.0f, 0.0f, 1.0f, 1.0f };   ///< the part of the map shown
    juce::Rectangle<float> m_area;                             ///< where the map is drawn
    juce::Image            m_points;                           ///< the points of the view, drawn once
    int                    m_hover = -1;                       ///< the preset under the mouse
    bool                   m_panning = false;                  ///< the right or middle button moves the view
    juce::Point<float>     m_panFrom;                          ///< where the pan began (screen)
    juce::Rectangle<float> m_viewFrom;                         ///< and the view then
    juce::String           m_stamp;   ///< what the last paint showed (cursor, route, neighbours)
};

/** @brief The Map page: the map, and beside it the cursor's settings and the routes. */
class MapPage final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief The page for the processor.
     * @param[in] proc  the processor
     */
    explicit MapPage( ZodiacalProcessor &proc );
    /** @brief The map, and the column of controls on its right. */
    void resized() override;
    /**
     * @brief The column's background and labels.
     * @param[in] g  the context
     */
    void paint( juce::Graphics &g ) override;

private:
    /** @brief The controls follow the processor (a route walking, the map switched by a journey). */
    void timerCallback() override;

    ZodiacalProcessor &m_proc;                   ///< the processor
    MapView            m_map;                    ///< the map
    juce::ToggleButton m_on{ "Play the map" };   ///< the cursor plays
    juce::Slider       m_radius;                 ///< the blend's width
    juce::Slider       m_glide;                  ///< how fast the sound follows
    juce::ComboBox     m_routes;                 ///< the built-in routes
    frame::IconButton  m_walk{ frame::IconButton::IconE::PLAY, "Walks the route chosen" };   ///< walks the route
    frame::IconButton  m_stop{ frame::IconButton::IconE::STOP, "Stops the route; the sound stays" };   ///< stops it
    juce::ToggleButton m_loop{ "Loop" };         ///< over and over
    juce::Slider       m_speed;                  ///< its pace
    juce::Label        m_status;                 ///< where the cursor is, what the route does
    // 04.12.2026 (Rene: the pages alike): the boxes as Empyrean's Map page has them -- the map in one, the map's knobs,
    // the route's pace, and the route with its buttons
    juce::Rectangle<int> m_mapBox;     ///< round the map
    juce::Rectangle<int> m_knobBox;    ///< "Map": on, radius, glide
    juce::Rectangle<int> m_paceBox;    ///< "Route": the pace
    juce::Rectangle<int> m_routeBox;   ///< the route chosen, its buttons, what it does
};

/**
 * @brief The Journeys page: the journeys that come with the instrument, and the one playing.
 *
 * 04.12.2026 (Rene: the three ambient synths' pages alike): as Empyrean's -- a box with the journey to choose, Play and
 * Stop and what plays; under it the chosen journey's timeline (a block a step, named, as long as its mean hold; the
 * playing one lit, its line where it stands; a click goes to that step) and its steps. Until then a list on the left.
 */
class JourneyPage final : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    /**
     * @brief Reads the built-in journeys and fills the box.
     * @param[in,out] proc  the processor
     */
    explicit JourneyPage( ZodiacalProcessor &proc );
    /** @brief The box's controls. */
    void resized() override;
    /**
     * @brief The two boxes and the timeline (as Empyrean's since 04.12.2026: a band of the steps, each as wide as it
     *        stays, its glide a ramp into it, its preset's name on it, the hours under it; the step under way lit and
     *        filling as its time goes).
     * @param[in,out] g  where
     */
    void paint( juce::Graphics &g ) override;
    /** @brief The step under the mouse: its preset, how long it stays and glides in. @return the text */
    juce::String getTooltip() override;

private:
    /** @brief Repaints when the step or what is left of it changed. */
    void timerCallback() override;
    /**
     * @brief A click in the timeline goes to the step under it, the journey shown started there (as Noctuary's and
     *        Empyrean's timelines do).
     * @param[in] e  the click
     */
    void mouseDown( const juce::MouseEvent &e ) override;
    /**
     * @brief The mouse over the timeline: the tooltip follows it.
     * @param[in] e  where
     */
    void mouseMove( const juce::MouseEvent &e ) override;
    /**
     * @brief Where each step's block lies in the timeline: widths after the steps' mean holds.
     * @param[in] j     the journey
     * @param[in] band  the timeline band
     * @return per step its left and right edge
     */
    static std::vector<std::pair<float, float>> blocks( const granular::Journey &j, juce::Rectangle<float> band );
    /** @brief The journey the timeline shows: the one under way, else the one the box shows, or -1. @return its index */
    int shown() const;
    /** @brief The step under the mouse in the timeline, or -1. @return its index */
    int stepUnderMouse() const;

    ZodiacalProcessor             &m_proc;       ///< the processor
    std::vector<granular::Journey> m_journeys;   ///< the built-in journeys, read
    juce::ComboBox                 m_box;        ///< which journey (Empyrean's "Choose a journey")
    /** @brief Starts the journey chosen. */
    frame::IconButton m_play{ frame::IconButton::IconE::PLAY, "Plays the journey chosen from its first step" };
    /** @brief Ends it. */
    frame::IconButton m_stop{ frame::IconButton::IconE::STOP, "Stops the journey; the preset playing stays" };
    juce::Rectangle<int>   m_top;        ///< the box with the choice
    juce::Rectangle<int>   m_bottom;     ///< the box with the timeline and the steps
    juce::Rectangle<float> m_timeline;   ///< the timeline band (paint): a block a step, clickable
    juce::Point<float>     m_mouse{ -1.0f, -1.0f };   ///< the mouse, for the tooltip
    juce::String           m_stamp;      ///< what the last paint showed
};
