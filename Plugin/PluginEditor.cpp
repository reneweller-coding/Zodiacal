/**
 * @file PluginEditor.cpp
 * @brief The panel (PluginEditor.h).
 * @author Rene Weller
 */
#include "PluginEditor.h"

#include "CastView.h"
#include "KnobMod.h"
#include "MapView.h"

#include "Theme.h"
#include "granular/Help.h"
#include "granular/Presets.h"

using granular::ParamIdE;
using P = granular::ParamIdE;   ///< short for the pages' lists
using F = frame::FamilyE;       ///< short for the boxes' families

namespace
{
constexpr int KnobWidth = 74;     ///< a knob's cell
constexpr int CellHeight = 96;    ///< a cell's height
constexpr int BoxTitle = 22;      ///< a box's title
constexpr int HeaderHeight = 48;  ///< the header
constexpr int MatrixRow = 27;     ///< a matrix row's height
constexpr int ChoiceCell = 124;   ///< a menu's cell on the parameter pages

/** @return the pages: their names and boxes */
std::vector<std::pair<juce::String, std::vector<ParamGroup>>> pages()
{
    return {
        { "Grains",
          { { "Corpus", F::SOURCE, { P::PALETTE, P::PALETTE_CLIPS, P::PALETTE_SEED } },
            { "Grains", F::SOURCE, { P::DENSITY, P::LENGTH, P::REVERSE } },
            { "Voice", F::ENVELOPE, { P::ATTACK, P::DECAY, P::SUSTAIN, P::RELEASE, P::VELOCITY, P::VEL_ATTACK } },
            // plan I phase 5 (04.12.2026): Noctuary's Expression, the hands on the played notes
            { "Expression",
              F::MOTION,
              { P::MPE_ON, P::BEND_RANGE, P::PRESS_LEVEL, P::PRESS_BRIGHT, P::PRESS_NEAR, P::SLIDE_CUTOFF } } } },
        { "Selection",
          { { "Scan", F::SOURCE, { P::COHERENCE, P::SCAN, P::SPRAY } },
            { "Fit", F::FILTER, { P::HARMONY, P::CHORD, P::SHIFT, P::REGISTER } },
            { "Timbre", F::FILTER, { P::BRIGHT, P::NOISE, P::FOCUS, P::VARIETY, P::CALM } },
            { "Pitch", F::FILTER, { P::DETUNE, P::OCTAVES } },
            // plan I phase 2 (04.12.2026): Noctuary's voice filter, on the voices' sum
            { "Filter",
              F::FILTER,
              { P::FILTER_ON, P::FILTER_MODEL, P::CUTOFF, P::FILTER_RESONANCE, P::FILTER_ENV, P::KEY_TRACK,
                P::FILTER_DRIFT, P::FILTER_DRIVE, P::FILTER_MORPH } } } },
        { "Motion",
          { { "Swarm", F::MOTION, { P::SWARM, P::SWARM_RATE, P::WIDTH, P::SOURCE_WIDTH } },
            { "Drops", F::ENVELOPE, { P::DROPS, P::DROP_LENGTH, P::DROP_LEVEL, P::DROP_HEIGHT } } } },
        { "Conductor",   // 04.12.2026: "Harmony" until then (the family's names: the headings over the tabs)
          { { "Conductor",
              F::MOTION,
              { P::AUTO, P::AUTO_MODE, P::AUTO_NOTES, P::AUTO_RATE, P::AUTO_LOW, P::AUTO_HIGH, P::CONSONANCE,
                P::WANDER } },
            { "Tuning", F::FILTER, { P::SCALE, P::ROOT, P::KEY_MAP, P::REF_PITCH, P::PURITY, P::CHORD_MASK } },
            // plan I phase 4 (04.12.2026): Noctuary's tuning, the rest of it
            { "Pitch", F::FILTER, { P::TRANSPOSE, P::TIDE, P::TIDE_PERIOD, P::PORTAMENTO } },
            { "Floor", F::ENVELOPE,
              { P::FLOOR, P::GROUND, P::GROUND_LENGTH, P::SUB, P::SUB_TONE, P::SUB_CEILING, P::FLOOR_SPREAD } },
            { "Bed", F::ENVELOPE, { P::BED, P::BED_LENGTH } } } },
        { "Chords",   // 04.12.2026: "Conductor" until then (its holds, chords, voicing)
          { { "Holds", F::MOTION, { P::BRAIN_HOLD_MIN, P::BRAIN_HOLD_MAX, P::BRAIN_BASS_HOLD } },
            { "Chords",
              F::MOTION,
              { P::BRAIN_FRAME, P::PIECE_FORM, P::BRAIN_PACE, P::AUTO_LEAD, P::AUTO_TENSION, P::AUTO_ROOT_MOVE,
                P::BRAIN_ROOT_EVERY } },
            { "Brain 2",
              F::MOTION,
              { P::BRAIN2_ON, P::BRAIN2_INTERVAL, P::BRAIN2_NOTES, P::BRAIN2_RATE, P::BRAIN2_ANSWER } },
            { "Voicing", F::FILTER, { P::BRAIN_LAYERS, P::BRAIN_TOP_SOFT, P::BRAIN_THIRDS, P::BRAIN_SEVENTH } },
            { "Character",
              F::MOTION,
              { P::BRAIN_SMOOTH, P::BRAIN_HARMONIC, P::BRAIN_KEY, P::BRAIN_EVEN, P::BRAIN_SPACING, P::BRAIN_CASCADE,
                P::BRAIN_SURPRISE, P::BRAIN_HOMEOSTAT, P::BRAIN_DEJAVU, P::BRAIN_LOOP, P::BRAIN_SPREAD,
                P::BRAIN_BIAS } } } },
        { "Near",   // 04.12.2026: "Figures" until then (its near events and figures play on the near voices)
          { { "Figures",
              F::MOTION,
              { P::FIGURES, P::FIGURE_EVERY, P::FIGURE_NOTES, P::FIGURE_PACE, P::FIGURE_CHANGE, P::FIGURE_REGISTER } },
            { "Sound",
              F::ENVELOPE,
              { P::FIGURE_LEVEL, P::FIGURE_ATTACK, P::FIGURE_RELEASE, P::FIGURE_DEPTH, P::FIGURE_PURE } },
            { "Near Events",
              F::MOTION,
              { P::NEAR_KIND, P::NEAR_COLOUR, P::NEAR_RATE, P::NEAR_LENGTH, P::NEAR_GLIDE, P::NEAR_APPROACH,
                P::NEAR_STEPS, P::NEAR_STEP, P::NEAR_MUTATION, P::NEAR_SCATTER } } } },
        { "Space",
          { { "Distance", F::SPACE, { P::DISTANCE, P::PLANE_DEPTH } },
            { "Resonance", F::FILTER, { P::RESONANCE, P::RING } },
            { "Near", F::SPACE, { P::NEAR_MIX, P::NEAR_DECAY, P::EARLY, P::HAAS, P::HAAS_TIME } },
            { "Hall",
              F::SPACE,
              { P::HALL_MODE, P::HALL_SIZE, P::HALL_DECAY, P::HALL_DAMP, P::HALL_TAIL_CUT, P::HALL_PREDELAY,
                P::HALL_SEND } },
            { "Far",
              F::SPACE,
              { P::FAR_LOWCUT, P::DIFFUSE, P::UNMASK, P::FAR_WIDTH, P::FAR_ROTATE, P::ENVELOP, P::FAR_MID_LOWCUT,
                P::FAR_COMOD } },
            { "Room", F::SPACE, { P::ROOM, P::ROOM_IMPULSE, P::ROOM_PREDELAY, P::ROOM_TONE, P::ROOM_TO_FAR } } } },
        // 02.12.2026: four sounds of space (Sky.h)
        { "Sky",
          { { "Saturn Radio", F::MOTION, { P::SATURN, P::SATURN_RATE, P::SATURN_BAND, P::SATURN_STORMS } },
            { "Perseus", F::SOURCE, { P::PERSEUS, P::PERSEUS_SWELL, P::PERSEUS_BEND } },
            { "Starlight", F::FILTER, { P::KEPLER, P::KEPLER_TRANSIT, P::KEPLER_DEPTH, P::KEPLER_FLARES } },
            { "Plasma", F::SPACE, { P::PLASMA, P::PLASMA_WIDTH, P::PLASMA_EVENTS } } } },
        { "Effects",   // 04.12.2026: "Echoes" until then
          { { "Blur", F::FILTER, { P::BLUR, P::BLUR_SMEAR } },
            { "Ensemble", F::MOTION, { P::ENS_MIX, P::ENS_DEPTH, P::ENS_RATE } },
            { "Delay",
              F::SPACE,
              { P::ECHO, P::ECHO_TIME, P::ECHO_TIME_R, P::ECHO_FEEDBACK, P::ECHO_CROSS, P::ECHO_DAMP, P::ECHO_TO_FAR,
                P::ECHO_DUCK } },
            { "Delay 2",
              F::SPACE,
              { P::ECHO2, P::ECHO2_TIME, P::ECHO2_TIME_R, P::ECHO2_FEEDBACK, P::ECHO2_DAMP, P::ECHO2_TO_FAR } },
            { "Loop", F::MOTION, { P::LOOP_MIX, P::LOOP_TIME, P::LOOP_FEEDBACK, P::LOOP_TONE, P::LOOP_TO_FAR } } } },
        // Mix stays a page of its own (04.12.2026): on Effects it made four rows, and every page is as high as the
        // highest -- the pictures above would have shrunk by half on all of them
        { "Mix",
          { { "Feedback", F::MOTION, { P::FB_BUS, P::FB_TONE, P::FB_DRIVE, P::FB_TAPE } },
            { "Patina", F::FILTER, { P::PATINA, P::PATINA_WOW, P::PATINA_HISS, P::PATINA_AGE } },
            { "Master",
              F::SPACE,
              { P::BASS_MONO, P::STEREO_WIDTH, P::IMAGE, P::BALANCE, P::LEVELER, P::TAME, P::MASTER } } } },
        // plan I phase 3 (04.12.2026): the LFOs and envelopes as tables, a row each -- their phase, depth, sync and
        // mode as Noctuary's, in the place their two knobs had
        { "LFOs",
          { { "LFOs", F::MOTION, { P::LFO1_SHAPE, P::LFO1_RATE, P::LFO1_PHASE, P::LFO1_DEPTH, P::LFO1_SYNC, P::LFO1_MODE, P::LFO2_SHAPE, P::LFO2_RATE, P::LFO2_PHASE, P::LFO2_DEPTH, P::LFO2_SYNC, P::LFO2_MODE, P::LFO3_SHAPE, P::LFO3_RATE, P::LFO3_PHASE, P::LFO3_DEPTH, P::LFO3_SYNC, P::LFO3_MODE, P::LFO4_SHAPE, P::LFO4_RATE, P::LFO4_PHASE, P::LFO4_DEPTH, P::LFO4_SYNC, P::LFO4_MODE, P::LFO5_SHAPE, P::LFO5_RATE, P::LFO5_PHASE, P::LFO5_DEPTH, P::LFO5_SYNC, P::LFO5_MODE, P::LFO6_SHAPE, P::LFO6_RATE, P::LFO6_PHASE, P::LFO6_DEPTH, P::LFO6_SYNC, P::LFO6_MODE, P::LFO7_SHAPE, P::LFO7_RATE, P::LFO7_PHASE, P::LFO7_DEPTH, P::LFO7_SYNC, P::LFO7_MODE, P::LFO8_SHAPE, P::LFO8_RATE, P::LFO8_PHASE, P::LFO8_DEPTH, P::LFO8_SYNC, P::LFO8_MODE }, 6,
              { "Shape", "Rate", "Phase", "Depth", "Sync", "Mode" } },
            { "Clock", F::MOTION, { P::CLOCK_SOURCE, P::TEMPO } },
            { "Chaos", F::MOTION, { P::CHAOS_PERIOD, P::COUPLING, P::CHORD_FADE } } } },
        { "Sources",
          { { "Envelopes", F::ENVELOPE, { P::ENV1_SHAPE, P::ENV1_RATE, P::ENV1_DEPTH, P::ENV1_SYNC, P::ENV2_SHAPE, P::ENV2_RATE, P::ENV2_DEPTH, P::ENV2_SYNC, P::ENV3_SHAPE, P::ENV3_RATE, P::ENV3_DEPTH, P::ENV3_SYNC, P::ENV4_SHAPE, P::ENV4_RATE, P::ENV4_DEPTH, P::ENV4_SYNC, P::ENV5_SHAPE, P::ENV5_RATE, P::ENV5_DEPTH, P::ENV5_SYNC, P::ENV6_SHAPE, P::ENV6_RATE, P::ENV6_DEPTH, P::ENV6_SYNC }, 4,
              { "Shape", "Speed", "Depth", "Sync" } },
            { "Macros 1-4", F::SOURCE, { P::MACRO1, P::MACRO2, P::MACRO3, P::MACRO4 } },
            { "Macros 5-8", F::SOURCE, { P::MACRO5, P::MACRO6, P::MACRO7, P::MACRO8 } },
            { "Lenia", F::MOTION, { P::LENIA_RATE, P::LENIA_GROWTH } },
            { "Reservoir", F::MOTION, { P::RES_CHAOS, P::RES_MEMORY, P::RES_INPUT } },
            { "Risset", F::MOTION, { P::RISSET_RATE, P::RISSET_TIME, P::RISSET_WAY } } } },
    };
}

/**
 * @brief The width a control's cell needs.
 * @param[in] id  the parameter
 * @return pixels
 */
int cellWidth( ParamIdE id )
{
    return granular::paramDesc( id ).m_kind == granular::ParamKindE::CHOICE ? ChoiceCell : KnobWidth;
}

constexpr int TableRow = 26;     ///< a table's row (plan I phase 3)
constexpr int TableHead = 18;    ///< its column names
constexpr int TableLabel = 58;   ///< its rows' names

/**
 * @brief A table cell's width.
 * @param[in] id  the parameter
 * @return pixels
 */
int tableCell( ParamIdE id )
{
    return granular::paramDesc( id ).m_kind == granular::ParamKindE::CHOICE ? 108 : 86;
}

/**
 * @brief The bank as a menu (Morph A - B's slots): a menu per group, in it one per mood, as the header's (fillBank).
 * @return the menu, a preset's id its index + 1
 */
juce::PopupMenu bankMenu()
{
    juce::PopupMenu root, groupMenu, moodMenu;
    juce::String    group, mood;
    auto            closeMood = [&]()
    {
        if ( moodMenu.getNumItems() > 0 ) groupMenu.addSubMenu( mood, moodMenu );
        moodMenu = juce::PopupMenu();
    };
    auto closeGroup = [&]()
    {
        closeMood();
        if ( groupMenu.getNumItems() > 0 ) root.addSubMenu( group, groupMenu );
        groupMenu = juce::PopupMenu();
    };
    for ( int i = 0; i < granular::numPresets(); ++i )
    {
        const auto        &p = granular::factoryPreset( i );
        const juce::String full( p.m_group );
        const juce::String g = full.upToFirstOccurrenceOf( "/", false, false );
        const juce::String m = full.fromFirstOccurrenceOf( "/", false, false );
        if ( g != group )
        {
            closeGroup();
            group = g;
            mood = m;
        }
        else if ( m != mood )
        {
            closeMood();
            mood = m;
        }
        ( m.isEmpty() ? groupMenu : moodMenu ).addItem( i + 1, p.m_name );
    }
    closeGroup();
    return root;
}
}   // namespace

