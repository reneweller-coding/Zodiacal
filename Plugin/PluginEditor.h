/**
 * @file PluginEditor.h
 * @brief The panel: the header (logo, name, the bank, Autoplay, Fill, Panic), the picture of what plays (GrainView),
 *        five pages of parameters in boxes of their family's colour, and a keyboard.
 * @author Rene Weller
 */
#pragma once

#include "Frame.h"
#include "GrainView.h"
#include "ModDock.h"
#include "OwnSounds.h"
#include "PluginProcessor.h"
#include "Theme.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <memory>
#include <vector>

/** @brief A box of parameters on a page. */
struct ParamGroup
{
    juce::String                     m_title;    ///< the box's title
    frame::FamilyE                   m_family;   ///< its colour
    std::vector<granular::ParamIdE>  m_ids;      ///< its parameters
    int                              m_columns = 0;   ///< a table of rows this many wide (plan I), 0 a box of knobs
    juce::StringArray                m_heads;         ///< a table's column names (its rows are named by their first)
};

/** @brief One page: boxes of knobs, choices and switches bound to the host's parameters; a source's chip dropped on a
 *         knob modulates it, and the rows on a knob are arcs round it (04.12.2026, Empyrean's, plan G). */
class ParamPageView final : public juce::Component, public juce::DragAndDropTarget, private juce::Timer
{
public:
    /**
     * @brief Builds the page.
     * @param[in,out] proc     the processor
     * @param[in]     groups   the boxes
     * @param[in,out] live     the rings that show where a knob plays after the matrix (may be null)
     * @param[in]     actions  the controls' right-click menu (Modulate with ...; may be null)
     */
    ParamPageView( ZodiacalProcessor &proc, std::vector<ParamGroup> groups, frame::LiveRings *live,
                   const frame::ControlActions *actions = nullptr );
    ~ParamPageView() override;
    /** @brief Lays the tables out down the left (plan I), the boxes in rows beside them, each as wide as it needs. */
    void resized() override;
    /**
     * @brief The height the page needs at a width.
     * @param[in] width  pixels
     * @return pixels
     */
    int heightFor( int width ) const;
    /**
     * @brief A table's size (plan I phase 3).
     * @param[in] g  the group, a table
     * @return its box
     */
    juce::Point<int> tableSize( size_t g ) const;
    /** @return the width the tables take down the left, 0 when there are none */
    int tablesWidth() const;
    /**
     * @brief Draws the boxes and their titles.
     * @param[in,out] g  the graphics context
     */
    void paint( juce::Graphics &g ) override;
    /**
     * @brief The arcs of the rows on the knobs, and the knob a dragged source would modulate.
     * @param[in,out] g  the graphics context
     */
    void paintOverChildren( juce::Graphics &g ) override;
    /**
     * @brief Takes the dock's chips.
     * @param[in] d  the drag
     * @return true for a source
     */
    bool isInterestedInDragSource( const SourceDetails &d ) override;
    /**
     * @brief Marks the knob under the drag.
     * @param[in] d  the drag
     */
    void itemDragMove( const SourceDetails &d ) override;
    /**
     * @brief Nothing marked.
     * @param[in] d  the drag
     */
    void itemDragExit( const SourceDetails &d ) override;
    /**
     * @brief The source modulates the knob under it: a new row.
     * @param[in] d  the drag
     */
    void itemDropped( const SourceDetails &d ) override;
    /**
     * @brief Whether a parameter has a control on this page.
     * @param[in] id  the parameter
     * @return true then
     */
    bool holds( int id ) const;
    /** @return the page in words, for the help: every control with its range, its value and its sentence (EditorGuide.cpp) */
    juce::String describe() const;
    /**
     * @brief The box a parameter's control is in.
     * @param[in] id  the parameter
     * @return the box's title, "" when the page has it not
     */
    juce::String groupOf( int id ) const;

private:
    /** @brief The arcs move with their sources: a repaint while any row is on a knob here. */
    void timerCallback() override;
    /**
     * @brief The knob at a point that a row may target.
     * @param[in] p  the point
     * @return its parameter, -1 none
     */
    int targetAt( juce::Point<int> p ) const;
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
    ZodiacalProcessor                   &m_proc;       ///< whose matrix
    std::vector<ParamGroup>              m_groups;     ///< the boxes
    std::vector<std::vector<Control>>    m_controls;   ///< per box, its controls
    std::vector<juce::Rectangle<int>>    m_boxes;      ///< where the boxes are
    int                                  m_dropId = -1;   ///< the knob a dragged source is over, -1 none
    granular::ModSourceE m_dropSource = granular::ModSourceE::OFF;   ///< the source dragged
    bool                                 m_arcs = false;  ///< a row was on a knob at the last paint
};

