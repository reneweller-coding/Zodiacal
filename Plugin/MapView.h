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
    juce::TextButton   m_walk{ "Walk" };         ///< walks the route chosen
    juce::TextButton   m_stop{ "Stop" };         ///< stops it
    juce::ToggleButton m_loop{ "Loop" };         ///< over and over
    juce::Slider       m_speed;                  ///< its pace
    juce::Label        m_status;                 ///< where the cursor is, what the route does
};

/** @brief The Journeys page: the journeys that come with the instrument, and the one playing. */
class JourneyPage final : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    /**
     * @brief The page for the processor.
     * @param[in] proc  the processor
     */
    explicit JourneyPage( ZodiacalProcessor &proc );
    /** @brief The list on the left, the journey's steps on the right. */
    void resized() override;
    /**
     * @brief The status and the steps.
     * @param[in] g  the context
     */
    void paint( juce::Graphics &g ) override;

private:
    /** @return how many journeys */
    int getNumRows() override;
    /**
     * @brief One journey in the list: its name and its length.
     * @param[in] row       the journey
     * @param[in] g         the context
     * @param[in] width     the row's width
     * @param[in] height    its height
     * @param[in] selected  it is chosen
     */
    void paintListBoxItem( int row, juce::Graphics &g, int width, int height, bool selected ) override;
    /**
     * @brief A double click plays it.
     * @param[in] row  the journey
     * @param[in] e    the mouse
     */
    void listBoxItemDoubleClicked( int row, const juce::MouseEvent &e ) override;
    /**
     * @brief A click shows its steps.
     * @param[in] row  the journey
     */
    void selectedRowsChanged( int row ) override;
    /** @brief The status follows the player. */
    void timerCallback() override;
    /**
     * @brief A click in the timeline goes to the step under it (04.12.2026, Rene: "in die Zeitleiste klicken, um an
     *        diese Stelle zu springen"), the journey shown started there -- as Noctuary's and Empyrean's timelines do.
     * @param[in] e  the click
     */
    void mouseDown( const juce::MouseEvent &e ) override;
    /**
     * @brief Where each step's block lies in the timeline: widths after the steps' mean holds.
     * @param[in] j     the journey
     * @param[in] band  the timeline band
     * @return per step its left and right edge
     */
    static std::vector<std::pair<float, float>> blocks( const granular::Journey &j, juce::Rectangle<float> band );

    ZodiacalProcessor             &m_proc;             ///< the processor
    std::vector<granular::Journey> m_journeys;         ///< the built-in journeys, read
    juce::ListBox                  m_list;             ///< their list
    juce::TextButton               m_play{ "Play" };   ///< plays the one chosen
    juce::TextButton               m_stop{ "Stop" };   ///< stops it
    int                            m_shown = 0;        ///< the journey whose steps are shown
    juce::Rectangle<int>           m_stepsArea;        ///< where the steps are drawn
    juce::Rectangle<float>         m_timeline;         ///< the timeline band (paint): a block a step, clickable
    juce::String                   m_stamp;            ///< what the last paint showed
};