ParamPageView::ParamPageView( ZodiacalProcessor &proc, std::vector<ParamGroup> groups, frame::LiveRings *live,
                              const frame::ControlActions *actions )
    : m_proc( proc ), m_groups( std::move( groups ) )
{
    for ( const auto &grp : m_groups )
    {
        std::vector<Control> row;
        const bool           table = grp.m_columns > 0;
        for ( ParamIdE id : grp.m_ids )
        {
            const auto &d = granular::paramDesc( id );
            Control     c;
            c.m_id = id;
            const juce::String key = ZodiacalProcessor::paramId( id );
            if ( table && d.m_kind == granular::ParamKindE::FLOAT )
            {   // a table's number: a bar with its value in it, as the matrix's depths
                auto bar = std::make_unique<frame::Knob>( juce::Slider::LinearBar, juce::Slider::TextBoxLeft, actions,
                                                          static_cast<int>( id ) );
                c.m_slider = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>( proc.state(), key, *bar );
                bar->setTextValueSuffix( d.m_unit[0] ? juce::String( " " ) + d.m_unit : juce::String() );
                bar->setNumDecimalPlacesToDisplay( 3 );
                bar->setTooltip( granular::paramHelp( id ) );
                c.m_widget = std::move( bar );
                addAndMakeVisible( *c.m_widget );
                row.push_back( std::move( c ) );
                continue;
            }
            if ( d.m_kind == granular::ParamKindE::CHOICE )
            {
                auto box = std::make_unique<frame::Choice>( actions, static_cast<int>( id ) );
                for ( int k = 0; k < d.m_numChoices; ++k ) box->addItem( d.m_choices[k], k + 1 );
                c.m_combo = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>( proc.state(), key, *box );
                c.m_widget = std::move( box );
            }
            else if ( d.m_kind == granular::ParamKindE::TOGGLE )
            {
                auto sw = std::make_unique<frame::Switch>( actions, static_cast<int>( id ) );
                sw->setButtonText( d.m_name );
                c.m_button = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>( proc.state(), key, *sw );
                c.m_widget = std::move( sw );
            }
            else
            {
                auto knob = std::make_unique<frame::Knob>( juce::Slider::RotaryHorizontalVerticalDrag,
                                                           juce::Slider::TextBoxBelow, actions, static_cast<int>( id ) );
                knob->setTextBoxStyle( juce::Slider::TextBoxBelow, false, KnobWidth - 6, 16 );
                c.m_slider = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>( proc.state(), key, *knob );
                knob->setTextValueSuffix( d.m_unit[0] ? juce::String( " " ) + d.m_unit : juce::String() );
                if ( live != nullptr && granular::isModTarget( id ) ) live->add( *knob, static_cast<int>( id ) );
                c.m_widget = std::move( knob );
            }
            if ( d.m_kind != granular::ParamKindE::TOGGLE && !table )
            {
                c.m_label = std::make_unique<juce::Label>( juce::String(), d.m_name );
                c.m_label->setJustificationType( juce::Justification::centred );
                c.m_label->setFont( juce::FontOptions( 12.0f ) );
                c.m_label->setColour( juce::Label::textColourId, zodiacalui::colour::Dim );
                addAndMakeVisible( *c.m_label );
            }
            if ( auto *tip = dynamic_cast<juce::SettableTooltipClient *>( c.m_widget.get() ) )
                tip->setTooltip( granular::paramHelp( id ) );
            addAndMakeVisible( *c.m_widget );
            row.push_back( std::move( c ) );
        }
        m_controls.push_back( std::move( row ) );
    }
    startTimerHz( 15 );
}

ParamPageView::~ParamPageView() = default;

void ParamPageView::timerCallback()
{
    if ( isShowing() && m_arcs ) repaint();
}

bool ParamPageView::holds( int id ) const
{
    for ( const auto &row : m_controls )
        for ( const auto &c : row )
            if ( static_cast<int>( c.m_id ) == id ) return true;
    return false;
}

int ParamPageView::targetAt( juce::Point<int> p ) const
{
    for ( const auto &row : m_controls )
        for ( const auto &c : row )
            if ( dynamic_cast<juce::Slider *>( c.m_widget.get() ) != nullptr &&
                 c.m_widget->getBounds().expanded( 4 ).contains( p ) && knobmod::canTarget( static_cast<int>( c.m_id ) ) )
                return static_cast<int>( c.m_id );
    return -1;
}

bool ParamPageView::isInterestedInDragSource( const SourceDetails &d )
{
    return knobmod::sourceOfDrag( d.description ) != granular::ModSourceE::OFF;
}

void ParamPageView::itemDragMove( const SourceDetails &d )
{
    const int id = targetAt( d.localPosition );
    if ( id == m_dropId ) return;
    m_dropId = id;
    m_dropSource = knobmod::sourceOfDrag( d.description );
    repaint();
}

void ParamPageView::itemDragExit( const SourceDetails & )
{
    m_dropId = -1;
    repaint();
}

void ParamPageView::itemDropped( const SourceDetails &d )
{
    const int id = targetAt( d.localPosition );
    const auto s = knobmod::sourceOfDrag( d.description );
    m_dropId = -1;
    if ( id >= 0 && knobmod::addRow( m_proc, s, id ) < 0 )
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::NoIcon, "Zodiacal",
            "All " + juce::String( granular::ModRows ) + " rows of the matrix are taken: free one on the Modulation page.",
            "Close" );
    repaint();
}

void ParamPageView::paintOverChildren( juce::Graphics &g )
{
    // The knob a dragged source would modulate: a ring in the source's colour, and what would be made.
    if ( m_dropId >= 0 )
        for ( const auto &row : m_controls )
            for ( const auto &c : row )
                if ( static_cast<int>( c.m_id ) == m_dropId )
                {
                    const juce::Colour col = knobmod::sourceColour( m_dropSource );
                    const auto         b = c.m_widget->getBounds().toFloat().expanded( 4.0f );
                    g.setColour( col.withAlpha( 0.18f ) );
                    g.fillRoundedRectangle( b, 8.0f );
                    g.setColour( col );
                    g.drawRoundedRectangle( b, 8.0f, 2.0f );
                    g.setFont( juce::FontOptions( 11.0f, juce::Font::bold ) );
                    g.drawText( juce::String( granular::ModSourceNames[static_cast<int>( m_dropSource )] ) + " -> " +
                                    granular::paramDesc( c.m_id ).m_name,
                                c.m_widget->getBounds().withY( c.m_widget->getY() - 18 ).withHeight( 14 ).expanded( 40, 0 ),
                                juce::Justification::centred );
                }
    bool any = false;
    for ( const auto &row : m_controls )
        for ( const auto &c : row )
            if ( auto *k = dynamic_cast<juce::Slider *>( c.m_widget.get() ); k != nullptr && !k->isBar() )
                any = knobmod::paintArcs( g, m_proc, *k, static_cast<int>( c.m_id ) ) || any;
    m_arcs = any;
}

juce::Point<int> ParamPageView::tableSize( size_t g ) const
{
    const ParamGroup &grp = m_groups[g];
    const int         cols = std::max( 1, grp.m_columns );
    int               w = TableLabel + 12;
    for ( int k = 0; k < cols && k < static_cast<int>( grp.m_ids.size() ); ++k ) w += tableCell( grp.m_ids[static_cast<size_t>( k )] );
    const int rows = ( static_cast<int>( grp.m_ids.size() ) + cols - 1 ) / cols;
    return { w, BoxTitle + TableHead + rows * TableRow + 8 };
}