/**
 * @brief Morph A - B (plan I phase 6, 04.12.2026; Empyrean's Morph page): its knobs, and the two slots it blends
 *        between -- each takes the sound as it plays or a preset from the bank.
 */
class MorphPage final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief Builds the page.
     * @param[in,out] proc     the processor
     * @param[in,out] live     the knobs' live rings
     * @param[in]     actions  the controls' right-click menu
     */
    MorphPage( ZodiacalProcessor &proc, frame::LiveRings *live, const frame::ControlActions *actions );
    ~MorphPage() override;
    /** @brief The knobs above, the slots under them. */
    void resized() override;
    /**
     * @brief The slots' box and its line.
     * @param[in,out] g  the graphics context
     */
    void paint( juce::Graphics &g ) override;

private:
    /** @brief The slots' names as they change. */
    void timerCallback() override;
    /**
     * @brief The bank as a menu for a slot.
     * @param[in] slot  0 or 1
     */
    void choosePreset( int slot );

    /** @brief One slot's row. */
    struct Slot
    {
        juce::Label      m_name;                                ///< what it holds
        juce::TextButton m_fromSound{ "From the sound" };       ///< takes the sound as it plays
        juce::TextButton m_fromPreset{ "From a preset ..." };   ///< takes a preset
    };
    ZodiacalProcessor   &m_proc;     ///< the processor
    ParamPageView        m_params;   ///< Morph, A - B, Glide
    Slot                 m_slots[2]; ///< A and B
    juce::Rectangle<int> m_box;      ///< the slots' box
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

/** @brief The bank's menu: says before it opens, so the player's presets can be read from their folder anew. */
class BankBox final : public juce::ComboBox
{
public:
    /** @brief Calls onBeforePopup, then opens the menu. */
    void showPopup() override
    {
        if ( onBeforePopup ) onBeforePopup();
        juce::ComboBox::showPopup();
    }
    std::function<void()> onBeforePopup;   ///< called before the menu opens
};

/** @brief The panel (see the file comment). */
class ZodiacalEditor final : public juce::AudioProcessorEditor,
                             public juce::DragAndDropContainer,
                             public juce::FileDragAndDropTarget,
                             private juce::Timer,
                             private juce::ChangeListener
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
    /** @brief The player's recordings may be dropped anywhere on the panel. @param[in] f the files @return ours */
    bool isInterestedInFileDrag( const juce::StringArray &f ) override { return OwnSounds::takes( f ); }
    /** @brief They play (OwnSounds). @param[in] f the files @param[in] x ignored @param[in] y ignored */
    void filesDropped( const juce::StringArray &f, int x, int y ) override
    {
        juce::ignoreUnused( x, y );
        m_own.drop( f );
    }
    /**
     * @brief The family's keys (frame::handleKey): Ctrl+Z, Ctrl+Y, Ctrl+K, Ctrl+S, Ctrl+O, F1, Esc, Shift+Esc for the
     *        panic; in the standalone Space (Autoplay) and F11 too. In EditorGuide.cpp, as what follows.
     * @param[in] key  the key
     * @return true when it was one of them
     */
    bool keyPressed( const juce::KeyPress &key ) override;

