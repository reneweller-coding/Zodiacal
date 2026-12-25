/**
 * @file EditorGuide.cpp
 * @brief What explains the panel and takes back what one did (25.12.2026): the help, the info line, the search, the
 *        first steps, the settings' menu, the keys -- the family's (Frame.h), filled with Zodiacal's words.
 *
 * The words are written once: a knob's sentence in Core/src/Help.cpp (its tooltip, the info line, "This page" in the
 * help, the manual's tables), a chapter in Plugin/Resources/chapters.txt (the help, the manual). ZodiacalEditor's other
 * half is in PluginEditor.cpp.
 * @author Rene Weller
 */
#include "KnobMod.h"
#include "PluginEditor.h"
#include "ZodiacalData.h"

#include "granular/Help.h"
#include "granular/Presets.h"

#include <cmath>
#include <utility>

using granular::ParamDesc;
using granular::ParamIdE;
using granular::ParamKindE;

namespace
{
constexpr double GlyphWidth = 6.2;   ///< a letter of the info line, px on average (12.5 px Segoe UI)

/**
 * @brief A parameter's value in words, with its unit.
 * @param[in] proc  the processor
 * @param[in] id    the parameter
 * @return "0.50 s", "Chords", "on"
 */
juce::String valueText( ZodiacalProcessor &proc, ParamIdE id )
{
    const ParamDesc &d = granular::paramDesc( id );
    auto            *p = proc.state().getParameter( ZodiacalProcessor::paramId( id ) );
    if ( p == nullptr ) return {};
    if ( d.m_kind == ParamKindE::TOGGLE ) return p->getValue() >= 0.5f ? "on" : "off";
    return p->getCurrentValueAsText() + ( d.m_unit[0] ? juce::String( " " ) + d.m_unit : juce::String() );
}

/**
 * @brief A range in words, for the help's list of a page.
 * @param[in] d  the parameter's description
 * @return "0 .. 1", "0.5 .. 30 s", "on or off" or its choices
 */
juce::String rangeText( const ParamDesc &d )
{
    if ( d.m_kind == ParamKindE::TOGGLE ) return "on or off";
    juce::String s;
    if ( d.m_kind == ParamKindE::CHOICE )
    {
        for ( int k = 0; k < d.m_numChoices; ++k ) s << ( k > 0 ? ", " : "" ) << d.m_choices[k];
        return s;
    }
    s << d.m_min << " .. " << d.m_max;
    if ( d.m_unit[0] ) s << " " << d.m_unit;
    return s;
}

/**
 * @brief As many of a text's sentences as a line holds, at least the first.
 * @param[in] text   the sentences
 * @param[in] width  the line, px
 * @return them
 */
juce::String fitting( const juce::String &text, int width )
{
    const int room = static_cast<int>( width / GlyphWidth );
    int       end = text.length();
    while ( end > room )
    {
        const int dot = text.substring( 0, end - 1 ).lastIndexOf( ". " );
        if ( dot <= 0 ) break;
        end = dot + 1;
    }
    return text.substring( 0, end );
}

/** @brief The keys in words, for the help's topic and the settings' "Keys ...". @return a line each */
juce::String keysInWords()
{
    return "Space\tAutoplay on and off (the standalone)\n"
           "Ctrl+Z\tundo: a knob, a preset, a row of the matrix\n"
           "Ctrl+Y, Ctrl+Shift+Z\tredo\n"
           "Ctrl+K\tsearch: any knob, preset, journey or action\n"
           "Ctrl+S\tsave your preset\n"
           "Ctrl+O\tload a preset file\n"
           "F1\tthe help\n" +
           frame::NightDesk::keysText() +
           "F11\tfull screen (the standalone)\n"
           "Esc\tcloses the help, the inspector, the full screen\n"
           "Shift+Esc\tpanic: everything silent at once\n\n"
           "On every knob: double click for its default, right click for its modulation; hold Ctrl for a fine turn.";
}

/**
 * @brief The parameter pages in a component and everything in it.
 * @param[in]     c    where to look
 * @param[in,out] out  receives them
 */
void findPages( juce::Component *c, std::vector<ParamPageView *> &out )
{
    if ( c == nullptr ) return;
    if ( auto *p = dynamic_cast<ParamPageView *>( c ) ) out.push_back( p );
    for ( auto *child : c->getChildren() ) findPages( child, out );
}
}   // namespace