int ParamPageView::tablesWidth() const
{
    int w = 0;
    for ( size_t g = 0; g < m_groups.size(); ++g )
        if ( m_groups[g].m_columns > 0 ) w = std::max( w, tableSize( g ).x + 10 );
    return w;
}

int ParamPageView::heightFor( int width ) const
{
    const int left = tablesWidth();
    int       tables = 4;
    for ( size_t g = 0; g < m_groups.size(); ++g )
        if ( m_groups[g].m_columns > 0 ) tables += tableSize( g ).y + 10;
    int x = 4 + left, rows = 1;
    for ( size_t g = 0; g < m_groups.size(); ++g )
    {
        if ( m_groups[g].m_columns > 0 ) continue;
        int w = 12;
        for ( const auto &c : m_controls[g] ) w += cellWidth( c.m_id );
        if ( x > 4 + left && x + w > width - 4 )
        {
            x = 4 + left;
            ++rows;
        }
        x += w + 10;
    }
    return std::max( tables, rows * ( BoxTitle + CellHeight + 14 ) + 4 );
}

void ParamPageView::resized()
{
    m_boxes.assign( m_groups.size(), juce::Rectangle<int>() );
    const int left = tablesWidth();
    int       ty = 4;
    for ( size_t g = 0; g < m_groups.size(); ++g )
    {   // the tables down the left: a row per source, a bar or a menu per column
        if ( m_groups[g].m_columns <= 0 ) continue;
        const auto size = tableSize( g );
        m_boxes[g] = { 4, ty, size.x, size.y };
        const int cols = m_groups[g].m_columns;
        for ( size_t k = 0; k < m_controls[g].size(); ++k )
        {
            const int row = static_cast<int>( k ) / cols, col = static_cast<int>( k ) % cols;
            int       cx = 4 + 6 + TableLabel;
            for ( int c = 0; c < col; ++c ) cx += tableCell( m_controls[g][static_cast<size_t>( row * cols + c )].m_id );
            const int w = tableCell( m_controls[g][k].m_id );
            m_controls[g][k].m_widget->setBounds( cx + 2, ty + BoxTitle + TableHead + row * TableRow + 2, w - 4,
                                                  TableRow - 4 );
        }
        ty += size.y + 10;
    }
    int       x = 4 + left, y = 4;
    const int right = getWidth() - 4;
    for ( size_t g = 0; g < m_groups.size(); ++g )
    {
        if ( m_groups[g].m_columns > 0 ) continue;
        int width = 12;
        for ( const auto &c : m_controls[g] ) width += cellWidth( c.m_id );
        if ( x > 4 + left && x + width > right )
        {
            x = 4 + left;
            y += BoxTitle + CellHeight + 14;
        }
        const juce::Rectangle<int> box( x, y, width, BoxTitle + CellHeight + 6 );
        m_boxes[g] = box;
        int cx = box.getX() + 6;
        for ( auto &c : m_controls[g] )
        {
            const int                  w = cellWidth( c.m_id );
            const juce::Rectangle<int> cell( cx, box.getY() + BoxTitle, w, CellHeight );
            const auto                &d = granular::paramDesc( c.m_id );
            if ( d.m_kind == granular::ParamKindE::CHOICE )
            {
                c.m_label->setBounds( cell.withHeight( 18 ).translated( 0, 14 ) );
                c.m_widget->setBounds( cell.reduced( 6, 0 ).withHeight( 24 ).translated( 0, 36 ) );
            }
            else if ( d.m_kind == granular::ParamKindE::TOGGLE )
                c.m_widget->setBounds( cell.reduced( 4, 30 ) );
            else
            {
                c.m_label->setBounds( cell.withHeight( 16 ) );
                c.m_widget->setBounds( cell.withTrimmedTop( 16 ).reduced( 2, 0 ) );
            }
            cx += w;
        }
        x += width + 10;
    }
}

void ParamPageView::paint( juce::Graphics &g )
{
    const frame::Skin &s = zodiacalui::skin();
    for ( size_t i = 0; i < m_boxes.size(); ++i )
    {
        const auto        r = m_boxes[i].toFloat();
        const juce::Colour c = s.family( m_groups[i].m_family );
        g.setColour( s.m_group );
        g.fillRoundedRectangle( r, s.m_radius );
        g.setColour( c.withAlpha( 0.35f ) );
        g.drawRoundedRectangle( r.reduced( 0.5f ), s.m_radius, 1.0f );
        g.setColour( c );
        g.fillRoundedRectangle( r.getX() + 8.0f, r.getY() + 7.0f, 3.0f, 10.0f, 1.5f );
        g.setFont( juce::FontOptions( 13.0f ) );
        g.drawText( m_groups[i].m_title.toUpperCase(), r.withHeight( static_cast<float>( BoxTitle ) ).withTrimmedLeft( 16.0f ).toNearestInt(),
                    juce::Justification::centredLeft );
        const ParamGroup &grp = m_groups[i];
        if ( grp.m_columns <= 0 ) continue;
        // a table: its columns' names over them, each row's name (its first parameter's) before it
        const int x0 = m_boxes[i].getX() + 6 + TableLabel, y0 = m_boxes[i].getY() + BoxTitle;
        g.setFont( juce::FontOptions( 11.5f ) );
        g.setColour( s.m_dim );
        int cx = x0;
        for ( int k = 0; k < grp.m_columns && k < static_cast<int>( grp.m_ids.size() ); ++k )
        {
            const int w = tableCell( grp.m_ids[static_cast<size_t>( k )] );
            g.drawText( k < grp.m_heads.size() ? grp.m_heads[k] : juce::String(), cx, y0, w, TableHead,
                        juce::Justification::centred );
            cx += w;
        }
        const int rows = static_cast<int>( grp.m_ids.size() ) / grp.m_columns;
        for ( int rw = 0; rw < rows; ++rw )
        {
            g.setColour( c.withAlpha( 0.9f ) );
            g.drawText( granular::paramDesc( grp.m_ids[static_cast<size_t>( rw * grp.m_columns )] ).m_name,
                        m_boxes[i].getX() + 10, y0 + TableHead + rw * TableRow, TableLabel - 6, TableRow,
                        juce::Justification::centredLeft );
        }
    }
}