private:
    /** @name What explains the panel (EditorGuide.cpp, 25.12.2026)
     *  @{ */
    /** @brief Makes the info line, the header's five signs, the palette and the tour; last in the constructor. */
    void makeGuide();
    /** @brief Four times a second: what undo and redo would do, and the first steps on the first start. */
    void followGuide();
    /** @brief The settings changed: the overview, the picture behind. */
    void changeListenerCallback( juce::ChangeBroadcaster * ) override;
    /**
     * @brief A parameter for the info line: its name, its value, what moves it, its sentence.
     * @param[in]  id    the parameter
     * @param[out] name  receives its name
     * @param[out] text  receives the rest
     * @return false for an id that is no parameter
     */
    bool describeControl( int id, juce::String &name, juce::String &text );
    /**
     * @brief Shows the page a parameter's control is on and lights the control up (the search, the inspector's row).
     * @param[in] id  the parameter
     * @return false when no page has it
     */
    bool reveal( int id );
    /**
     * @brief Opens the help or shuts it: this page's controls, the keys, the manual's chapters.
     * @param[in] on  open
     */
    void showHelp( bool on );
    /** @brief The settings' menu under its sign. */
    void showSettings();
    /** @brief The panel with the settings' menu open and "Night and listening" beside it (the shot mode). @return it */
    juce::Image settingsPicture();
    /** @brief The first steps. */
    void startTour();
    /** @brief The search over everything (Ctrl+K). */
    void openPalette();
    /** @return what the search finds: actions, pages, knobs, the player's presets, journeys, the bank */
    std::vector<frame::CommandPalette::Command> paletteCommands();
    /** @brief Saves the player's preset playing; a factory preset asks for a name first. */
    void quickSave();
    /** @brief The standalone's window fills the screen, or no longer. */
    void toggleFullScreen();
    /** @return whether this is the standalone, not a plug-in in a host */
    bool standalone() const;
    /** @} */
    /** @brief Keeps the bank's menu on the program chosen and shows an engine error. */
    void timerCallback() override;
    /**
     * @brief Shows a page.
     * @param[in] index  the page
     */
    void showPage( int index );
    /** @brief Fills the bank's menu: the player's presets first ("Your presets"), then the factory's, grouped. */
    void fillBank();
    /** @brief The bank's menu shows what plays: the player's preset ("Yours: name") or the factory's. */
    void showBankSelection();
    /** @brief Shows the layers' mixer window, or hides it if it is showing (18.12.2026). */
    void toggleMixer();
    /** @brief The Save button's menu: save the player's preset playing, save as, load a file, the folder. */
    void showSaveMenu();
    /** @brief Saves the sound as a preset file, the place and name from a file chooser in the presets' folder. */
    void saveAs();
    /** @brief Plays a preset file chosen with a file chooser. */
    void loadFromFile();
    /**
     * @brief Plays one of the player's preset files and tells the player when it cannot.
     * @param[in] file  the file
     */
    void playUserFile( const juce::File &file );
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
    /**
     * @brief The size the window opens at (18.12.2026, after Noctuary 0401407 and Empyrean's startSize): the size the
     *        player left it at ("windowWidth", "windowHeight" in the settings), where a screen still holds it; nothing
     *        kept, the size it has always opened at (1180 x 880).
     * @return width and height in pixels
     */
    juce::Point<int> startSize() const;
    /**
     * @brief The inspector over the pages' bottom, or away.
     * @param[in] open  shown
     */
    void setInspector( bool open );

    ZodiacalProcessor                       &m_proc;          ///< the processor
    zodiacalui::Look                         m_look;          ///< the family's look in Zodiacal's colours
    frame::Backdrop                          m_backdrop;      ///< the picture behind
    juce::Rectangle<float>                   m_logoArea;      ///< where the logo is drawn
    juce::Label                              m_title;         ///< the name
    BankBox                                  m_bank;          ///< the player's presets and the factory's
    static constexpr int                     UserIdBase = 1 << 20;   ///< the player's presets' ids in m_bank: past it
    juce::TextButton                         m_prev{ "<" };   ///< the previous preset
    juce::TextButton                         m_next{ ">" };   ///< the next
    juce::TextButton                         m_browse{ "Browse" };   ///< opens the preset browser (21.11.2026)
    juce::ToggleButton                       m_auto{ "Autoplay" };   ///< the conductor
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> m_autoBinding;   ///< bound to Autoplay
    juce::TextButton                         m_fill{ "Fill" };     ///< the conductor fills its chord at once
    juce::TextButton                         m_panic{ "Panic" };   ///< everything silent
    juce::TextButton                         m_save{ "Save" };     ///< the player's presets: save, load (18.12.2026)
    juce::TextButton                         m_mixButton{ "Mix" }; ///< the layers' mixer (18.12.2026)
    /** @brief The layers' mixer window (a strip per layer: its levels, Mute, Solo), made on first use; hidden, not
     *         destroyed, when closed, and destroyed before the look and feel is let go. */
    std::unique_ptr<juce::DocumentWindow>    m_mixer;
    std::unique_ptr<juce::FileChooser>       m_chooser;       ///< the preset file chooser while it is open
    juce::String                             m_shownUser;     ///< the player's preset the menu shows, empty none
    juce::TextButton                         m_jamButton{ "Jam: off" };   ///< the family jam's menu (21.11.2026)
    juce::Label                              m_error;         ///< why the engine did not open
    GrainView                                m_view;          ///< the picture of what plays
    OwnSounds                                m_own;           ///< the player's recordings, in its corner (25.12.2026)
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
    static constexpr int                     StartWidth = 1180;    ///< the window's width at first, px
    static constexpr int                     StartHeight = 880;    ///< the window's height at first, px
    static constexpr int                     MinWidth = 960;       ///< the window's width at least, px
    static constexpr int                     MinHeight = 700;      ///< the window's height at least, px
    static constexpr int                     TitleFrom = 1120;   ///< the window's width from which the name is written
    static constexpr int                     IconWidth = 28;     ///< one of the header's five signs, px
    static constexpr int                     InfoHeight = 38;    ///< the info line: a line for the value, one for the words
    static constexpr int                     ErrorHeight = 22;   ///< the engine's error over the picture, px
    static constexpr int                     TourTicks = 6;      ///< timer ticks before the first steps (1.5 s)
    std::unique_ptr<MatrixView>              m_matrix;        ///< the matrix page
    std::vector<std::unique_ptr<juce::Component>> m_pages;    ///< the pages (parameter pages and the matrix)
    int                                      m_page = 0;      ///< the page shown
    juce::MidiKeyboardComponent              m_keyboard;      ///< the keyboard
    frame::ControlActions                    m_actions;       ///< the knobs' right-click menu (modulation at the knob)
    std::unique_ptr<ModDock>                 m_dock;          ///< the sources as chips (04.12.2026, plan G)
    std::unique_ptr<SourceInspector>         m_inspector;     ///< one source seen whole, over the pages' bottom
    int                                      m_shownProgram = -1;   ///< the program the menu shows
    juce::File                               m_shot;          ///< ZODIACAL_SHOT: the picture to write, then quit
    int                                      m_shotTicks = 0; ///< timer ticks since the shot mode began
    bool                                     m_shotPages = false;   ///< ... of every page
    juce::String                             m_shotWhat;            ///< ... with what over the panel
    bool m_rememberSize = false;   ///< resized() keeps the window's size for the next opening (not in the shot mode)
    frame::PresetBrowser m_browser{ zodiacalui::skin(), "Zodiacal" };   ///< the bank by name, group, star, never again
    using IconE = frame::IconButton::IconE;                              ///< the signs of the header's buttons
    frame::IconButton    m_undo{ IconE::UNDO, "Undo (Ctrl+Z)" };         ///< takes the last step back
    frame::IconButton    m_redo{ IconE::REDO, "Redo (Ctrl+Y)" };         ///< makes it again
    frame::IconButton    m_search{ IconE::SEARCH, "Search: any knob, preset, journey or action (Ctrl+K)" };   ///< palette
    frame::IconButton    m_help{ IconE::HELP, "Help: this page's knobs and the manual (F1)" };                ///< help
    frame::IconButton    m_settings{ IconE::SETTINGS, "Settings, the first steps, about" };                    ///< menu
    std::unique_ptr<frame::HelpView> m_helpView;                         ///< the help, made when first opened
    std::unique_ptr<frame::InfoLine> m_info;                             ///< what is under the mouse, along the bottom
    frame::CommandPalette m_palette{ zodiacalui::skin() };               ///< the search (Ctrl+K)
    frame::DeskLine       m_deskLine{ juce::Colour( 0xff1a2133 ), juce::Colour( 0xffcfd7e6 ) };   ///< what F6, F7, F8 did
    frame::Tour           m_tour{ zodiacalui::skin() };                  ///< the first steps
    int                   m_tourWait = 0;                                ///< timer ticks until them, -1 no longer
    juce::TooltipWindow  m_tips{ this, 700 };                            ///< the tooltips (the browser's marks, Fill)
};