juce::String ParamPageView::describe() const
{
    juce::String s;
    for ( const ParamGroup &g : m_groups )
    {
        s << g.m_title.toUpperCase() << "\n\n";
        for ( const ParamIdE id : g.m_ids )
        {
            const ParamDesc &d = granular::paramDesc( id );
            s << d.m_name << "   (" << rangeText( d ) << "; now " << valueText( m_proc, id ) << ")\n"
              << granular::paramHelp( id ) << "\n\n";
        }
    }
    return s.trimEnd();
}

juce::String ParamPageView::groupOf( int id ) const
{
    for ( const ParamGroup &g : m_groups )
        for ( const ParamIdE i : g.m_ids )
            if ( static_cast<int>( i ) == id ) return g.m_title;
    return {};
}

bool ZodiacalEditor::standalone() const
{
    return m_proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
}

void ZodiacalEditor::makeGuide()
{
    addAndMakeVisible( m_undo );
    addAndMakeVisible( m_redo );
    addAndMakeVisible( m_search );
    addAndMakeVisible( m_help );
    addAndMakeVisible( m_settings );
    m_undo.onClick = [this] { m_proc.undo(); };
    m_redo.onClick = [this] { m_proc.redo(); };
    m_search.onClick = [this] { openPalette(); };
    m_help.onClick = [this] { showHelp( m_helpView == nullptr || !m_helpView->isVisible() ); };
    m_settings.onClick = [this] { showSettings(); };
    m_info = std::make_unique<frame::InfoLine>( zodiacalui::skin(), *this );
    m_info->m_describe = [this]( int id, juce::String &name, juce::String &text )
    { return describeControl( id, name, text ); };
    addAndMakeVisible( *m_info );
    addChildComponent( m_deskLine );
    m_proc.desk().m_onSay = [this]( const juce::String &text ) { m_deskLine.show( text ); };
    addChildComponent( m_palette );
    addChildComponent( m_tour );
    m_tour.m_onDone = [] { frame::Settings::of( ZodiacalProcessor::App ).setValue( "tourDone", "1" ); };
    frame::Settings::of( ZodiacalProcessor::App ).addChangeListener( this );   // the picture, the overview
    frame::keepKeysForEditor( *this );   // the keys stay the editor's (Space plays, not the switch last clicked)
    setWantsKeyboardFocus( true );
    followGuide();
}

void ZodiacalEditor::followGuide()
{
    const juce::String undo = m_proc.undoName(), redo = m_proc.redoName();
    m_undo.setEnabled( undo.isNotEmpty() );
    m_redo.setEnabled( redo.isNotEmpty() );
    m_undo.setTooltip( undo.isEmpty() ? juce::String( "Nothing to undo (Ctrl+Z)" ) : "Undo: " + undo + " (Ctrl+Z)" );
    m_redo.setTooltip( redo.isEmpty() ? juce::String( "Nothing to redo (Ctrl+Y)" ) : "Redo: " + redo + " (Ctrl+Y)" );
    // the first steps, once, on the first start (not in a test's run: the shot mode, GRANULAR_MUTE)
    if ( m_tourWait >= 0 && ++m_tourWait > TourTicks )
    {
        m_tourWait = -1;
        const bool test =
            !m_rememberSize || juce::SystemStats::getEnvironmentVariable( "GRANULAR_MUTE", {} ).isNotEmpty();
        if ( !test && standalone() && frame::Settings::of( ZodiacalProcessor::App ).value( "tourDone" ).isEmpty() )
            startTour();
    }
}

void ZodiacalEditor::changeListenerCallback( juce::ChangeBroadcaster * )
{
    showPage( m_page );   // the overview shown or folded away
    repaint();            // the picture behind
}