ZodiacalEditor::ZodiacalEditor( ZodiacalProcessor &proc )
    : AudioProcessorEditor( proc ), m_proc( proc ), m_view( proc.engine() ), m_own( proc ),
      m_live( [&proc]( int id ) { return proc.engine().playedNorm( static_cast<granular::ParamIdE>( id ) ); } ),
      m_keyboard( proc.keys(), juce::MidiKeyboardComponent::horizontalKeyboard )
{
    setLookAndFeel( &m_look );
    m_title.setText( "ZODIACAL", juce::dontSendNotification );
    m_title.setFont( juce::FontOptions( "Segoe UI Light", 26.0f, juce::Font::plain ).withKerningFactor( 0.3f ) );
    m_title.setColour( juce::Label::textColourId, zodiacalui::colour::Accent );
    addAndMakeVisible( m_title );
    m_proc.refreshUserPresets();
    fillBank();
    m_bank.onChange = [this]
    {
        const int id = m_bank.getSelectedId();
        if ( id > UserIdBase )
        {   // one of the player's presets (18.12.2026)
            const size_t k = static_cast<size_t>( id - UserIdBase - 1 );
            if ( k < m_proc.userPresets().size() ) playUserFile( m_proc.userPresets()[k].m_file );
            return;
        }
        const int i = id - 1;
        if ( i >= 0 && ( i != m_proc.getCurrentProgram() || m_proc.currentUserPreset().isNotEmpty() ) )
            m_proc.setCurrentProgram( i );
    };
    // the player's presets read from their folder anew whenever the menu opens (one saved elsewhere, one deleted)
    m_bank.onBeforePopup = [this]
    {
        if ( !m_proc.refreshUserPresets() ) return;
        fillBank();
        showBankSelection();
    };
    addAndMakeVisible( m_bank );
    // the arrows pass the presets marked "never again" by (21.11.2026; ZodiacalProcessor::stepPreset)
    m_prev.onClick = [this] { m_proc.setCurrentProgram( m_proc.stepPreset( -1 ) ); };
    m_next.onClick = [this] { m_proc.setCurrentProgram( m_proc.stepPreset( +1 ) ); };
    addAndMakeVisible( m_prev );
    addAndMakeVisible( m_next );
    m_browse.onClick = [this] { openBrowser(); };
    m_browse.setTooltip( "Find a preset by name or group; star it, or mark it \"never again\"" );
    addAndMakeVisible( m_browse );
    m_browser.onNeverAgainChanged = [this]
    { m_proc.setNeverAgain( frame::PresetBrowser::neverAgain( "Zodiacal", ZodiacalProcessor::BankKey ) ); };
    addChildComponent( m_browser );
    m_autoBinding = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        proc.state(), ZodiacalProcessor::paramId( P::AUTO ), m_auto );
    addAndMakeVisible( m_auto );
    m_fill.onClick = [this] { m_proc.engine().requestFill(); };
    m_fill.setTooltip( "The conductor fills its chord at once" );
    addAndMakeVisible( m_fill );
    m_jamButton.onClick = [this] { showJamMenu(); };
    m_jamButton.setTooltip( "The family jam: lead the other instruments, or follow one (its root, and what it plays)" );
    addAndMakeVisible( m_jamButton );
    m_panic.onClick = [this] { m_proc.engine().panic(); };
    m_panic.setTooltip( "Everything silent at once: voices, grains, hall, echo" );
    addAndMakeVisible( m_panic );
    // the player's own presets (18.12.2026, as in Empyrean): files in Documents/Zodiacal/Presets
    m_save.onClick = [this] { showSaveMenu(); };
    m_save.setTooltip( "Your presets: save the sound as a file (in Documents/Zodiacal/Presets), load one; they are "
                       "listed first in the presets' menu and the browser" );
    addAndMakeVisible( m_save );
    // the layers' mixer (18.12.2026, as in Noctuary 1296098)
    m_mixButton.onClick = [this] { toggleMixer(); };
    m_mixButton.setTooltip( "The layers' mixer: the conductor, Brain 2, the keys, the figures, the drops, the bed, the "
                            "floor and the sky, each with its levels, Mute and Solo. Mute and Solo are not part of the "
                            "sound: presets and projects never see them" );
    addAndMakeVisible( m_mixButton );
    m_error.setColour( juce::Label::textColourId, zodiacalui::colour::Bad );
    addChildComponent( m_error );
    addAndMakeVisible( m_view );
    m_view.placeCorner( m_own );
    int index = 0;
    for ( auto &page : pages() )
    {
        auto *tab = m_tabs.add( new frame::FlatTab( page.first ) );
        tab->onClick = [this, index] { showPage( index ); };
        addAndMakeVisible( tab );
        m_pages.push_back( std::make_unique<ParamPageView>( proc, page.second, &m_live, &m_actions ) );
        addChildComponent( *m_pages.back() );
        ++index;
    }
    {   // the cast (27.11.2026): who plays what, its knobs above -- a big page, in the picture's place
        auto *tab = m_tabs.add( new frame::FlatTab( "Cast" ) );
        tab->onClick = [this, index] { showPage( index ); };
        addAndMakeVisible( tab );
        m_pages.push_back( std::make_unique<CastPage>( proc, &m_live ) );
        addChildComponent( *m_pages.back() );
        ++index;
    }
    {   // the matrix, the last page
        auto *tab = m_tabs.add( new frame::FlatTab( "Modulation" ) );   // "Matrix" until 04.12.2026
        tab->onClick = [this, index] { showPage( index ); };
        addAndMakeVisible( tab );
        m_pages.push_back( std::make_unique<MatrixView>( proc ) );
        addChildComponent( *m_pages.back() );
    }
    {   // Morph A - B (plan I phase 6, 04.12.2026): Empyrean's page, under Modulation
        const int at = static_cast<int>( m_pages.size() );
        auto     *tab = m_tabs.add( new frame::FlatTab( "Morph" ) );
        tab->onClick = [this, at] { showPage( at ); };
        addAndMakeVisible( tab );
        m_pages.push_back( std::make_unique<MorphPage>( proc, &m_live, &m_actions ) );
        addChildComponent( *m_pages.back() );
    }
    for ( int k = 0; k < 2; ++k )
    {   // the map and the journeys (12.11.2026): big pages, in the picture's place
        const int at = static_cast<int>( m_pages.size() );
        auto     *tab = m_tabs.add( new frame::FlatTab( k == 0 ? "Map" : "Journeys" ) );
        tab->onClick = [this, at] { showPage( at ); };
        addAndMakeVisible( tab );
        if ( k == 0 )
            m_pages.push_back( std::make_unique<MapPage>( proc ) );
        else
            m_pages.push_back( std::make_unique<JourneyPage>( proc ) );
        addChildComponent( *m_pages.back() );
    }
    {   // the family's headings over the tabs (04.12.2026; Noctuary's Pages, Empyrean's strip): the same names for the
        // same tasks, Journeys and Map last. Every tab stays; one no heading names would go under the last.
        auto at = [this]( const char *n )
        {
            for ( int i = 0; i < m_tabs.size(); ++i )
                if ( m_tabs[i]->getButtonText() == n ) return i;
            return -1;
        };
        const std::vector<std::pair<const char *, std::vector<const char *>>> order = {
            { "Sound", { "Grains", "Selection", "Motion" } },
            { "Worlds", { "Sky", "Near" } },
            // Space and Modulation shape the sound; Harmony plays it, so it stands by the Journeys (04.12.2026, Rene)
            { "Space", { "Space", "Effects", "Mix" } },
            { "Modulation", { "Modulation", "LFOs", "Sources", "Morph" } },
            { "Harmony", { "Conductor", "Chords", "Cast" } },
            { "Journeys", { "Journeys", "Map" } } };
        std::vector<bool> placed( static_cast<size_t>( m_tabs.size() ), false );
        for ( const auto &o : order )
        {
            TabSection s;
            s.m_name = o.first;
            for ( const char *n : o.second )
                if ( const int i = at( n ); i >= 0 && !placed[static_cast<size_t>( i )] )
                {
                    s.m_tabs.push_back( i );
                    placed[static_cast<size_t>( i )] = true;
                }
            if ( !s.m_tabs.empty() ) m_sections.push_back( s );
        }
        for ( int i = 0; i < m_tabs.size(); ++i )
            if ( !placed[static_cast<size_t>( i )] && !m_sections.empty() ) m_sections.back().m_tabs.push_back( i );
    }
    // Modulation as Empyrean's (04.12.2026, plan G; Rene: "Auch das Modulations-Tab ist bei Zodiacal komplett anders
    // ... Auch das einfache Ziehen der Modulatoren auf die Ziele gibt es nicht"): the sources as chips along the bottom,
    // a chip dragged onto a knob modulates it, a click shows the source in the inspector; a knob's right-click menu
    // lists the rows on it and offers every source.
    m_actions.m_reset = [this]( int id )
    {
        if ( id < 0 || id >= granular::NumParams ) return;
        m_proc.setByHand( static_cast<ParamIdE>( id ), granular::paramDesc( static_cast<ParamIdE>( id ) ).m_def );
    };
    m_actions.m_describe = []( int id )
    {
        return id >= 0 && id < granular::NumParams ? juce::String( granular::paramDesc( static_cast<ParamIdE>( id ) ).m_name )
                                                   : juce::String();
    };
    m_actions.m_more = [this]( juce::PopupMenu &m, int id )
    {
        m.setLookAndFeel( &m_look );   // a menu does not take the look of what it belongs to
        knobmod::addMenuItems( m_proc, m, id );
    };
    m_dock = std::make_unique<ModDock>( m_proc );
    m_inspector = std::make_unique<SourceInspector>( m_proc, m_actions, *m_dock );
    m_inspector->setOverlay( true );
    m_dock->m_onChoose = [this]( granular::ModSourceE s )
    {
        m_inspector->show( s );
        m_dock->setChosen( s );
        setInspector( true );
    };
    m_dock->m_onToggle = [this] { setInspector( m_inspector != nullptr && !m_inspector->isVisible() ); };
    m_inspector->m_onClose = [this] { setInspector( false ); };
    m_inspector->m_onReveal = [this]( int id ) { reveal( id ); };
    m_inspector->m_onMatrix = [this]
    {
        for ( int i = 0; i < m_tabs.size(); ++i )
            if ( m_tabs[i]->getButtonText() == "Modulation" ) showPage( i );
    };
    addAndMakeVisible( *m_dock );
    addChildComponent( *m_inspector );
    m_keyboard.setAvailableRange( 24, 108 );
    m_keyboard.setOctaveForMiddleC( 4 );   // C4 = MIDI 60, as the panel's other names count
    m_keyboard.setKeyWidth( 14.0f );
    m_keyboard.setColour( juce::MidiKeyboardComponent::keyDownOverlayColourId, zodiacalui::colour::Accent.withAlpha( 0.7f ) );
    addAndMakeVisible( m_keyboard );
    makeGuide();   // what explains it all: over everything else (EditorGuide.cpp)
    showPage( 0 );
    setResizable( true, true );
    setResizeLimits( MinWidth, MinHeight, 3000, 2000 );
    {
        const juce::Point<int> size = startSize();
        setSize( size.x, size.y );
    }
    // From here on the size the player drags the window to is kept; a picture's or a test's size is not a choice.
    m_rememberSize = !ZodiacalProcessor::testRun();
    // ZODIACAL_SHOT=<file.png>[;page[;browser|mixer|help|search|tour|settings|say[;folder]]]: a picture of the panel
    // once the corpus plays, then the program ends (silent); "browser" opens the preset browser over it (21.11.2026),
    // "mixer" pictures the mixer instead, "help", "search", "tour" and "settings" show those over it, "say" the line a
    // key like F6 brings (nothing is rated), a folder's recordings play in it; the page "all": every page in one run,
    // each into <file><page's name>.png (25.12.2026, Tools/manual/make_shots.py)
    if ( const auto shot = juce::SystemStats::getEnvironmentVariable( "ZODIACAL_SHOT", {} ); shot.isNotEmpty() )
    {
        const juce::StringArray parts = juce::StringArray::fromTokens( shot, ";", "" );
        m_shot = juce::File( parts[0] );
        m_shotPages = parts[1] == "all";
        m_shotWhat = parts[2];
        showPage( parts[1].getIntValue() );
        if ( parts[2] == "browser" ) juce::MessageManager::callAsync( [this] { openBrowser(); } );
        if ( parts[2] == "mixer" ) juce::MessageManager::callAsync( [this] { toggleMixer(); } );
        if ( parts[3].isNotEmpty() ) m_own.drop( { parts[3] } );
        if ( parts[2] == "help" ) juce::MessageManager::callAsync( [this] { showHelp( true ); } );
        if ( parts[2] == "tour" ) juce::MessageManager::callAsync( [this] { startTour(); } );
        if ( parts[2] == "search" )
            juce::MessageManager::callAsync(
                [this]
                {
                    openPalette();
                    m_palette.type( "cutoff" );
                } );
        if ( parts[2].isEmpty() && m_info != nullptr )   // the info line with something to say
            if ( auto *p = dynamic_cast<ParamPageView *>( m_pages[static_cast<size_t>( m_page )].get() ) )
                for ( int id = 0; id < granular::NumParams; ++id )
                    if ( p->holds( id ) )
                    {
                        m_info->showControl( id );
                        break;
                    }
    }
    startTimerHz( 4 );
}

ZodiacalEditor::~ZodiacalEditor()
{
    frame::Settings::of( ZodiacalProcessor::App ).removeChangeListener( this );
    m_proc.desk().m_onSay = nullptr;
    m_mixer.reset();   // it uses the editor's look and feel
    setLookAndFeel( nullptr );
}

void ZodiacalEditor::setInspector( bool open )
{
    if ( m_inspector == nullptr ) return;
    m_inspector->setVisible( open );
    if ( m_dock != nullptr ) m_dock->setOpen( open );
    if ( open ) m_inspector->toFront( false );
    resized();
}

void ZodiacalEditor::fillBank()
{
    // 10,240 presets (12.11.2026): a menu per group, in it one per mood -- the bank writes its group as "Group/Mood"
    m_bank.clear( juce::dontSendNotification );
    juce::PopupMenu *root = m_bank.getRootMenu();
    if ( !m_proc.userPresets().empty() )
    {   // the player's own first (18.12.2026, as in Empyrean)
        juce::PopupMenu yours;
        for ( size_t i = 0; i < m_proc.userPresets().size(); ++i )
            yours.addItem( UserIdBase + static_cast<int>( i ) + 1, m_proc.userPresets()[i].m_name );
        root->addSubMenu( "Your presets", yours );
        root->addSeparator();
    }
    juce::String     group, mood;
    juce::PopupMenu  groupMenu, moodMenu;
    auto             closeMood = [&]()
    {
        if ( moodMenu.getNumItems() > 0 ) groupMenu.addSubMenu( mood, moodMenu );
        moodMenu = juce::PopupMenu();
    };
    auto closeGroup = [&]()
    {
        closeMood();
        if ( groupMenu.getNumItems() > 0 ) root->addSubMenu( group, groupMenu );
        groupMenu = juce::PopupMenu();
    };
    for ( int i = 0; i < granular::numPresets(); ++i )
    {
        const auto        &p = granular::factoryPreset( i );
        const juce::String full( p.m_group );
        const juce::String g = full.upToFirstOccurrenceOf( "/", false, false );
        const juce::String m = full.fromFirstOccurrenceOf( "/", false, false );
        if ( g != group )
        {
            closeGroup();
            group = g;
            mood = m;
        }
        else if ( m != mood )
        {
            closeMood();
            mood = m;
        }
        if ( m.isEmpty() )
            groupMenu.addItem( i + 1, p.m_name );
        else
            moodMenu.addItem( i + 1, p.m_name );
    }
    closeGroup();
}

