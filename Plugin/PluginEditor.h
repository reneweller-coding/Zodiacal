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
     */
    ParamPageView( ZodiacalProcessor &proc, std::vector<ParamGroup> groups );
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

    ZodiacalProcessor                       &m_proc;          ///< the processor
    frame::LookAndFeel                       m_look;          ///< the family's look in Zodiacal's colours
    frame::Backdrop                          m_backdrop;      ///< the picture behind
    juce::Rectangle<float>                   m_logoArea;      ///< where the logo is drawn
    juce::Label                              m_title;         ///< the name
    juce::ComboBox                           m_bank;          ///< the factory presets
    juce::TextButton                         m_prev{ "<" };   ///< the previous preset
    juce::TextButton                         m_next{ ">" };   ///< the next
    juce::ToggleButton                       m_auto{ "Autoplay" };   ///< the conductor
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> m_autoBinding;   ///< bound to Autoplay
    juce::TextButton                         m_fill{ "Fill" };     ///< the conductor fills its chord at once
    juce::TextButton                         m_panic{ "Panic" };   ///< everything silent
    juce::Label                              m_error;         ///< why the engine did not open
    GrainView                                m_view;          ///< the picture of what plays
    juce::OwnedArray<frame::FlatTab>         m_tabs;          ///< the pages' tabs
    std::vector<std::unique_ptr<ParamPageView>> m_pages;      ///< the pages
    int                                      m_page = 0;      ///< the page shown
    juce::MidiKeyboardComponent              m_keyboard;      ///< the keyboard
    int                                      m_shownProgram = -1;   ///< the program the menu shows
    juce::File                               m_shot;          ///< ZODIACAL_SHOT: the picture to write, then quit
    int                                      m_shotTicks = 0; ///< timer ticks since the shot mode began
};