bool ZodiacalEditor::describeControl( int id, juce::String &name, juce::String &text )
{
    if ( id < 0 || id >= granular::NumParams ) return false;
    const auto       pid = static_cast<ParamIdE>( id );
    const ParamDesc &d = granular::paramDesc( pid );
    name = d.m_name;
    text = juce::String( d.m_group ) + "    now " + valueText( m_proc, pid );
    juce::String by;   // what moves it: the matrix's rows on it
    for ( int i = 0; i < granular::ModRows; ++i )
    {
        const granular::ModRow r = m_proc.modRow( i );
        if ( r.m_target != id || r.m_source == granular::ModSourceE::OFF ) continue;
        by << ( by.isEmpty() ? "    moved by " : ", " ) << granular::ModSourceNames[static_cast<int>( r.m_source )]
           << " " << ( r.m_depth >= 0.0f ? "+" : "" ) << juce::String( r.m_depth, 2 );
    }
    text << by << "\n" << fitting( granular::paramHelp( pid ), m_info != nullptr ? m_info->getWidth() - 24 : 1000 );
    return true;
}

bool ZodiacalEditor::reveal( int id )
{
    std::vector<juce::Component *> pages;
    for ( const auto &p : m_pages ) pages.push_back( p.get() );
    if ( !frame::revealControl( pages, [this]( int i ) { showPage( i ); }, id, zodiacalui::colour::Accent ) )
        return false;
    if ( m_info != nullptr ) m_info->showControl( id );
    return true;
}

bool ZodiacalEditor::keyPressed( const juce::KeyPress &key )
{
    if ( key == juce::KeyPress( juce::KeyPress::escapeKey, juce::ModifierKeys::shiftModifier, 0 ) )
    {   // as Empyrean's: no host takes Shift+Esc
        m_proc.engine().panic();
        return true;
    }
    if ( m_proc.desk().keyPressed( key ) ) return true;   // F6 like, F7 never again, F8 keep the last minutes
    frame::Keys k;
    if ( standalone() )
    {   // in a host, Space and F11 are the host's
        k.m_playStop = [this] { m_auto.triggerClick(); };
        k.m_fullScreen = [this] { toggleFullScreen(); };
    }
    k.m_undo = [this] { m_proc.undo(); };
    k.m_redo = [this] { m_proc.redo(); };
    k.m_help = [this] { showHelp( m_helpView == nullptr || !m_helpView->isVisible() ); };
    k.m_save = [this] { quickSave(); };
    k.m_open = [this] { loadFromFile(); };
    k.m_palette = [this] { openPalette(); };
    k.m_escape = [this]
    {
        if ( m_helpView != nullptr && m_helpView->isVisible() )
            showHelp( false );
        else if ( m_inspector != nullptr && m_inspector->isVisible() )
            setInspector( false );
        else if ( juce::Desktop::getInstance().getKioskModeComponent() != nullptr )
            toggleFullScreen();
    };
    return frame::handleKey( key, k );
}

void ZodiacalEditor::toggleFullScreen()
{
    if ( !standalone() ) return;
    auto &desk = juce::Desktop::getInstance();
    desk.setKioskModeComponent( desk.getKioskModeComponent() == nullptr ? getTopLevelComponent() : nullptr, false );
}

void ZodiacalEditor::quickSave()
{
    if ( m_proc.currentUserPreset().isEmpty() )
    {
        saveAs();
        return;
    }
    juce::String why;
    if ( !m_proc.saveUserPreset( m_proc.currentUserFile(), why ) )
        juce::AlertWindow::showMessageBoxAsync( juce::MessageBoxIconType::WarningIcon, "Save", "Not saved: " + why );
    else if ( m_info != nullptr )
        m_info->showText( "Saved: " + m_proc.currentUserPreset() );
}

void ZodiacalEditor::showHelp( bool on )
{
    if ( on && m_helpView == nullptr )
    {
        m_helpView = std::make_unique<frame::HelpView>(
            juce::String::fromUTF8( ZodiacalData::chapters_txt, ZodiacalData::chapters_txtSize ), zodiacalui::skin() );
        m_helpView->m_onClose = [this] { showHelp( false ); };
        m_helpView->m_extraTopics = [this]
        {
            std::vector<std::pair<juce::String, juce::String>> t;
            juce::String                                       text;
            std::vector<ParamPageView *>                       views;
            findPages( m_pages[static_cast<size_t>( m_page )].get(), views );
            for ( const ParamPageView *v : views ) text << ( text.isEmpty() ? "" : "\n\n" ) << v->describe();
            if ( text.isNotEmpty() ) t.emplace_back( "This page: " + m_tabs[m_page]->getButtonText(), text );
            t.emplace_back( "Keys", keysInWords() );
            return t;
        };
        addChildComponent( *m_helpView );
    }
    if ( m_helpView == nullptr ) return;
    m_help.setToggleState( on, juce::dontSendNotification );
    if ( on )
    {
        m_helpView->setBounds( getLocalBounds() );   // first: a text set at no width begins scrolled past its first line
        m_helpView->refresh();
        m_helpView->toFront( false );
    }
    m_helpView->setVisible( on );
    if ( on )
        m_helpView->grabKeyboardFocus();
    else
        grabKeyboardFocus();
}