void ZodiacalEditor::openBrowser()
{
    // The bank writes its group as "Group/Mood": the group is the browser's section, the mood its group.
    frame::PresetBrowser::Bank b;
    b.m_title = "Presets";
    b.m_key = ZodiacalProcessor::BankKey;
    b.m_never = true;   // the arrows and the journeys pass the marked ones by
    b.m_entries.reserve( static_cast<size_t>( granular::numPresets() ) );
    // the player's own first (18.12.2026): their files, as the folder holds them now
    m_proc.refreshUserPresets();
    auto files = std::make_shared<std::vector<juce::File>>();
    for ( const auto &u : m_proc.userPresets() )
    {
        frame::PresetBrowser::Entry e;
        e.m_name = u.m_name;
        e.m_group = "Yours";
        e.m_index = static_cast<int>( files->size() );
        e.m_yours = true;
        files->push_back( u.m_file );
        b.m_entries.push_back( e );
    }
    for ( int i = 0; i < granular::numPresets(); ++i )
    {
        const auto              &p = granular::factoryPreset( i );
        const juce::String       full( p.m_group );
        frame::PresetBrowser::Entry e;
        e.m_name = p.m_name;
        e.m_section = full.upToFirstOccurrenceOf( "/", false, false );
        e.m_group = full.contains( "/" ) ? full.fromFirstOccurrenceOf( "/", false, false ) : full;
        e.m_index = i;
        b.m_entries.push_back( e );
    }
    b.m_choose = [this, files]( const frame::PresetBrowser::Entry &e )
    {
        if ( !e.m_yours )
            m_proc.setCurrentProgram( e.m_index );
        else if ( e.m_index >= 0 && e.m_index < static_cast<int>( files->size() ) )
            playUserFile( ( *files )[static_cast<size_t>( e.m_index )] );
    };
    m_browser.setBounds( getLocalBounds() );
    m_browser.open( std::move( b ) );
}

namespace
{
/**
 * @brief A vertical level meter (24.12.2026, as in Noctuary): a bar from -60 to 0 dB that rises at once and
 *        falls away, and a line at the last peak that holds for a second and a half.
 */
class LevelMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int Hz = 30;   ///< how often push() is to be called
    /**
     * @brief Takes a new reading, and draws only when the bar or the line moved by a pixel.
     * @param[in] peak  the loudest sample since the last one, linear
     */
    void push( float peak )
    {
        m_level = std::max( peak, m_level * 0.80f );   // 58 dB a second
        if ( peak >= m_hold )
        {
            m_hold = peak;
            m_holdAge = 0;
        }
        else if ( ++m_holdAge > Hz * 3 / 2 )
            m_hold *= 0.92f;
        const int bar = juce::roundToInt( yOf( m_level ) ), line = juce::roundToInt( yOf( m_hold ) );
        if ( bar == m_barAt && line == m_lineAt ) return;
        m_barAt = bar;
        m_lineAt = line;
        repaint();
    }
    /**
     * @brief The bar: green, amber above -12 dB, red above -3 dB.
     * @param[in,out] g  the graphics
     */
    void paint( juce::Graphics &g ) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour( zodiacalui::colour::Edge );
        g.fillRoundedRectangle( r, 2.0f );
        const float top = yOf( m_level );
        const float amber = yOf( juce::Decibels::decibelsToGain( -12.0f ) );
        const float red = yOf( juce::Decibels::decibelsToGain( -3.0f ) );
        auto        band = [&]( float lower, float upper, juce::Colour colour )
        {
            const float t = std::max( top, upper );
            if ( t >= lower ) return;
            g.setColour( colour );
            g.fillRect( r.getX() + 1.0f, t, r.getWidth() - 2.0f, lower - t );
        };
        band( r.getBottom(), amber, juce::Colour( 0xff3fa66a ) );
        band( amber, red, juce::Colour( 0xffe0b050 ) );
        band( red, r.getY(), juce::Colour( 0xffe05a4a ) );
        if ( m_hold <= 0.001f ) return;
        g.setColour( juce::Colours::white.withAlpha( 0.8f ) );
        g.fillRect( r.getX() + 1.0f, std::min( yOf( m_hold ), r.getBottom() - 1.5f ), r.getWidth() - 2.0f, 1.5f );
    }

private:
    /**
     * @brief Where a level stands in the meter.
     * @param[in] level  linear
     * @return the height, from the component's top; over 0 dB the top
     */
    float yOf( float level ) const
    {
        const float db = std::min( 0.0f, juce::Decibels::gainToDecibels( level, -60.0f ) );
        return static_cast<float>( getHeight() ) * -db / 60.0f;
    }
    float m_level = 0.0f;   ///< the bar, linear
    float m_hold = 0.0f;    ///< the peak line, linear
    int   m_holdAge = 0;    ///< readings since the peak line was set
    int   m_barAt = -1;     ///< the bar as it was drawn, pixels
    int   m_lineAt = -1;    ///< the line as it was drawn, pixels
};

/**
 * @brief The layers' mixer (18.12.2026, as in Noctuary 1296098): a strip for each layer (granular::LayerE) -- its
 *        name, its levels as faders where it has any, Mute and Solo.
 *
 * The faders are the layers' own parameters (Figure Level, Drop Level, Bed, Ground and Sub, the sky's four sounds),
 * so they are the panel's knobs moving, and automation and presets see them. The conductors' and the keys' grains
 * have no level of their own. Mute and Solo are not parameters: they are the processor's
 * (ZodiacalProcessor::setLayerMute), so they outlast the window and the editor and are never saved. The buttons read
 * the processor eight times a second, so they show what the engine is doing whoever set it. Since 24.12.2026 (as in
 * Noctuary, after a patch submitted there) the Master stands at the end: its fader and a stereo peak meter. A layer has
 * no Pan: its grains each stand in a place of their own.
 */
class MixerPanel final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief Builds the strips on the processor.
     * @param[in,out] proc  the processor: the parameters, and Mute and Solo
     * @param[in]     laf   the editor's look and feel
     */
    MixerPanel( ZodiacalProcessor &proc, juce::LookAndFeel &laf ) : m_proc( proc )
    {
        struct Level
        {
            ParamIdE    m_id;     ///< the parameter
            const char *m_name;   ///< its short name over the fader
        };
        static const std::vector<Level> levels[granular::NumLayers] = {
            {},
            {},
            {},
            { { P::FIGURE_LEVEL, "Level" } },
            { { P::DROP_LEVEL, "Level" } },
            { { P::BED, "Level" } },
            { { P::GROUND, "Ground" }, { P::SUB, "Sub" } },
            { { P::SATURN, "Saturn" }, { P::PERSEUS, "Perseus" }, { P::KEPLER, "Star" }, { P::PLASMA, "Plasma" } } };
        setLookAndFeel( &laf );
        for ( int k = 0; k < granular::NumLayers; ++k )
        {
            Strip &s = m_strips[static_cast<size_t>( k )];
            s.m_name.setText( granular::layerName( k ), juce::dontSendNotification );
            s.m_name.setJustificationType( juce::Justification::centred );
            s.m_name.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
            addAndMakeVisible( s.m_name );
            for ( const Level &l : levels[k] )
            {
                auto f = std::make_unique<Fader>();
                f->m_label.setText( l.m_name, juce::dontSendNotification );
                f->m_label.setJustificationType( juce::Justification::centred );
                f->m_label.setFont( juce::FontOptions( 11.0f ) );
                f->m_label.setColour( juce::Label::textColourId, zodiacalui::colour::Dim );
                f->m_slider.setSliderStyle( juce::Slider::LinearVertical );
                f->m_slider.setTextBoxStyle( juce::Slider::TextBoxBelow, false, 52, 18 );
                f->m_slider.setTooltip( juce::String( granular::paramDesc( l.m_id ).m_name ) + ": " +
                                        granular::paramHelp( l.m_id ) );
                f->m_attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                    proc.state(), ZodiacalProcessor::paramId( l.m_id ), f->m_slider );
                addAndMakeVisible( f->m_label );
                addAndMakeVisible( f->m_slider );
                s.m_faders.push_back( std::move( f ) );
            }
            if ( s.m_faders.empty() )
            {
                s.m_none.setText( "no level\nof its own", juce::dontSendNotification );
                s.m_none.setJustificationType( juce::Justification::centred );
                s.m_none.setFont( juce::FontOptions( 11.0f ) );
                s.m_none.setColour( juce::Label::textColourId, zodiacalui::colour::Faint );
                addAndMakeVisible( s.m_none );
            }
            s.m_mute.setClickingTogglesState( false );
            s.m_solo.setClickingTogglesState( false );
            s.m_mute.setColour( juce::TextButton::buttonOnColourId, zodiacalui::colour::Bad );
            s.m_solo.setColour( juce::TextButton::buttonOnColourId, zodiacalui::colour::Accent );
            s.m_mute.setTooltip( "Mute: this layer falls silent (a tenth of a second); again and it sounds. Nothing of "
                                 "it is saved." );
            s.m_solo.setTooltip( "Solo: every layer that is not soloed falls silent; again and the others come back. "
                                 "Mute wins over Solo." );
            s.m_mute.onClick = [this, k]
            {
                m_proc.setLayerMute( k, !m_proc.layerMuted( k ) );
                refresh();
            };
            s.m_solo.onClick = [this, k]
            {
                m_proc.setLayerSolo( k, !m_proc.layerSoloed( k ) );
                refresh();
            };
            addAndMakeVisible( s.m_mute );
            addAndMakeVisible( s.m_solo );
        }
        m_masterName.setText( "Master", juce::dontSendNotification );
        m_masterName.setJustificationType( juce::Justification::centred );
        m_masterName.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
        addAndMakeVisible( m_masterName );
        m_master.setSliderStyle( juce::Slider::LinearVertical );
        m_master.setTextBoxStyle( juce::Slider::TextBoxBelow, false, 56, 18 );
        m_master.setTooltip( "Master: the same knob as on its page" );
        m_masterAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            proc.state(), ZodiacalProcessor::paramId( P::MASTER ), m_master );
        addAndMakeVisible( m_master );
        for ( LevelMeter &meter : m_meters )
        {
            meter.setTooltip( "The output's peaks, left and right: amber from -12 dB, red from -3 dB; the line holds "
                              "the last peak for a second and a half." );
            addAndMakeVisible( meter );
        }
        refresh();
        startTimerHz( LevelMeter::Hz );
    }
    /** @brief Stops the clock and lets go of the look and feel. */
    ~MixerPanel() override
    {
        stopTimer();
        setLookAndFeel( nullptr );
    }
    /** @return the width the strips want: a unit per fader, one for a strip without */
    static int units()
    {
        // the conductors and the keys, figures, drops, bed, the floor's two, the sky's four, and the Master
        return 3 + 1 + 1 + 1 + 2 + 4 + 1;
    }
    /**
     * @brief The window's fill and the lines between the strips.
     * @param[in,out] g  the graphics
     */
    void paint( juce::Graphics &g ) override
    {
        g.fillAll( zodiacalui::colour::Bg );
        g.setColour( zodiacalui::colour::Edge );
        for ( size_t k = 1; k < m_strips.size(); ++k )
            g.drawVerticalLine( m_strips[k].m_left - 2, 8.0f, static_cast<float>( getHeight() - 8 ) );
        g.drawVerticalLine( m_masterName.getX() - 5, 8.0f, static_cast<float>( getHeight() - 8 ) );
    }
    /** @brief The strips side by side, each as wide as its faders; the faders take what the labels and buttons leave. */
    void resized() override
    {
        const int   pad = 8;
        const float unit = static_cast<float>( getWidth() - 2 * pad ) / static_cast<float>( units() );
        float       x = static_cast<float>( pad );
        for ( Strip &s : m_strips )
        {
            const int n = std::max<int>( 1, static_cast<int>( s.m_faders.size() ) );
            const int x0 = juce::roundToInt( x ), x1 = juce::roundToInt( x + unit * static_cast<float>( n ) );
            x += unit * static_cast<float>( n );
            s.m_left = x0;
            auto r = juce::Rectangle<int>( x0, pad, x1 - x0, getHeight() - 2 * pad ).reduced( 3, 0 );
            s.m_name.setBounds( r.removeFromTop( 20 ) );
            auto buttons = r.removeFromBottom( 30 ).reduced( 0, 2 );
            const int bw = std::min( 30, buttons.getWidth() / 2 );
            buttons = buttons.withSizeKeepingCentre( 2 * bw, buttons.getHeight() );
            s.m_mute.setBounds( buttons.removeFromLeft( bw ).reduced( 2, 0 ) );
            s.m_solo.setBounds( buttons.reduced( 2, 0 ) );
            if ( s.m_faders.empty() )
                s.m_none.setBounds( r );
            const int fw = r.getWidth() / n;
            for ( auto &f : s.m_faders )
            {
                auto c = r.removeFromLeft( fw );
                f->m_label.setBounds( c.removeFromTop( 16 ) );
                f->m_slider.setBounds( c.reduced( 2, 2 ) );
            }
        }
        const int x0 = juce::roundToInt( x );
        auto      r = juce::Rectangle<int>( x0, pad, getWidth() - pad - x0, getHeight() - 2 * pad ).reduced( 3, 0 );
        m_masterName.setBounds( r.removeFromTop( 20 ) );
        r.removeFromTop( 16 );
        r.reduce( 0, 2 );
        auto meters = r.removeFromRight( 17 ).withTrimmedBottom( 20 );   // beside the fader's track, over its number
        m_meters[0].setBounds( meters.removeFromLeft( 8 ) );
        m_meters[1].setBounds( meters.removeFromRight( 8 ) );
        m_master.setBounds( r );
    }

