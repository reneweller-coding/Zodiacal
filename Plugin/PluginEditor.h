/**
 * @file PluginEditor.h
 * @brief The panel: the header (logo, name, the bank, Autoplay, Fill, Panic), the picture of what plays (GrainView),
 *        five pages of parameters in boxes of their family's colour, and a keyboard.
 * @author Rene Weller
 */
#pragma once

#include "Frame.h"
#include "GrainView.h"
#include "PluginProcessor.h"
#include "Theme.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <memory>
#include <vector>

/** @brief A box of parameters on a page. */
struct ParamGroup
{
    juce::String                     m_title;    ///< the box's title
    frame::FamilyE                   m_family;   ///< its colour
    std::vector<granular::ParamIdE>  m_ids;      ///< its parameters
};

/** @brief One page: boxes of knobs, choices and switches bound to the host's parameters. */
class ParamPageView final : public juce::Component
{
public:
    /**
     * @brief Builds the page.
     * @param[in,out] proc    the processor
     * @param[in]     groups  the boxes
     * @param[in,out] live    the rings that show where a knob plays after the matrix (may be null)
     */
    ParamPageView( ZodiacalProcessor &proc, std::vector<ParamGroup> groups, frame::LiveRings *live );
    ~ParamPageView() override;
    /** @brief Lays the boxes out in rows, each as wide as its controls need. */
    void resized() override;
    /**
     * @brief The height the page needs at a width.
     * @param[in] width  pixels
     * @return pixels
     */
    int heightFor( int width ) const;
    /**
     * @brief Draws the boxes and their titles.
     * @param[in,out] g  the graphics context
     */
    void paint( juce::Graphics &g ) override;

private:
    /** @brief One control and its binding. */
    struct Control
    {
        granular::ParamIdE                                                     m_id;       ///< its parameter
        std::unique_ptr<juce::Component>                                       m_widget;   ///< the knob, menu or switch
        std::unique_ptr<juce::Label>                                           m_label;    ///< its name
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   m_slider;   ///< a knob's binding
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> m_combo;    ///< a menu's
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   m_button;   ///< a switch's
    };
    std::vector<ParamGroup>              m_groups;     ///< the boxes
    std::vector<std::vector<Control>>    m_controls;   ///< per box, its controls
    std::vector<juce::Rectangle<int>>    m_boxes;      ///< where the boxes are
};

/**
 * @brief The modulation matrix: sixteen rows in two columns, each a source, a target, a depth and a via source, and a
 *        light per row that shows its source moving.
 */
class MatrixView final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief Builds the rows.
     * @param[in,out] proc  the processor (its matrix is edited here)
     */
    explicit MatrixView( ZodiacalProcessor &proc );
    /** @brief Lays the rows out. */
    void resized() override;
    /**
     * @brief Draws the box, the column heads and the sources' lights.
     * @param[in,out] g  the graphics context
     */
    void paint( juce::Graphics &g ) override;
    /** @return the height the rows need */
    static int neededHeight();

private:
    /** @brief Follows the matrix when a preset changed it, and moves the lights. */
    void timerCallback() override;
    /** @brief Shows the processor's matrix in the rows. */
    void load();
    /** @brief Writes the rows into the processor's matrix. */
    void store();

    /** @brief One row's controls. */
    struct Row
    {
        juce::ComboBox m_source;   ///< where from
        juce::ComboBox m_target;   ///< what it moves
        juce::Slider   m_depth;    ///< how far, -1 .. 1
        juce::ComboBox m_via;      ///< scaled by
    };
    ZodiacalProcessor                  &m_proc;      ///< the processor
    std::vector<std::unique_ptr<Row>>   m_rows;      ///< the rows
    std::vector<granular::ParamIdE>     m_targets;   ///< the targets in the menu's order
    juce::String                        m_shown;     ///< the matrix the rows show
    bool                                m_loading = false;   ///< load() is filling the rows
};

/** @brief The panel (see the file comment). */
class ZodiacalEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    /**
     * @brief Builds the panel.
     * @param[in,out] proc  the processor
     */
    explicit ZodiacalEditor( ZodiacalProcessor &proc );
    ~ZodiacalEditor() override;
    /**
     * @brief Draws the backdrop and the header.
     * @param[in,out] g  the graphics context
     */
    void paint( juce::Graphics &g ) override;
    /** @brief Lays out everything. */
    void resized() override;