void ZodiacalEditor::showSettings()
{
    frame::SettingsMenu m;
    m.m_app = ZodiacalProcessor::App;
    m.m_version = JucePlugin_VersionString;
    m.m_canFullScreen = [this] { return standalone(); };
    m.m_isFullScreen = [] { return juce::Desktop::getInstance().getKioskModeComponent() != nullptr; };
    m.m_toggleFullScreen = [this] { toggleFullScreen(); };
    m.m_setWindowScale = [this]( float k )
    {
        if ( juce::Desktop::getInstance().getKioskModeComponent() == nullptr )
            setSize( std::max( MinWidth, juce::roundToInt( static_cast<float>( StartWidth ) * k ) ),
                     std::max( MinHeight, juce::roundToInt( static_cast<float>( StartHeight ) * k ) ) );
    };
    m.m_headset = false;   // no hands from a headset here
    m.m_keys = keysInWords();   // the family's list names keys that do nothing here (Ctrl+E, MIDI learn)
    m.m_moreItems = [this]( juce::PopupMenu &menu )
    {
        menu.setLookAndFeel( &m_look );
        m_proc.desk().fillMenu( menu );   // the sleep timer, the night's curve, quiet listening, the tape, the list
        if ( standalone() )
        {   // a failed card is dead for this process: only a new one plays again (Relaunch.h)
            const bool on = frame::Settings::of( ZodiacalProcessor::App ).value( "relaunch", "1" ).getIntValue() != 0;
            menu.addItem( "Start again by itself when the graphics card fails", true, on,
                          [on] { frame::Settings::of( ZodiacalProcessor::App ).setValue( "relaunch", on ? "0" : "1" ); } );
        }
        menu.addItem( "Search: any knob, preset, journey or action (Ctrl+K) ...", [this] { openPalette(); } );
        menu.addItem( "The first steps (the tour)", [this] { startTour(); } );
        menu.addItem( "Help (F1)", [this] { showHelp( true ); } );
    };
    m.m_about = [this]
    {
        const std::string error = m_proc.engineError();
        return juce::String(
                   "The granular ambient synth: grains of Noctuary's sample library, chosen and played on the "
                   "graphics card.\n" ) +
               ( error.empty() ? juce::String() : "The engine is not running: " + juce::String( error ) );
    };
    m.show( m_settings );
}

juce::Image ZodiacalEditor::settingsPicture()
{
    juce::Image img = createComponentSnapshot( getLocalBounds() );
    // the window of the menu opened last, drawn into the picture; it goes with the program
    auto draw = [&img]( juce::Point<int> topRight )
    {
        auto &desk = juce::Desktop::getInstance();
        for ( int i = desk.getNumComponents() - 1; i >= 0; --i )
        {
            juce::Component *menu = desk.getComponent( i );
            if ( menu->getName() != "menu" ) continue;   // JUCE's name for it; its four shadows are windows too
            const juce::Point<int> at( topRight.x - menu->getWidth(), topRight.y );
            juce::Graphics         g( img );
            g.drawImageAt( menu->createComponentSnapshot( menu->getLocalBounds() ), at.x, at.y );
            return at;
        }
        return topRight;
    };
    showSettings();
    const juce::Point<int> at = draw( { m_settings.getRight(), m_settings.getBottom() + 4 } );
    juce::PopupMenu        menu;
    m_proc.desk().fillMenu( menu );
    juce::PopupMenu::MenuItemIterator it( menu );
    if ( it.next() && it.getItem().subMenu != nullptr )
    {   // "Night and listening", open beside it
        juce::PopupMenu night( *it.getItem().subMenu );
        night.setLookAndFeel( &getLookAndFeel() );
        night.showMenuAsync( juce::PopupMenu::Options().withTargetComponent( &m_settings ) );
        draw( { at.x - 4, at.y } );
    }
    return img;
}