private:
    /** @brief One fader: a level parameter of a layer. */
    struct Fader
    {
        juce::Label  m_label;    ///< its short name
        juce::Slider m_slider;   ///< the fader
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> m_attach;   ///< its parameter's link
    };
    /** @brief One layer's controls. */
    struct Strip
    {
        juce::Label                         m_name;           ///< the layer's name
        juce::Label                         m_none;           ///< said where it has no level
        std::vector<std::unique_ptr<Fader>> m_faders;         ///< its levels
        juce::TextButton                    m_mute{ "M" };    ///< Mute
        juce::TextButton                    m_solo{ "S" };    ///< Solo
        int                                 m_left = 0;       ///< where it begins (for the lines between)
    };
    /** @brief Brings the buttons up to date (Mute and Solo may have been set elsewhere); a layer that Mute or another's
     *         Solo silences has its faders and its name dimmed. */
    void refresh()
    {
        bool anySolo = false;
        for ( int k = 0; k < granular::NumLayers; ++k ) anySolo = anySolo || m_proc.layerSoloed( k );
        for ( int k = 0; k < granular::NumLayers; ++k )
        {
            Strip     &s = m_strips[static_cast<size_t>( k )];
            const bool muted = m_proc.layerMuted( k ), soloed = m_proc.layerSoloed( k );
            s.m_mute.setToggleState( muted, juce::dontSendNotification );
            s.m_solo.setToggleState( soloed, juce::dontSendNotification );
            const float alpha = muted || ( anySolo && !soloed ) ? 0.45f : 1.0f;
            s.m_name.setAlpha( alpha );
            for ( auto &f : s.m_faders ) f->m_slider.setAlpha( alpha );
        }
    }
    /** @brief The clock: the meters at every tick, refresh() at every fourth. While the window is closed the peaks are
     *         read and dropped, or the next opening would show the loudest of all that time. */
    void timerCallback() override
    {
        float peaks[2] = { 0.0f, 0.0f };
        m_proc.takePeaks( peaks[0], peaks[1] );
        if ( !isShowing() ) return;
        for ( size_t ch = 0; ch < 2; ++ch ) m_meters[ch].push( peaks[ch] );
        if ( ++m_tick % 4 == 0 ) refresh();
    }

    ZodiacalProcessor                         &m_proc;     ///< the parameters, and Mute and Solo
    std::array<Strip, granular::NumLayers>     m_strips;   ///< the strips
    juce::Label                                m_masterName;   ///< "Master"
    juce::Slider                               m_master;       ///< the Master's fader
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> m_masterAttach;   ///< its parameter's link
    std::array<LevelMeter, 2>                  m_meters;     ///< the output's peaks, left and right
    int                                        m_tick = 0;   ///< the clock's ticks
};

/** @brief The mixer's window: closing it hides it, so it keeps its place for the next time; the editor owns it. */
class MixerWindow final : public juce::DocumentWindow
{
public:
    /**
     * @brief Makes the window around a panel.
     * @param[in,out] proc  the processor
     * @param[in]     laf   the editor's look and feel
     */
    MixerWindow( ZodiacalProcessor &proc, juce::LookAndFeel &laf )
        : juce::DocumentWindow( "Zodiacal: layers", zodiacalui::colour::Bg, juce::DocumentWindow::closeButton )
    {
        setUsingNativeTitleBar( true );
        setContentOwned( new MixerPanel( proc, laf ), false );
        setResizable( true, false );
        setResizeLimits( 570, 260, 1600, 900 );
        centreWithSize( 60 * MixerPanel::units() + 16, 380 );
    }
    /** @brief Hides the window; the editor keeps it. */
    void closeButtonPressed() override { setVisible( false ); }
};
}   // namespace

void ZodiacalEditor::toggleMixer()
{
    if ( m_mixer == nullptr ) m_mixer = std::make_unique<MixerWindow>( m_proc, m_look );
    m_mixer->setVisible( !m_mixer->isVisible() );
    if ( m_mixer->isVisible() ) m_mixer->toFront( true );
}

void ZodiacalEditor::showSaveMenu()
{
    juce::PopupMenu    m;
    m.setLookAndFeel( &m_look );
    const juce::String own = m_proc.currentUserPreset();
    const juce::File   ownFile = m_proc.currentUserFile();
    m.addItem( own.isNotEmpty() ? "Save \"" + own + "\"" : juce::String( "Save" ), own.isNotEmpty(), false,
               [this, ownFile]
               {
                   juce::String why;
                   if ( !m_proc.saveUserPreset( ownFile, why ) )
                       juce::AlertWindow::showMessageBoxAsync( juce::MessageBoxIconType::WarningIcon, "Save",
                                                               "Not saved: " + why );
               } );
    m.addItem( "Save as ...", [this] { saveAs(); } );
    m.addItem( "Load a preset file ...", [this] { loadFromFile(); } );
    m.addSeparator();
    m.addItem( "Open your presets' folder",
               []
               {
                   ZodiacalProcessor::presetFolder().createDirectory();
                   ZodiacalProcessor::presetFolder().startAsProcess();
               } );
    m.showMenuAsync( juce::PopupMenu::Options().withTargetComponent( &m_save ) );
}

void ZodiacalEditor::saveAs()
{
    const juce::File folder = ZodiacalProcessor::presetFolder();
    folder.createDirectory();
    const juce::String own = m_proc.currentUserPreset();
    const juce::String suggestion =
        own.isNotEmpty() ? own + " 2" : "My " + m_proc.getProgramName( m_proc.getCurrentProgram() );
    m_chooser = std::make_unique<juce::FileChooser>(
        "Save the sound as your preset", folder.getChildFile( juce::File::createLegalFileName( suggestion ) )
                                             .withFileExtension( ZodiacalProcessor::PresetExtension ),
        juce::String( "*" ) + ZodiacalProcessor::PresetExtension );
    m_chooser->launchAsync( juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                                juce::FileBrowserComponent::warnAboutOverwriting,
                            [this]( const juce::FileChooser &fc )
                            {
                                const juce::File f = fc.getResult();
                                if ( f == juce::File() ) return;
                                juce::String why;
                                if ( !m_proc.saveUserPreset( f, why ) )
                                    juce::AlertWindow::showMessageBoxAsync( juce::MessageBoxIconType::WarningIcon,
                                                                            "Save", "Not saved: " + why );
                                else
                                {   // the new file in the list (saveUserPreset read the folder anew)
                                    fillBank();
                                    showBankSelection();
                                }
                            } );
}

void ZodiacalEditor::loadFromFile()
{
    const juce::File folder = ZodiacalProcessor::presetFolder();
    folder.createDirectory();
    m_chooser = std::make_unique<juce::FileChooser>( "Load a preset", folder,
                                                     juce::String( "*" ) + ZodiacalProcessor::PresetExtension );
    m_chooser->launchAsync( juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                            [this]( const juce::FileChooser &fc )
                            {
                                const juce::File f = fc.getResult();
                                if ( f.existsAsFile() ) playUserFile( f );
                            } );
}

void ZodiacalEditor::playUserFile( const juce::File &file )
{
    juce::String why;
    if ( !m_proc.loadUserPreset( file, why ) )
        juce::AlertWindow::showMessageBoxAsync( juce::MessageBoxIconType::WarningIcon, "Load", "Not loaded: " + why );
    showBankSelection();
}

void ZodiacalEditor::showJamMenu()
{
    using RT = frame::Settings::JamRoleE;
    const frame::Settings &s = frame::Settings::of( ZodiacalProcessor::App );
    const RT               role = s.jamRole();
    juce::PopupMenu        m;
    m.setLookAndFeel( &m_look );
    m.addSectionHeader( "Family jam: " + m_proc.jamStatus() );
    m.addItem( "Off", true, role == RT::OFF, [this] { m_proc.setJamRole( RT::OFF ); } );
    m.addItem( "Lead: the others follow this root and hear its notes", true, role == RT::LEAD,
               [this] { m_proc.setJamRole( RT::LEAD ); } );
    m.addItem( "Follow: keep the root on the leader's", true, role == RT::FOLLOW,
               [this] { m_proc.setJamRole( RT::FOLLOW ); } );
    m.addSeparator();
    const bool hear = s.jamHear();
    m.addItem( "Hear leader: when following, weigh the notes the leader sounds too", true, hear,
               [this, hear] { m_proc.setJamHear( !hear ); } );
    m.showMenuAsync( juce::PopupMenu::Options().withTargetComponent( &m_jamButton ) );
}

void ZodiacalEditor::showPage( int index )
{
    m_page = index;
    for ( size_t i = 0; i < m_pages.size(); ++i )
    {
        m_pages[i]->setVisible( static_cast<int>( i ) == index );
        m_tabs[static_cast<int>( i )]->setToggleState( static_cast<int>( i ) == index, juce::dontSendNotification );
    }
    m_view.setVisible( !isBigPage( index ) && frame::Settings::of( ZodiacalProcessor::App ).overview() );
    {   // the Harmony pages show the notes in the picture's left place (04.12.2026, plan C)
        const juce::String name = index >= 0 && index < m_tabs.size() ? m_tabs[index]->getButtonText() : juce::String();
        m_view.showNotes( name == "Conductor" || name == "Chords" );
    }
    resized();   // the tabs move above a big page
}

void ZodiacalEditor::showBankSelection()
{
    m_shownProgram = m_proc.getCurrentProgram();
    m_shownUser = m_proc.currentUserPreset();
    if ( m_shownUser.isNotEmpty() )
        m_bank.setText( "Yours: " + m_shownUser, juce::dontSendNotification );
    else
        m_bank.setSelectedId( m_shownProgram + 1, juce::dontSendNotification );
}