private:
    /** @brief Keeps the bank's menu on the program chosen and shows an engine error. */
    void timerCallback() override;
    /**
     * @brief Shows a page.
     * @param[in] index  the page
     */
    void showPage( int index );
    /** @brief Fills the bank's menu, grouped. */
    void fillBank();
    /** @brief Opens the preset browser on the factory bank (its groups as sections, the moods as groups). */
    void openBrowser();
    /** @brief The family jam's menu: Off, Lead, Follow, "Hear leader", and what is heard (21.11.2026, Jam.h). */
    void showJamMenu();
    /**
     * @param[in] index  a page
     * @return whether it takes the picture's place too (the map, the journeys)
     */
    bool isBigPage( int index ) const;
    /**
     * @brief Lays the tabs out under their headings, in the family's order (m_sections), and notes where each heading
     *        goes for paint().
     * @param[in] area  the tab row with the headings above it (TabRowH high)
     * @author Rene Weller
     */
    void layoutTabs( juce::Rectangle<int> area );

    ZodiacalProcessor                       &m_proc;          ///< the processor
    frame::LookAndFeel                       m_look;          ///< the family's look in Zodiacal's colours
    frame::Backdrop                          m_backdrop;      ///< the picture behind
    juce::Rectangle<float>                   m_logoArea;      ///< where the logo is drawn
    juce::Label                              m_title;         ///< the name
    juce::ComboBox                           m_bank;          ///< the factory presets
    juce::TextButton                         m_prev{ "<" };   ///< the previous preset
    juce::TextButton                         m_next{ ">" };   ///< the next
    juce::TextButton                         m_browse{ "Browse" };   ///< opens the preset browser (21.11.2026)
    juce::ToggleButton                       m_auto{ "Autoplay" };   ///< the conductor
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> m_autoBinding;   ///< bound to Autoplay
    juce::TextButton                         m_fill{ "Fill" };     ///< the conductor fills its chord at once
    juce::TextButton                         m_panic{ "Panic" };   ///< everything silent
    juce::TextButton                         m_jamButton{ "Jam: off" };   ///< the family jam's menu (21.11.2026)
    juce::Label                              m_error;         ///< why the engine did not open
    GrainView                                m_view;          ///< the picture of what plays
    frame::LiveRings                         m_live;          ///< where the knobs play after the matrix
    juce::OwnedArray<frame::FlatTab>         m_tabs;          ///< the pages' tabs
    /** @brief A heading over tabs: its name, the tabs under it (indices into m_tabs) and where it is drawn. */
    struct TabSection
    {
        juce::String          m_name;   ///< the heading
        std::vector<int>      m_tabs;   ///< the tabs under it, in the order shown
        juce::Rectangle<int>  m_head;   ///< where the heading is drawn (layoutTabs)
    };
    /** The family's headings over the tabs (04.12.2026, Rene: the three ambient synths' panels alike): Sound, Worlds,
     *  Harmony, Space, Modulation, Journeys, as in Noctuary's Pages and Empyrean's strip. */
    std::vector<TabSection>                  m_sections;
    static constexpr int                     TabRowH = 46;    ///< the tab row with its headings, px
    std::unique_ptr<MatrixView>              m_matrix;        ///< the matrix page
    std::vector<std::unique_ptr<juce::Component>> m_pages;    ///< the pages (parameter pages and the matrix)
    int                                      m_page = 0;      ///< the page shown
    juce::MidiKeyboardComponent              m_keyboard;      ///< the keyboard
    int                                      m_shownProgram = -1;   ///< the program the menu shows
    juce::File                               m_shot;          ///< ZODIACAL_SHOT: the picture to write, then quit
    int                                      m_shotTicks = 0; ///< timer ticks since the shot mode began
    frame::PresetBrowser m_browser{ zodiacalui::skin(), "Zodiacal" };   ///< the bank by name, group, star, never again
    juce::TooltipWindow  m_tips{ this, 700 };                            ///< the tooltips (the browser's marks, Fill)
};