void ZodiacalEditor::startTour()
{
    if ( m_helpView != nullptr && m_helpView->isVisible() ) showHelp( false );
    setInspector( false );
    showPage( 0 );
    std::vector<frame::Tour::Step> s;
    s.push_back(
        { &m_auto, "Autoplay",
          "The conductor plays by itself: chords in just intonation that change one voice at a time. It is on from "
          "the start; Space switches it in the standalone. Play the keys over it, or alone." } );
    s.push_back(
        { &m_bank, juce::String( granular::numPresets() ) + " presets",
          "Choose one here, step with the arrows, or open Browse: by name, group and mood, by your stars and the "
          "ones played lately. The first notes of a new palette come when its recordings are on the card." } );
    s.push_back( { &m_view, "What plays",
                   "On the left the palette's recordings, cut into units, lit where one has just been chosen. On the "
                   "right every grain as it is born: across its place between left and right, up its pitch, its colour "
                   "who plays it." } );
    if ( !m_sections.empty() && !m_tabs.isEmpty() )
        s.push_back(
            { m_pages[static_cast<size_t>( m_page )].get(), "The pages",
              "Sound is what the grains are made of, Space where they stand, Modulation what moves them, Harmony who "
              "plays, and Journeys a whole night of presets, one gliding into the next." } );
    s.push_back(
        { m_dock.get(), "What moves the knobs",
          "Drag one of these sources onto a knob and it modulates it; a right click on the knob lists what is on "
          "it. Click a source to see it move." } );
    s.push_back(
        { &m_search, "Search (Ctrl+K)",
          "Type a few letters to find any knob -- its page opens and it lights up; \"cutoff 800\" sets it -- any "
          "preset, journey or action." } );
    if ( m_info != nullptr )
        s.push_back(
            { m_info.get(), "The info line",
              "Point at any control: what it does, how it stands and what moves it are told here. F1 opens the whole "
              "manual." } );
    s.push_back(
        { &m_undo, "Nothing is lost",
          "Ctrl+Z takes back a knob, a preset or a row of the matrix, Ctrl+Y makes it again. Save keeps a sound as "
          "your own preset." } );
    m_tour.start( std::move( s ) );
}

void ZodiacalEditor::openPalette()
{
    if ( m_helpView != nullptr && m_helpView->isVisible() ) showHelp( false );
    m_palette.setBounds( getLocalBounds() );
    m_palette.open( paletteCommands() );
}