void ZodiacalEditor::timerCallback()
{
    if ( m_proc.getCurrentProgram() != m_shownProgram || m_proc.currentUserPreset() != m_shownUser )
        showBankSelection();
    {   // the jam's button says the part
        using RT = frame::Settings::JamRoleE;
        const RT           r = frame::Settings::of( ZodiacalProcessor::App ).jamRole();
        const juce::String t = r == RT::LEAD ? "Jam: lead" : r == RT::FOLLOW ? "Jam: follow" : "Jam: off";
        if ( m_jamButton.getButtonText() != t ) m_jamButton.setButtonText( t );
    }
    followGuide();
    const std::string    gone = m_proc.engine().cardError(), error = m_proc.engineError();
    const juce::String   back = m_proc.relaunchText();
    const juce::String   line = !gone.empty()   ? "The graphics card stopped (" + juce::String( gone ) + "): " +
                                                      ( back.isEmpty() ? juce::String( "start Zodiacal again" ) : back )
                                : error.empty() ? juce::String()
                                                : "The GPU did not open: " + juce::String( error );
    m_error.setText( line, juce::dontSendNotification );
    if ( m_error.isVisible() == line.isEmpty() )
    {   // a line of its own over the picture (25.12.2026: in the header it had twelve pixels left at the window's size)
        m_error.setVisible( line.isNotEmpty() );
        resized();
    }
    if ( m_shot != juce::File() && ++m_shotTicks >= 60 )   // 15 s: the palette read and the cloud grown
    {
        auto write = []( const juce::Image &img, const juce::File &to )
        {
            juce::PNGImageFormat png;
            to.deleteFile();
            if ( auto out = to.createOutputStream() ) png.writeImageToStream( img, *out );
        };
        auto picture = [&write]( juce::Component &seen, const juce::File &to )
        { write( seen.createComponentSnapshot( seen.getLocalBounds() ), to ); };
        if ( m_shotPages )
        {   // every page a second on screen, then its picture beside the file named, the tab's name at its end
            const int at = ( m_shotTicks - 60 ) / 4, tick = ( m_shotTicks - 60 ) % 4;
            if ( at < m_tabs.size() )
            {
                if ( tick == 0 ) showPage( at );
                if ( tick == 3 )
                    picture( *this, m_shot.getSiblingFile( m_shot.getFileNameWithoutExtension() +
                                                           m_tabs[at]->getButtonText() + ".png" ) );
                return;
            }
        }
        else if ( m_shotWhat == "settings" )
            write( settingsPicture(), m_shot );
        else
        {
            if ( m_shotWhat == "say" && m_proc.desk().m_onSay )
                m_proc.desk().m_onSay( m_proc.getProgramName( m_proc.getCurrentProgram() ) + ": liked" );
            juce::Component *mix = m_mixer != nullptr ? m_mixer->getContentComponent() : nullptr;
            picture( mix != nullptr ? *mix : *this, m_shot );
        }
        m_shot = juce::File();
        juce::MessageManager::callAsync( [] { juce::JUCEApplicationBase::quit(); } );
    }
}

void ZodiacalEditor::paint( juce::Graphics &g )
{
    m_backdrop.paint( g, getLocalBounds(), HeaderHeight + 8, zodiacalui::skin(),
                      frame::Settings::of( ZodiacalProcessor::App ).backdrop() );
    zodiacalui::drawLogo( g, m_logoArea );
    // the headings over the tabs (04.12.2026), as Empyrean's strip writes them
    g.setFont( juce::FontOptions( 10.5f, juce::Font::bold ) );
    for ( const auto &s : m_sections )
    {
        g.setColour( zodiacalui::colour::Dim );
        g.drawText( s.m_name.toUpperCase(), s.m_head.withTrimmedLeft( 4 ), juce::Justification::centredLeft );
        g.setColour( zodiacalui::colour::Dim.withAlpha( 0.35f ) );
        g.drawHorizontalLine( s.m_head.getBottom() - 1, static_cast<float>( s.m_head.getX() + 2 ),
                              static_cast<float>( s.m_head.getRight() - 2 ) );
    }
}

void ZodiacalEditor::layoutTabs( juce::Rectangle<int> area )
{
    constexpr int Gap = 10, HeadH = 14;
    const int     gaps = std::max( 0, static_cast<int>( m_sections.size() ) - 1 ) * Gap;
    const int     tabW = std::min( 110, ( area.getWidth() - gaps ) / std::max( 1, m_tabs.size() ) );
    const auto    heads = area.removeFromTop( HeadH );
    int           x = area.getX();
    for ( auto &s : m_sections )
    {
        const int w = tabW * static_cast<int>( s.m_tabs.size() );
        s.m_head = { x, heads.getY(), w, HeadH };
        for ( size_t k = 0; k < s.m_tabs.size(); ++k )
            m_tabs[s.m_tabs[k]]->setBounds(
                juce::Rectangle<int>( x + static_cast<int>( k ) * tabW, area.getY(), tabW, area.getHeight() ).reduced( 2, 2 ) );
        x += w + Gap;
    }
    repaint();
}

juce::Point<int> ZodiacalEditor::startSize() const
{
    const juce::Point<int> fallback( StartWidth, StartHeight );
    if ( juce::SystemStats::getEnvironmentVariable( "ZODIACAL_SHOT", {} ).isNotEmpty() ) return fallback;
    const frame::Settings &s = frame::Settings::of( ZodiacalProcessor::App );
    const int              w = s.value( "windowWidth" ).getIntValue(), h = s.value( "windowHeight" ).getIntValue();
    if ( w < MinWidth || h < MinHeight || w > 3000 || h > 2000 ) return fallback;
    // Where any screen holds it: it may have been left on a larger one than the main one.
    for ( const auto &d : juce::Desktop::getInstance().getDisplays().displays )
        if ( w <= d.userBounds.getWidth() && h <= d.userBounds.getHeight() ) return { w, h };
    return fallback;
}

void ZodiacalEditor::resized()
{
    if ( m_rememberSize && juce::Desktop::getInstance().getKioskModeComponent() == nullptr )
    {   // the size it is left at, written by the settings file's own timer (a window being dragged), not a maximised one
        const auto *window = findParentComponentOfClass<juce::ResizableWindow>();
        if ( window == nullptr || !window->isFullScreen() )
        {
            frame::Settings &s = frame::Settings::of( ZodiacalProcessor::App );
            s.setValue( "windowWidth", juce::String( getWidth() ), false );
            s.setValue( "windowHeight", juce::String( getHeight() ), false );
        }
    }
    auto full = getLocalBounds();
    if ( m_info != nullptr ) m_info->setBounds( full.removeFromBottom( InfoHeight ) );   // along the bottom
    if ( m_helpView != nullptr ) m_helpView->setBounds( getLocalBounds() );
    m_palette.setBounds( getLocalBounds() );
    m_tour.setBounds( getLocalBounds() );
    auto r = full.reduced( 10, 8 );
    auto header = r.removeFromTop( HeaderHeight );
    m_logoArea = header.removeFromLeft( HeaderHeight ).toFloat().reduced( 4.0f );
    // in a narrow window the name makes room for the presets' (the logo stays)
    m_title.setVisible( getWidth() >= TitleFrom );
    if ( m_title.isVisible() ) m_title.setBounds( header.removeFromLeft( 170 ) );
    for ( frame::IconButton *b : { &m_settings, &m_help, &m_search, &m_redo, &m_undo } )
        b->setBounds( header.removeFromRight( IconWidth ).withSizeKeepingCentre( IconWidth, IconWidth ).reduced( 1 ) );
    m_panic.setBounds( header.removeFromRight( 70 ).reduced( 2, 10 ) );
    m_mixButton.setBounds( header.removeFromRight( 56 ).reduced( 2, 10 ) );
    m_fill.setBounds( header.removeFromRight( 60 ).reduced( 2, 10 ) );
    m_jamButton.setBounds( header.removeFromRight( 100 ).reduced( 2, 10 ) );
    m_auto.setBounds( header.removeFromRight( 100 ).reduced( 2, 10 ) );
    m_prev.setBounds( header.removeFromLeft( 34 ).reduced( 2, 10 ) );
    m_bank.setBounds(
        header.removeFromLeft( std::clamp( header.getWidth() - 34 - 72 - 64, 120, 340 ) ).reduced( 2, 10 ) );
    m_next.setBounds( header.removeFromLeft( 34 ).reduced( 2, 10 ) );
    m_browse.setBounds( header.removeFromLeft( 72 ).reduced( 2, 10 ) );
    m_save.setBounds( header.removeFromLeft( 64 ).reduced( 2, 10 ) );
    if ( m_browser.isVisible() ) m_browser.setBounds( getLocalBounds() );
    if ( m_error.isVisible() ) m_error.setBounds( r.removeFromTop( ErrorHeight ) );
    r.removeFromTop( 6 );
    m_keyboard.setBounds( r.removeFromBottom( 64 ) );
    // the keys from C1 to C8 across the whole width (50 white keys)
    m_keyboard.setKeyWidth( static_cast<float>( m_keyboard.getWidth() ) / 50.0f );
    m_keyboard.setLowestVisibleKey( 24 );
    r.removeFromBottom( 4 );
    if ( m_dock != nullptr ) m_dock->setBounds( r.removeFromBottom( ModDock::Height ) );   // the sources (plan G)
    r.removeFromBottom( 6 );
    if ( m_inspector != nullptr )   // over the pages' bottom while it is open
        m_inspector->setBounds( r.withTop( r.getBottom() - SourceInspector::Height ) );
    int pageHeight = 200;
    for ( const auto &p : m_pages )
        if ( const auto *pp = dynamic_cast<const ParamPageView *>( p.get() ) )
            pageHeight = std::max( pageHeight, pp->heightFor( r.getWidth() ) );
    // the map and the journeys take the picture's place as well, their tabs above them; without the picture (the
    // settings' "Overview", 25.12.2026) every page does
    const bool overview = frame::Settings::of( ZodiacalProcessor::App ).overview();
    const bool big = isBigPage( m_page ) || !overview;
    auto       whole = r;
    auto       page = r.removeFromBottom( pageHeight );
    auto       tabs = big ? whole.removeFromTop( TabRowH ) : r.removeFromBottom( TabRowH );
    layoutTabs( tabs );
    for ( auto &p : m_pages ) p->setBounds( page );
    r.removeFromBottom( 6 );
    m_view.setBounds( r );
    whole.removeFromTop( 6 );
    for ( size_t i = 0; i < m_pages.size(); ++i )
        if ( !overview || isBigPage( static_cast<int>( i ) ) ) m_pages[i]->setBounds( whole );
}

MorphPage::MorphPage( ZodiacalProcessor &proc, frame::LiveRings *live, const frame::ControlActions *actions )
    : m_proc( proc ),
      m_params( proc, { { "Morph", F::MOTION, { P::MORPH_ACTIVE, P::MORPH_POS, P::MORPH_GLIDE } } }, live, actions )
{
    addAndMakeVisible( m_params );
    for ( int k = 0; k < 2; ++k )
    {
        Slot &s = m_slots[k];
        s.m_name.setColour( juce::Label::textColourId, zodiacalui::skin().m_ink );
        s.m_name.setFont( juce::FontOptions( 13.0f ) );
        s.m_fromSound.setTooltip( juce::String( "Slot " ) + ( k == 0 ? "A" : "B" ) +
                                  " takes the sound as it plays now: every knob and the matrix" );
        s.m_fromPreset.setTooltip( juce::String( "Slot " ) + ( k == 0 ? "A" : "B" ) + " takes a preset from the bank" );
        s.m_fromSound.onClick = [this, k] { m_proc.setSlotFromSound( k ); };
        s.m_fromPreset.onClick = [this, k] { choosePreset( k ); };
        addAndMakeVisible( s.m_name );
        addAndMakeVisible( s.m_fromSound );
        addAndMakeVisible( s.m_fromPreset );
    }
    timerCallback();
    startTimerHz( 4 );
}

MorphPage::~MorphPage()
{
    stopTimer();
}

void MorphPage::resized()
{
    const int top = m_params.heightFor( getWidth() );
    m_params.setBounds( 0, 0, getWidth(), top );
    m_box = juce::Rectangle<int>( 4, top + 4, std::min( getWidth() - 8, 900 ), 28 + 2 * 34 + 8 );
    for ( int k = 0; k < 2; ++k )
    {
        auto row = juce::Rectangle<int>( m_box.getX() + 14, m_box.getY() + 30 + 34 * k, m_box.getWidth() - 28, 28 );
        m_slots[k].m_fromPreset.setBounds( row.removeFromRight( 150 ) );
        row.removeFromRight( 8 );
        m_slots[k].m_fromSound.setBounds( row.removeFromRight( 140 ) );
        row.removeFromRight( 8 );
        m_slots[k].m_name.setBounds( row );
    }
}

void MorphPage::paint( juce::Graphics &g )
{
    const frame::Skin &s = zodiacalui::skin();
    const auto         r = m_box.toFloat();
    g.setColour( s.m_group );
    g.fillRoundedRectangle( r, s.m_radius );
    g.setColour( s.family( frame::FamilyE::MOTION ).withAlpha( 0.35f ) );
    g.drawRoundedRectangle( r.reduced( 0.5f ), s.m_radius, 1.0f );
    g.setColour( s.family( frame::FamilyE::MOTION ) );
    g.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
    g.drawText( "Morph slots: what A - B blends between, the matrix included", m_box.getX() + 14, m_box.getY() + 4,
                m_box.getWidth() - 28, 20, juce::Justification::centredLeft );
}

void MorphPage::timerCallback()
{
    for ( int k = 0; k < 2; ++k )
    {
        const juce::String n = juce::String( k == 0 ? "A:  " : "B:  " ) + m_proc.slotName( k );
        if ( m_slots[k].m_name.getText() != n ) m_slots[k].m_name.setText( n, juce::dontSendNotification );
    }
}

void MorphPage::choosePreset( int slot )
{
    juce::Component::SafePointer<MorphPage> self( this );
    juce::PopupMenu                         m = bankMenu();
    m.setLookAndFeel( &getLookAndFeel() );
    m.showMenuAsync( juce::PopupMenu::Options().withTargetComponent( &m_slots[slot & 1].m_fromPreset ),
                     [self, slot]( int id )
                     {
                         if ( self != nullptr && id > 0 ) self->m_proc.setSlotFromPreset( slot, id - 1 );
                     } );
}

MatrixView::MatrixView( ZodiacalProcessor &proc ) : m_proc( proc )
{
    for ( int i = 0; i < granular::NumParams; ++i )
        if ( granular::isModTarget( static_cast<ParamIdE>( i ) ) ) m_targets.push_back( static_cast<ParamIdE>( i ) );
    // those without a knob last, for the presets whose rows name them
    const auto offPanel =
        std::stable_partition( m_targets.begin(), m_targets.end(), []( ParamIdE id ) { return !granular::offPanel( id ); } );
    for ( int r = 0; r < granular::ModRows; ++r )
    {
        auto row = std::make_unique<Row>();
        for ( int k = 0; k < granular::NumModSources; ++k )
        {
            row->m_source.addItem( granular::ModSourceNames[k], k + 1 );
            row->m_via.addItem( k == 0 ? "-" : granular::ModSourceNames[k], k + 1 );
        }
        row->m_target.addItem( "-", 1 );
        for ( size_t t = 0; t < m_targets.size(); ++t )
        {
            if ( m_targets.begin() + static_cast<std::ptrdiff_t>( t ) == offPanel )
                row->m_target.addSectionHeading( "Single grains: hardly heard" );
            row->m_target.addItem( juce::String( granular::paramDesc( m_targets[t] ).m_group ) + ": " +
                                       granular::paramDesc( m_targets[t] ).m_name,
                                   static_cast<int>( t ) + 2 );
        }
        row->m_depth.setSliderStyle( juce::Slider::LinearBar );
        row->m_depth.setRange( -1.0, 1.0, 0.001 );
        row->m_depth.setDoubleClickReturnValue( true, 0.0 );
        row->m_depth.setNumDecimalPlacesToDisplay( 3 );
        for ( juce::ComboBox *c : { &row->m_source, &row->m_target, &row->m_via } )
        {
            c->onChange = [this] { store(); };
            addAndMakeVisible( *c );
        }
        row->m_depth.onValueChange = [this] { store(); };
        addAndMakeVisible( row->m_depth );
        m_rows.push_back( std::move( row ) );
    }
    load();
    startTimerHz( 20 );
}

int MatrixView::neededHeight()
{
    return BoxTitle + 18 + ( granular::ModRows / 2 ) * MatrixRow + 12;
}

void MatrixView::load()
{
    const juce::String text = m_proc.modText();
    granular::ModRow   rows[granular::ModRows];
    granular::modRowsFromText( text.toStdString(), rows, granular::ModRows );
    m_loading = true;
    for ( int r = 0; r < granular::ModRows; ++r )
    {
        Row &w = *m_rows[static_cast<size_t>( r )];
        w.m_source.setSelectedId( static_cast<int>( rows[r].m_source ) + 1, juce::dontSendNotification );
        int t = 1;
        for ( size_t k = 0; k < m_targets.size(); ++k )
            if ( static_cast<int>( m_targets[k] ) == rows[r].m_target ) t = static_cast<int>( k ) + 2;
        w.m_target.setSelectedId( t, juce::dontSendNotification );
        w.m_depth.setValue( rows[r].m_depth, juce::dontSendNotification );
        w.m_via.setSelectedId( static_cast<int>( rows[r].m_via ) + 1, juce::dontSendNotification );
    }
    m_loading = false;
    m_shown = text;
}

void MatrixView::store()
{
    if ( m_loading ) return;
    granular::ModRow rows[granular::ModRows];
    for ( int r = 0; r < granular::ModRows; ++r )
    {
        const Row &w = *m_rows[static_cast<size_t>( r )];
        rows[r].m_source = static_cast<granular::ModSourceE>( std::max( 0, w.m_source.getSelectedId() - 1 ) );
        const int t = w.m_target.getSelectedId() - 2;
        rows[r].m_target = t >= 0 && t < static_cast<int>( m_targets.size() ) ? static_cast<int>( m_targets[static_cast<size_t>( t )] ) : -1;
        rows[r].m_depth = static_cast<float>( w.m_depth.getValue() );
        rows[r].m_via = static_cast<granular::ModSourceE>( std::max( 0, w.m_via.getSelectedId() - 1 ) );
    }
    m_shown = granular::modRowsToText( rows, granular::ModRows );
    m_proc.editModText( m_shown );   // by hand: an undo step
}

void MatrixView::timerCallback()
{
    if ( m_proc.modText() != m_shown ) load();
    if ( isShowing() ) repaint();   // twenty times a second: only while in sight (as Noctuary's browser in 2ff6b79)
}

void MatrixView::resized()
{
    const int colW = ( getWidth() - 20 ) / 2;
    for ( int r = 0; r < granular::ModRows; ++r )
    {
        const int  col = r / ( granular::ModRows / 2 ), line = r % ( granular::ModRows / 2 );
        auto       row = juce::Rectangle<int>( 8 + col * ( colW + 4 ), BoxTitle + 18 + line * MatrixRow, colW, MatrixRow - 3 );
        Row       &w = *m_rows[static_cast<size_t>( r )];
        row.removeFromLeft( 14 );   // the source's light
        const int unit = row.getWidth() / 10;
        w.m_source.setBounds( row.removeFromLeft( unit * 3 ).reduced( 1, 0 ) );
        w.m_target.setBounds( row.removeFromLeft( unit * 3 ).reduced( 1, 0 ) );
        w.m_depth.setBounds( row.removeFromLeft( unit * 2 ).reduced( 1, 0 ) );
        w.m_via.setBounds( row.reduced( 1, 0 ) );
    }
}

void MatrixView::paint( juce::Graphics &g )
{
    const frame::Skin &s = zodiacalui::skin();
    const auto         r = getLocalBounds().reduced( 4 ).toFloat();
    const juce::Colour c = s.family( F::MOTION );
    g.setColour( s.m_group );
    g.fillRoundedRectangle( r, s.m_radius );
    g.setColour( c.withAlpha( 0.35f ) );
    g.drawRoundedRectangle( r.reduced( 0.5f ), s.m_radius, 1.0f );
    g.setColour( c );
    g.fillRoundedRectangle( r.getX() + 8.0f, r.getY() + 7.0f, 3.0f, 10.0f, 1.5f );
    g.setFont( juce::FontOptions( 13.0f ) );
    g.drawText( "MATRIX  -  source > target x depth (x via)", r.withHeight( static_cast<float>( BoxTitle ) ).withTrimmedLeft( 16.0f ).toNearestInt(),
                juce::Justification::centredLeft );
    g.setColour( s.m_dim );
    g.setFont( juce::FontOptions( 11.0f ) );
    const int colW = ( getWidth() - 20 ) / 2;
    for ( int col = 0; col < 2; ++col )
    {
        const int x = 8 + col * ( colW + 4 ) + 14, unit = ( colW - 14 ) / 10;
        const int y = BoxTitle + 2;
        g.drawText( "Source", x, y, unit * 3, 14, juce::Justification::centredLeft );
        g.drawText( "Target", x + unit * 3, y, unit * 3, 14, juce::Justification::centredLeft );
        g.drawText( "Depth", x + unit * 6, y, unit * 2, 14, juce::Justification::centredLeft );
        g.drawText( "Via", x + unit * 8, y, unit * 2, 14, juce::Justification::centredLeft );
    }
    for ( int i = 0; i < granular::ModRows; ++i )
    {   // a light per row: its source now (bright when high), in the colour of its sign
        const Row &w = *m_rows[static_cast<size_t>( i )];
        const auto src = static_cast<granular::ModSourceE>( std::max( 0, w.m_source.getSelectedId() - 1 ) );
        if ( src == granular::ModSourceE::OFF ) continue;
        float v = m_proc.engine().sourceValue( src );
        if ( granular::isUnipolarSource( src ) ) v = 2.0f * v - 1.0f;
        const auto b = w.m_source.getBounds();
        const float cx = static_cast<float>( b.getX() ) - 8.0f, cy = static_cast<float>( b.getCentreY() );
        g.setColour( ( v >= 0.0f ? s.m_accent : s.family( F::SPACE ) ).withAlpha( 0.25f + 0.75f * std::fabs( v ) ) );
        g.fillEllipse( cx - 4.0f, cy - 4.0f, 8.0f, 8.0f );
    }
}

bool ZodiacalEditor::isBigPage( int index ) const
{
    if ( index < 0 || index >= static_cast<int>( m_pages.size() ) ) return false;
    const juce::Component *p = m_pages[static_cast<size_t>( index )].get();
    return dynamic_cast<const MapPage *>( p ) != nullptr || dynamic_cast<const JourneyPage *>( p ) != nullptr ||
           dynamic_cast<const CastPage *>( p ) != nullptr ||
           dynamic_cast<const MatrixView *>( p ) != nullptr;   // the matrix's 32 rows take the picture's place too
}