std::vector<frame::CommandPalette::Command> ZodiacalEditor::paletteCommands()
{
    std::vector<frame::CommandPalette::Command> c;
    auto action = [&c]( const juce::String &title, const juce::String &detail, std::function<void()> f )
    { c.push_back( { title, detail, "Action", false, [f = std::move( f )]( const juce::String & ) { f(); } } ); };
    action( "Autoplay on / off", "the conductor (Space in the standalone)", [this] { m_auto.triggerClick(); } );
    action( "Fill", "the conductor fills its chord at once", [this] { m_proc.engine().requestFill(); } );
    action( "Panic", "everything silent at once (Shift+Esc)", [this] { m_proc.engine().panic(); } );
    action( "Undo", m_proc.undoName().isEmpty() ? juce::String( "nothing yet" ) : m_proc.undoName(),
            [this] { m_proc.undo(); } );
    action( "Redo", m_proc.redoName().isEmpty() ? juce::String( "nothing yet" ) : m_proc.redoName(),
            [this] { m_proc.redo(); } );
    action( "Browse presets", "by name, group, star, recent", [this] { openBrowser(); } );
    action( "Mixer: show or hide", "the layers, each with its levels, Mute and Solo", [this] { toggleMixer(); } );
    action( "Save", "your own preset (Ctrl+S)", [this] { quickSave(); } );
    action( "Save as ...", "your own preset under a new name", [this] { saveAs(); } );
    action( "Load a preset file ...", "one of yours (Ctrl+O)", [this] { loadFromFile(); } );
    action( "Stop the journey", "the sound stays where it is", [this] { m_proc.stopJourney(); } );
    action( "My recordings ...", "a folder or files of your own instead of the palette", [this] { m_own.triggerClick(); } );
    action( "Like this preset", "the browser's star (F6)", [this] { m_proc.desk().rateNow( 1 ); } );
    action( "Never this preset again", "the arrows and the journeys pass it by (F7)",
            [this] { m_proc.desk().rateNow( -1 ); } );
    action( "Keep the last minutes", "what has just sounded, as a file (F8)", [this] { m_proc.desk().keepNow(); } );
    action( "Sleep timer: silent in an hour", "more in the settings, Night and listening",
            [this] { m_proc.desk().setSleep( 60 ); } );
    action( "Sleep timer: off", "a faded sound comes back", [this] { m_proc.desk().setSleep( 0 ); } );
    using RT = frame::Settings::JamRoleE;
    action( "Jam: off", "the family jam", [this] { m_proc.setJamRole( RT::OFF ); } );
    action( "Jam: lead", "the others follow this root and hear its notes", [this] { m_proc.setJamRole( RT::LEAD ); } );
    action( "Jam: follow", "the root kept on the leader's", [this] { m_proc.setJamRole( RT::FOLLOW ); } );
    action( "Help", "the manual (F1)", [this] { showHelp( true ); } );
    action( "Settings", "the menu", [this] { showSettings(); } );
    action( "The first steps", "the tour again", [this] { startTour(); } );
    for ( int t = 0; t < m_tabs.size(); ++t )
        c.push_back( { "Page: " + m_tabs[t]->getButtonText(), "show it", "Page", false,
                       [this, t]( const juce::String & ) { showPage( t ); } } );
    // every knob where it is: its page and its box, the first page that shows it
    std::vector<juce::String> where( static_cast<size_t>( granular::NumParams ) );
    for ( int t = m_tabs.size() - 1; t >= 0; --t )
    {
        std::vector<ParamPageView *> views;
        findPages( m_pages[static_cast<size_t>( t )].get(), views );
        for ( const ParamPageView *v : views )
            for ( int id = 0; id < granular::NumParams; ++id )
                if ( v->holds( id ) )
                    where[static_cast<size_t>( id )] = m_tabs[t]->getButtonText() + " / " + v->groupOf( id );
    }
    for ( int id = 0; id < granular::NumParams; ++id )
    {
        if ( where[static_cast<size_t>( id )].isEmpty() ) continue;
        const auto pid = static_cast<ParamIdE>( id );
        c.push_back( { granular::hostName( pid ), where[static_cast<size_t>( id )], "Control",
                       granular::paramDesc( pid ).m_kind == ParamKindE::FLOAT,
                       [this, id, pid]( const juce::String &number )
                       {
                           if ( number.isNotEmpty() ) m_proc.setByHand( pid, number.getFloatValue() );
                           reveal( id );
                       } } );
    }
    m_proc.refreshUserPresets();
    for ( const auto &u : m_proc.userPresets() )
        c.push_back( { u.m_name, "your preset", "Yours", false,
                       [this, f = u.m_file]( const juce::String & ) { playUserFile( f ); } } );
    for ( int i = 0; i < granular::numBuiltinJourneys(); ++i )
        if ( granular::Journey j; j.parse( granular::builtinJourneyText( i ) ) )
            c.push_back( { juce::String( j.m_name ),
                           juce::String( j.m_steps.size() ) + " presets, one gliding into the next", "Journey", false,
                           [this, i]( const juce::String & )
                           {
                               m_proc.startJourney( i );
                               for ( int t = 0; t < m_tabs.size(); ++t )
                                   if ( m_tabs[t]->getButtonText() == "Journeys" ) showPage( t );
                           } } );
    for ( int i = 0; i < granular::numPresets(); ++i )
        c.push_back( { granular::factoryPreset( i ).m_name, granular::factoryPreset( i ).m_group, "Preset", false,
                       [this, i]( const juce::String & ) { m_proc.setCurrentProgram( i ); } } );
    return c;
}
