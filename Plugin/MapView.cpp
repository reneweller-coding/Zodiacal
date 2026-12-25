/**
 * @file MapView.cpp
 * @brief The Map and Journeys pages (MapView.h).
 * @author Rene Weller
 */
#include "MapView.h"

#include "Theme.h"
#include "granular/Presets.h"

#include <cmath>

namespace
{
constexpr int NumMoods = 8;   ///< the bank's moods (make_presets.py MOODS)
/** @brief The moods as the bank names them in a preset's group ("Group/Mood"). */
const char *const MoodNames[NumMoods] = { "As It Is", "Deep", "Far", "Slow", "Bright", "Looping", "Night", "Wide" };

/**
 * @brief A preset's mood.
 * @param[in] index  the preset
 * @return 0 .. NumMoods - 1
 */
int moodOf( int index )
{
    static std::vector<int> moods;
    if ( moods.empty() )
    {
        moods.resize( static_cast<size_t>( granular::numPresets() ), 0 );
        for ( int i = 0; i < granular::numPresets(); ++i )
        {
            const juce::String m =
                juce::String( granular::factoryPreset( i ).m_group ).fromFirstOccurrenceOf( "/", false, false );
            for ( int k = 0; k < NumMoods; ++k )
                if ( m == MoodNames[k] ) moods[static_cast<size_t>( i )] = k;
        }
    }
    return index >= 0 && index < static_cast<int>( moods.size() ) ? moods[static_cast<size_t>( index )] : 0;
}

/**
 * @brief A mood's colour.
 * @param[in] mood  0 .. NumMoods - 1
 * @return its colour
 */
juce::Colour moodColour( int mood )
{
    static const float Hue[NumMoods] = { 0.10f, 0.62f, 0.55f, 0.75f, 0.15f, 0.88f, 0.68f, 0.45f };
    static const float Sat[NumMoods] = { 0.45f, 0.65f, 0.35f, 0.40f, 0.70f, 0.55f, 0.30f, 0.55f };
    return juce::Colour::fromHSV( Hue[mood], Sat[mood], mood == 6 ? 0.75f : 0.95f, 1.0f );
}

/**
 * @brief Seconds as m:ss or h:mm:ss.
 * @param[in] s  seconds
 * @return the text
 */
juce::String clock( double s )
{
    return juce::String( granular::Journey::timeText( std::max( 0.0, s ) ) );
}
}   // namespace

// ---------------------------------------------------------------------------------------------------------------- map

MapView::MapView( ZodiacalProcessor &proc ) : m_proc( proc )
{
    startTimerHz( 15 );
}

juce::Point<float> MapView::toScreen( float x, float y ) const
{
    return { m_area.getX() + ( x - m_view.getX() ) / m_view.getWidth() * m_area.getWidth(),
             m_area.getBottom() - ( y - m_view.getY() ) / m_view.getHeight() * m_area.getHeight() };
}

juce::Point<float> MapView::toMap( juce::Point<float> p ) const
{
    return { m_view.getX() + ( p.x - m_area.getX() ) / m_area.getWidth() * m_view.getWidth(),
             m_view.getY() + ( m_area.getBottom() - p.y ) / m_area.getHeight() * m_view.getHeight() };
}

int MapView::presetAt( juce::Point<float> p, float reach ) const
{
    int   best = -1;
    float bestD = reach * reach;
    for ( int i = 0; i < granular::presetMapSize(); ++i )
    {
        float x, y;
        granular::presetMapPosition( i, x, y );
        const auto  s = toScreen( x, y );
        const float d = s.getDistanceSquaredFrom( p );
        if ( d < bestD )
        {
            bestD = d;
            best = i;
        }
    }
    return best;
}

void MapView::resized()
{
    m_area = getLocalBounds().toFloat().reduced( 8.0f, 6.0f ).withTrimmedBottom( 18.0f );
    drawPoints();
}

void MapView::drawPoints()
{
    if ( m_area.isEmpty() ) return;
    m_points = juce::Image( juce::Image::ARGB, getWidth(), getHeight(), true );
    juce::Graphics g( m_points );
    const float    zoom = 1.0f / m_view.getWidth();
    const float    size = std::min( 6.0f, 2.4f + 0.4f * std::sqrt( zoom ) );
    const float    alpha = zoom > 4.0f ? 0.95f : 0.75f;
    for ( int i = 0; i < granular::presetMapSize(); ++i )
    {
        float x, y;
        granular::presetMapPosition( i, x, y );
        if ( !m_view.expanded( 0.02f ).contains( x, y ) ) continue;
        const auto s = toScreen( x, y );
        g.setColour( moodColour( moodOf( i ) ).withAlpha( alpha ) );
        g.fillEllipse( s.x - size * 0.5f, s.y - size * 0.5f, size, size );
    }
}

void MapView::paint( juce::Graphics &g )
{
    using namespace zodiacalui;
    g.setColour( colour::Panel.withAlpha( 0.6f ) );
    g.fillRoundedRectangle( getLocalBounds().toFloat(), 6.0f );
    g.setColour( colour::Faint.withAlpha( 0.6f ) );
    g.drawRoundedRectangle( m_area, 4.0f, 1.0f );
    if ( m_points.isValid() ) g.drawImageAt( m_points, 0, 0 );
    const auto &map = m_proc.map();
    g.saveState();
    g.reduceClipRegion( m_area.toNearestInt() );
    // the route: its waypoints in order
    const auto &route = m_proc.route();
    if ( route.count() > 0 )
    {
        juce::Path p;
        for ( int i = 0; i < route.count(); ++i )
        {
            const auto s = toScreen( route.point( i ).m_x, route.point( i ).m_y );
            if ( i == 0 )
                p.startNewSubPath( s );
            else
                p.lineTo( s );
        }
        g.setColour( colour::Ink.withAlpha( route.running() ? 0.55f : 0.25f ) );
        g.strokePath( p, juce::PathStrokeType( 1.2f ) );
        for ( int i = 0; i < route.count(); ++i )
        {
            const auto s = toScreen( route.point( i ).m_x, route.point( i ).m_y );
            const bool now = route.running() && i == route.segment();
            g.setColour( now ? colour::Accent : colour::Ink.withAlpha( 0.6f ) );
            g.drawEllipse( s.x - 5.0f, s.y - 5.0f, 10.0f, 10.0f, now ? 2.0f : 1.0f );
        }
    }
    // the cursor and the presets round it
    const auto  c = toScreen( map.m_x, map.m_y );
    const auto &around = m_proc.mapAround();
    if ( map.m_on )
        for ( int k = 0; k < around.m_count; ++k )
        {
            float x, y;
            granular::presetMapPosition( around.m_index[k], x, y );
            const auto s = toScreen( x, y );
            g.setColour( colour::Accent.withAlpha( 0.15f + 0.8f * around.m_weight[k] ) );
            g.drawLine( c.x, c.y, s.x, s.y, 1.0f + 2.0f * around.m_weight[k] );
            g.fillEllipse( s.x - 3.5f, s.y - 3.5f, 7.0f, 7.0f );
        }
    g.setColour( map.m_on ? colour::Accent : colour::Dim );
    g.drawEllipse( c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f, 2.0f );
    g.drawLine( c.x - 14.0f, c.y, c.x - 10.0f, c.y, 1.5f );
    g.drawLine( c.x + 10.0f, c.y, c.x + 14.0f, c.y, 1.5f );
    g.drawLine( c.x, c.y - 14.0f, c.x, c.y - 10.0f, 1.5f );
    g.drawLine( c.x, c.y + 10.0f, c.x, c.y + 14.0f, 1.5f );
    // the preset under the mouse
    if ( m_hover >= 0 )
    {
        float x, y;
        granular::presetMapPosition( m_hover, x, y );
        const auto         s = toScreen( x, y );
        const auto        &p = granular::factoryPreset( m_hover );
        const juce::String text = juce::String( p.m_name ) + "   " + juce::String( p.m_group ).replace( "/", " - " );
        g.setFont( juce::FontOptions( 13.0f ) );
        const int              w = juce::GlyphArrangement::getStringWidthInt( g.getCurrentFont(), text ) + 14;
        juce::Rectangle<float> box( s.x + 10.0f, s.y - 24.0f, static_cast<float>( w ), 20.0f );
        if ( box.getRight() > m_area.getRight() ) box.setX( s.x - 10.0f - box.getWidth() );
        if ( box.getY() < m_area.getY() ) box.setY( s.y + 6.0f );
        g.setColour( colour::Panel.withAlpha( 0.92f ) );
        g.fillRoundedRectangle( box, 4.0f );
        g.setColour( colour::Ink );
        g.drawText( text, box, juce::Justification::centred );
        g.setColour( moodColour( moodOf( m_hover ) ) );
        g.drawEllipse( s.x - 5.0f, s.y - 5.0f, 10.0f, 10.0f, 1.5f );
    }
    g.restoreState();
    // the axes and the moods
    g.setFont( juce::FontOptions( 11.0f ) );
    g.setColour( colour::Dim );
    const auto         legend = getLocalBounds().toFloat().removeFromBottom( 18.0f ).reduced( 10.0f, 0.0f );
    const juce::String hint = "dark  <  >  bright        up: moving        wheel: zoom, right drag: move, double click: all";
    // The moods' width; where hint and moods would run into each other (a narrower map since 04.12.2026, beside the
    // boxes), the hint takes the line above.
    float moods = 0.0f;
    for ( int k = 0; k < NumMoods; ++k )
        moods += static_cast<float>( juce::GlyphArrangement::getStringWidthInt( g.getCurrentFont(), MoodNames[k] ) ) + 18.0f;
    const bool apart =
        static_cast<float>( juce::GlyphArrangement::getStringWidthInt( g.getCurrentFont(), hint ) ) + 24.0f + moods >
        legend.getWidth();
    g.drawText( hint, apart ? legend.translated( 0.0f, -16.0f ) : legend, juce::Justification::centredLeft );
    float x = legend.getRight();
    for ( int k = NumMoods; k-- > 0; )
    {
        const float w =
            static_cast<float>( juce::GlyphArrangement::getStringWidthInt( g.getCurrentFont(), MoodNames[k] ) ) + 18.0f;
        x -= w;
        g.setColour( moodColour( k ) );
        g.fillEllipse( x, legend.getCentreY() - 3.0f, 6.0f, 6.0f );
        g.setColour( colour::Dim );
        g.drawText( MoodNames[k], juce::Rectangle<float>( x + 9.0f, legend.getY(), w - 9.0f, legend.getHeight() ),
                    juce::Justification::centredLeft );
    }
}

void MapView::mouseDown( const juce::MouseEvent &e )
{
    if ( e.mods.isRightButtonDown() || e.mods.isMiddleButtonDown() )
    {
        m_panning = true;
        m_panFrom = e.position;
        m_viewFrom = m_view;
        return;
    }
    m_panning = false;
    const int          hit = presetAt( e.position, 6.0f );
    juce::Point<float> at = toMap( e.position );
    if ( hit >= 0 ) granular::presetMapPosition( hit, at.x, at.y );
    if ( m_proc.route().running() ) m_proc.stopRoute();
    if ( !m_proc.map().m_on ) m_proc.setMapOn( true );
    m_proc.setMapCursor( at.x, at.y );
    repaint();
}

void MapView::mouseDrag( const juce::MouseEvent &e )
{
    if ( m_panning )
    {
        const float dx = ( e.position.x - m_panFrom.x ) / m_area.getWidth() * m_viewFrom.getWidth();
        const float dy = ( e.position.y - m_panFrom.y ) / m_area.getHeight() * m_viewFrom.getHeight();
        m_view = m_viewFrom.translated( -dx, dy );
        drawPoints();
        repaint();
        return;
    }
    const auto at = toMap( e.position );
    m_proc.setMapCursor( at.x, at.y );
    repaint();
}

void MapView::mouseMove( const juce::MouseEvent &e )
{
    const int hit = presetAt( e.position, 6.0f );
    if ( hit != m_hover )
    {
        m_hover = hit;
        repaint();
    }
}

void MapView::mouseExit( const juce::MouseEvent & )
{
    m_hover = -1;
    repaint();
}

void MapView::mouseWheelMove( const juce::MouseEvent &e, const juce::MouseWheelDetails &wheel )
{
    const float factor = wheel.deltaY > 0.0f ? 1.0f / 1.25f : 1.25f;
    const auto  at = toMap( e.position );
    const float w = std::clamp( m_view.getWidth() * factor, 1.0f / 64.0f, 1.0f );
    const float h = std::clamp( m_view.getHeight() * factor, 1.0f / 64.0f, 1.0f );
    // the place under the mouse stays there
    const float fx = ( at.x - m_view.getX() ) / m_view.getWidth(), fy = ( at.y - m_view.getY() ) / m_view.getHeight();
    m_view = { at.x - fx * w, at.y - fy * h, w, h };
    drawPoints();
    repaint();
}

void MapView::mouseDoubleClick( const juce::MouseEvent & )
{
    m_view = { 0.0f, 0.0f, 1.0f, 1.0f };
    drawPoints();
    repaint();
}

void MapView::timerCallback()
{
    const auto  &m = m_proc.map();
    const auto  &a = m_proc.mapAround();
    juce::String stamp = juce::String( m.m_x, 4 ) + juce::String( m.m_y, 4 ) + ( m.m_on ? "on" : "off" ) +
                         juce::String( m_proc.route().segment() ) + ( m_proc.route().running() ? "r" : "" ) +
                         juce::String( m_proc.route().count() );
    for ( int k = 0; k < a.m_count; ++k ) stamp << a.m_index[k] << ":" << juce::String( a.m_weight[k], 2 );
    if ( stamp != m_stamp )
    {
        m_stamp = stamp;
        repaint();
    }
}

// ----------------------------------------------------------------------------------------------------------- map page

MapPage::MapPage( ZodiacalProcessor &proc ) : m_proc( proc ), m_map( proc )
{
    addAndMakeVisible( m_map );
    m_on.setToggleState( proc.map().m_on, juce::dontSendNotification );
    m_on.onClick = [this] { m_proc.setMapOn( m_on.getToggleState() ); };
    addAndMakeVisible( m_on );
    auto slider = [this]( juce::Slider &s, double lo, double hi, double v, double skewMid, const juce::String &suffix,
                          std::function<void()> f )
    {
        s.setSliderStyle( juce::Slider::RotaryHorizontalVerticalDrag );   // knobs, as the pages' (04.12.2026)
        s.setTextBoxStyle( juce::Slider::TextBoxBelow, false, 70, 20 );
        s.setRange( lo, hi, 0.01 );
        s.setSkewFactorFromMidPoint( skewMid );
        s.setValue( v, juce::dontSendNotification );
        s.setTextValueSuffix( suffix );
        s.onValueChange = std::move( f );
        addAndMakeVisible( s );
    };
    slider( m_radius, 0.1, 4.0, proc.map().m_radius, 0.8, "",
            [this] { m_proc.setMapRadius( static_cast<float>( m_radius.getValue() ) ); } );
    slider( m_glide, 0.2, 30.0, proc.map().m_glide, 4.0, " s",
            [this] { m_proc.setMapGlide( static_cast<float>( m_glide.getValue() ) ); } );
    slider( m_speed, 0.1, 10.0, proc.routeSpeed(), 1.0, "x",
            [this] { m_proc.setRouteSpeed( static_cast<float>( m_speed.getValue() ) ); } );
    for ( int i = 0; i < granular::numRoutePresets(); ++i )
        m_routes.addItem( granular::routePreset( i ).m_name, i + 1 );
    m_routes.setSelectedId( 1, juce::dontSendNotification );
    addAndMakeVisible( m_routes );
    m_walk.onClick = [this] { m_proc.startRoute( m_routes.getSelectedId() - 1, m_loop.getToggleState() ); };
    m_stop.onClick = [this] { m_proc.stopRoute(); };
    m_loop.setToggleState( true, juce::dontSendNotification );
    addAndMakeVisible( m_walk );
    addAndMakeVisible( m_stop );
    addAndMakeVisible( m_loop );
    m_status.setJustificationType( juce::Justification::topLeft );
    m_status.setFont( juce::FontOptions( 12.0f ) );
    m_status.setColour( juce::Label::textColourId, zodiacalui::colour::Ink );
    addAndMakeVisible( m_status );
    startTimerHz( 4 );
}

void MapPage::resized()
{
    // As Empyrean's Map page (04.12.2026): the map in a box on the left; on the right the map's knobs and the route's
    // pace in boxes, and under them the route with its buttons and what it does.
    auto r = getLocalBounds().reduced( 4 );
    auto side = r.removeFromRight( std::min( 440, r.getWidth() / 2 ) );
    r.removeFromRight( 8 );
    m_mapBox = r;
    m_map.setBounds( r.reduced( 10 ).withTrimmedTop( 4 ) );
    auto top = side.removeFromTop( 150 );
    m_paceBox = top.removeFromRight( 120 );
    top.removeFromRight( 8 );
    m_knobBox = top;
    side.removeFromTop( 8 );
    m_routeBox = side;
    auto k = m_knobBox.reduced( 12, 0 ).withTrimmedTop( 30 ).withTrimmedBottom( 10 );
    m_on.setBounds( k.removeFromLeft( 110 ).withSizeKeepingCentre( 110, 26 ).translated( 0, 6 ) );
    const int kw = k.getWidth() / 2;
    m_radius.setBounds( k.removeFromLeft( kw ).withTrimmedTop( 18 ) );
    m_glide.setBounds( k.withTrimmedTop( 18 ) );
    m_speed.setBounds( m_paceBox.reduced( 12, 0 ).withTrimmedTop( 48 ).withTrimmedBottom( 10 ) );
    auto row = m_routeBox.reduced( 12, 0 ).withTrimmedTop( 32 ).withHeight( 28 );
    m_routes.setBounds( row.removeFromLeft( std::min( 220, row.getWidth() - 140 ) ) );
    row.removeFromLeft( 8 );
    m_walk.setBounds( row.removeFromLeft( 28 ) );
    row.removeFromLeft( 4 );
    m_stop.setBounds( row.removeFromLeft( 28 ) );
    row.removeFromLeft( 8 );
    m_loop.setBounds( row );
    m_status.setBounds( m_routeBox.reduced( 12, 0 ).withTrimmedTop( 70 ).withTrimmedBottom( 10 ) );
}

void MapPage::paint( juce::Graphics &g )
{
    using namespace zodiacalui;
    const frame::Skin &s = skin();
    // The boxes as the parameter pages draw theirs (ParamPageView::paint).
    auto box = [&]( juce::Rectangle<int> b, const juce::String &title, frame::FamilyE family )
    {
        const auto         r = b.toFloat();
        const juce::Colour c = s.family( family );
        g.setColour( s.m_group );
        g.fillRoundedRectangle( r, s.m_radius );
        g.setColour( c.withAlpha( 0.35f ) );
        g.drawRoundedRectangle( r.reduced( 0.5f ), s.m_radius, 1.0f );
        if ( title.isEmpty() ) return;
        g.setColour( c );
        g.fillRoundedRectangle( r.getX() + 8.0f, r.getY() + 7.0f, 3.0f, 10.0f, 1.5f );
        g.setFont( juce::FontOptions( 13.0f ) );
        g.drawText( title.toUpperCase(), r.withHeight( 24.0f ).withTrimmedLeft( 16.0f ).toNearestInt(),
                    juce::Justification::centredLeft );
    };
    box( m_mapBox, {}, frame::FamilyE::SPACE );
    box( m_knobBox, "Map", frame::FamilyE::SPACE );
    box( m_paceBox, "Route", frame::FamilyE::MOTION );
    box( m_routeBox, "Route: the built-in routes over the map", frame::FamilyE::MOTION );
    g.setColour( colour::Dim );
    g.setFont( juce::FontOptions( 12.0f ) );
    auto label = [&]( const juce::Component &c, const char *text )
    { g.drawText( text, c.getX(), c.getY() - 18, c.getWidth(), 16, juce::Justification::centred ); };
    label( m_radius, "Radius" );
    label( m_glide, "Glide" );
    label( m_speed, "Pace" );
}

void MapPage::timerCallback()
{
    const auto &m = m_proc.map();
    m_on.setToggleState( m.m_on, juce::dontSendNotification );
    if ( !m_radius.isMouseButtonDown() ) m_radius.setValue( m.m_radius, juce::dontSendNotification );
    juce::String text;
    const auto  &a = m_proc.mapAround();
    if ( m.m_on && a.m_count > 0 )
    {
        text << "Nearest: " << granular::factoryPreset( a.m_index[0] ).m_name << "\n";
        for ( int k = 0; k < a.m_count; ++k )
            if ( a.m_weight[k] > 0.005f )
                text << "  " << juce::String( std::lround( 100.0f * a.m_weight[k] ) ) << " %  "
                     << granular::factoryPreset( a.m_index[k] ).m_name << "\n";
    }
    else
        text << "Click the map: the cursor plays the presets round it.\n";
    const auto &r = m_proc.route();
    if ( r.running() && m_proc.routeIndex() >= 0 )
        text << "\nWalking " << granular::routePreset( m_proc.routeIndex() ).m_name << ": point " << ( r.segment() + 1 )
             << " of " << r.count();
    m_status.setText( text, juce::dontSendNotification );
}

// ------------------------------------------------------------------------------------------------------- journey page

JourneyPage::JourneyPage( ZodiacalProcessor &proc ) : m_proc( proc )
{
    for ( int i = 0; i < granular::numBuiltinJourneys(); ++i )
    {
        granular::Journey j;
        j.parse( granular::builtinJourneyText( i ) );
        m_journeys.push_back( j );
    }
    // The headings (04.12.2026, Rene: "eine noch kleinteiligere Unterteilung"): every journey's "# group:" line,
    // made by make_journeys.py -- Space's regions first, then the whole nights, the families by name, More, Yours.
    auto groupOf = []( const juce::String &text )
    {
        const int at = text.indexOf( "# group: " );
        return at < 0 ? juce::String( "More" )
                      : text.substring( at + 9, text.indexOfChar( at, '\n' ) < 0 ? text.length()
                                                                                  : text.indexOfChar( at, '\n' ) )
                            .trim();
    };
    auto rank = []( const juce::String &h ) { return h.startsWith( "Space" ) ? 0 : h == "Whole Nights" ? 1
                                                     : h == "More"           ? 3 : h == "Yours" ? 4 : 2; };
    std::map<juce::String, std::vector<int>> groups;
    for ( int i = 0; i < static_cast<int>( m_journeys.size() ); ++i )
        groups[groupOf( granular::builtinJourneyText( i ) )].push_back( i );
    std::vector<juce::String> heads;
    for ( const auto &g : groups ) heads.push_back( g.first );
    std::stable_sort( heads.begin(), heads.end(),
                      [&]( const juce::String &a, const juce::String &b ) { return rank( a ) < rank( b ); } );
    for ( const auto &h : heads )
    {
        m_box.addSectionHeading( h );
        for ( int i : groups[h] ) m_box.addItem( juce::String( m_journeys[static_cast<size_t>( i )].m_name ), i + 1 );
    }
    m_box.setTextWhenNothingSelected( "Choose a journey" );
    m_box.onChange = [this] { repaint(); };   // choosing shows it; Play starts it
    addAndMakeVisible( m_box );
    m_play.onClick = [this]
    {
        if ( shown() < 0 )
        {
            m_box.showPopup();
            return;
        }
        m_proc.startJourney( shown() );
        repaint();
    };
    m_stop.onClick = [this] { m_proc.stopJourney(); };
    addAndMakeVisible( m_play );
    addAndMakeVisible( m_stop );
    m_box.setSelectedId( 1, juce::dontSendNotification );
    startTimerHz( 2 );
}

int JourneyPage::shown() const
{
    // the one under way first, as Empyrean's timeline shows it
    if ( m_proc.journey().running() && m_proc.journeyIndex() >= 0 &&
         m_proc.journeyIndex() < static_cast<int>( m_journeys.size() ) )
        return m_proc.journeyIndex();
    const int i = m_box.getSelectedId() - 1;
    return i >= 0 && i < static_cast<int>( m_journeys.size() ) ? i : -1;
}

int JourneyPage::stepUnderMouse() const
{
    if ( !m_timeline.contains( m_mouse ) || shown() < 0 ) return -1;
    const auto bs = blocks( m_journeys[static_cast<size_t>( shown() )], m_timeline );
    for ( size_t k = 0; k < bs.size(); ++k )
        if ( m_mouse.x >= bs[k].first && m_mouse.x < bs[k].second ) return static_cast<int>( k );
    return -1;
}

void JourneyPage::mouseMove( const juce::MouseEvent &e )
{
    m_mouse = e.position;
}

juce::String JourneyPage::getTooltip()
{
    const int k = stepUnderMouse();
    if ( k < 0 ) return {};
    const auto &st = m_journeys[static_cast<size_t>( shown() )].m_steps[static_cast<size_t>( k )];
    return "Step " + juce::String( k + 1 ) + ": " + juce::String( st.m_preset ) + " -- stays " +
           juce::String( granular::Journey::rangeText( st.m_dwellLo, st.m_dwellHi ) ) + ", glides in over " +
           juce::String( granular::Journey::rangeText( st.m_fadeLo, st.m_fadeHi ) ) + ". A click: there.";
}

void JourneyPage::resized()
{
    auto r = getLocalBounds().reduced( 4 );
    m_top = r.removeFromTop( 72 );
    r.removeFromTop( 8 );
    m_bottom = r;
    auto row = m_top.reduced( 14, 0 ).withTrimmedTop( 30 ).withHeight( 28 );
    m_box.setBounds( row.removeFromLeft( std::min( 360, row.getWidth() / 2 ) ) );
    row.removeFromLeft( 8 );
    m_play.setBounds( row.removeFromLeft( 28 ) );
    row.removeFromLeft( 4 );
    m_stop.setBounds( row.removeFromLeft( 28 ) );
}

std::vector<std::pair<float, float>> JourneyPage::blocks( const granular::Journey &j, juce::Rectangle<float> band )
{
    std::vector<std::pair<float, float>> out;
    double                               total = 0.0;
    for ( const auto &s : j.m_steps ) total += std::max( 1.0, 0.5 * ( s.m_dwellLo + s.m_dwellHi ) );
    double at = 0.0;
    for ( const auto &s : j.m_steps )
    {
        const double w = std::max( 1.0, 0.5 * ( s.m_dwellLo + s.m_dwellHi ) );
        out.push_back( { band.getX() + band.getWidth() * static_cast<float>( at / total ),
                         band.getX() + band.getWidth() * static_cast<float>( ( at + w ) / total ) } );
        at += w;
    }
    return out;
}

void JourneyPage::mouseDown( const juce::MouseEvent &e )
{
    if ( !m_timeline.contains( e.position ) || shown() < 0 ) return;
    const auto bs = blocks( m_journeys[static_cast<size_t>( shown() )], m_timeline );
    for ( size_t k = 0; k < bs.size(); ++k )
        if ( e.position.x >= bs[k].first && e.position.x < bs[k].second )
        {
            m_proc.startJourney( shown(), static_cast<int>( k ) );
            repaint();
            return;
        }
}

void JourneyPage::timerCallback()
{
    const auto  &p = m_proc.journey();
    juce::String stamp = juce::String( p.running() ? 1 : 0 ) + ":" + juce::String( p.step() ) + ":" +
                         juce::String( static_cast<int>( p.remaining() ) ) + ":" +
                         juce::String( m_proc.journeyIndex() );
    if ( stamp != m_stamp )
    {
        m_stamp = stamp;
        repaint();
    }
}

void JourneyPage::paint( juce::Graphics &g )
{
    using namespace zodiacalui;
    const frame::Skin &s = skin();
    // The boxes as the parameter pages draw theirs (ParamPageView::paint).
    auto box = [&]( juce::Rectangle<int> b, const juce::String &title )
    {
        const auto        r = b.toFloat();
        const juce::Colour c = s.family( frame::FamilyE::MOTION );
        g.setColour( s.m_group );
        g.fillRoundedRectangle( r, s.m_radius );
        g.setColour( c.withAlpha( 0.35f ) );
        g.drawRoundedRectangle( r.reduced( 0.5f ), s.m_radius, 1.0f );
        g.setColour( c );
        g.fillRoundedRectangle( r.getX() + 8.0f, r.getY() + 7.0f, 3.0f, 10.0f, 1.5f );
        g.setFont( juce::FontOptions( 13.0f ) );
        g.drawText( title.toUpperCase(), r.withHeight( 24.0f ).withTrimmedLeft( 16.0f ).toNearestInt(),
                    juce::Justification::centredLeft );
    };
    const auto &p = m_proc.journey();
    box( m_top, "Journeys: presets in a row, each held a while and glided into the next" );
    {   // what plays, beside the buttons
        juce::String line = "No journey under way.";
        if ( p.running() && m_proc.journeyIndex() >= 0 )
            line = "Playing " + juce::String( m_journeys[static_cast<size_t>( m_proc.journeyIndex() )].m_name ) +
                   ", step " + juce::String( p.step() + 1 ) + ", " + clock( p.remaining() ) + " left";
        g.setColour( colour::Dim );
        g.setFont( juce::FontOptions( 13.0f ) );
        g.drawText( line, m_stop.getBounds().withX( m_stop.getRight() + 14 ).withRight( m_top.getRight() - 12 ),
                    juce::Justification::centredLeft );
    }
    const int sh = shown();
    box( m_bottom, sh < 0 ? juce::String( "Timeline" ) : juce::String( m_journeys[static_cast<size_t>( sh )].m_name ) );
    auto inner = m_bottom.toFloat().reduced( 16.0f, 0.0f ).withTrimmedTop( 28.0f ).withTrimmedBottom( 8.0f );
    if ( sh < 0 )
    {
        m_timeline = {};
        g.setColour( colour::Dim );
        g.setFont( juce::FontOptions( 13.0f ) );
        g.drawText( "Choose a journey in the box above: its steps are drawn here over time, the one under way lit while it runs.",
                    inner.removeFromTop( 20.0f ), juce::Justification::centredLeft );
        return;
    }
    const auto  &j = m_journeys[static_cast<size_t>( sh )];
    const bool   playing = p.running() && m_proc.journeyIndex() == sh;
    const auto   hue = s.family( frame::FamilyE::MOTION );
    double       total = 0.0;
    for ( const auto &st : j.m_steps ) total += std::max( 1.0, 0.5 * ( st.m_dwellLo + st.m_dwellHi ) );
    {   // what it is, and where it stands (as Empyrean's head line)
        juce::String head = juce::String( static_cast<int>( j.m_steps.size() ) ) + " steps, about " + clock( total ) +
                            ( m_proc.desk().goesRound( j.m_cyclic ) ? ", then again" : "" );
        if ( playing )
            head << "   -- step " << ( p.step() + 1 ) << ", " << clock( p.remaining() )
                 << " left in it (click a step: there)";
        else
            head << "   (not under way: a click on a step starts it there)";
        g.setColour( playing ? hue : colour::Dim );
        g.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
        g.drawText( head, inner.removeFromTop( 20.0f ), juce::Justification::centredLeft );
    }
    inner.removeFromTop( 8.0f );
    // The band: a block a step as wide as it stays, its glide a ramp rising into it, the preset's name on it; the step
    // under way lit and filling as its time goes. The hours under it.
    // the band as high as Empyrean's reads (a whole page of it looked empty), the steps listed under it
    m_timeline = inner.removeFromTop( std::min( 170.0f, std::max( 60.0f, inner.getHeight() - 22.0f ) ) );
    inner.removeFromTop( 22.0f );   // the hours
    const auto bs = blocks( j, m_timeline );
    const auto band = m_timeline;
    g.setFont( juce::FontOptions( 12.0f ) );
    for ( size_t k = 0; k < bs.size(); ++k )
    {
        const auto  &st = j.m_steps[k];
        const bool   now = playing && static_cast<int>( k ) == p.step();
        const double dwell = std::max( 1.0, 0.5 * ( st.m_dwellLo + st.m_dwellHi ) );
        const double glide = std::min( dwell, 0.5 * ( st.m_fadeLo + st.m_fadeHi ) );
        const float  x0 = bs[k].first, x1 = bs[k].second;
        const float  xg = x0 + ( x1 - x0 ) * static_cast<float>( glide / dwell );
        const juce::Colour c = now ? hue : ( playing ? s.m_raised.brighter( 0.35f ) : s.m_raised.brighter( 0.15f ) );
        juce::Path         ramp;
        ramp.startNewSubPath( x0, band.getBottom() );
        ramp.lineTo( xg, band.getY() );
        ramp.lineTo( xg, band.getBottom() );
        ramp.closeSubPath();
        g.setColour( c.withAlpha( now ? 0.35f : 0.6f ) );
        g.fillPath( ramp );
        g.setColour( c.withAlpha( now ? 0.35f : 0.8f ) );
        g.fillRect( juce::Rectangle<float>::leftTopRightBottom( xg, band.getY(), x1 - 1.0f, band.getBottom() ) );
        if ( now )
        {
            const float done = static_cast<float>( juce::jlimit( 0.0, 1.0, 1.0 - p.remaining() / dwell ) );
            g.setColour( hue.withAlpha( 0.85f ) );
            g.fillRect( juce::Rectangle<float>::leftTopRightBottom( x0, band.getY(), x0 + ( x1 - 1.0f - x0 ) * done,
                                                                    band.getBottom() ) );
        }
        g.setColour( now ? colour::Bg : colour::Ink.withAlpha( playing ? 0.85f : 0.7f ) );
        g.drawFittedText( juce::String( st.m_preset ),
                          juce::Rectangle<float>( xg + 4.0f, band.getY() + 2.0f, std::max( 0.0f, x1 - xg - 8.0f ),
                                                  band.getHeight() - 4.0f )
                              .toNearestInt(),
                          juce::Justification::centredLeft, 3, 0.7f );
    }
    {   // the hours under the band
        g.setColour( colour::Dim );
        g.setFont( juce::FontOptions( 11.0f ) );
        const double every = total > 4.0 * 3600.0 ? 3600.0 : ( total > 3600.0 ? 1800.0 : 600.0 );
        for ( double h = 0.0; total > 0.0 && h <= total; h += every )
        {
            const float x = band.getX() + band.getWidth() * static_cast<float>( h / total );
            g.drawVerticalLine( juce::roundToInt( x ), band.getBottom(), band.getBottom() + 4.0f );
            g.drawText( clock( h ), juce::Rectangle<float>( x - 30.0f, band.getBottom() + 4.0f, 60.0f, 14.0f ),
                        juce::Justification::centred );
        }
    }
    // The steps: each with how long it stays and glides in, in columns, the one under way lit.
    inner.removeFromTop( 10.0f );
    const int   n = static_cast<int>( j.m_steps.size() );
    const float rowH = 20.0f;
    const int   perCol = std::max( 1, static_cast<int>( inner.getHeight() / rowH ) );
    const int   cols = std::max( 1, std::min( 3, ( n + perCol - 1 ) / perCol ) );
    const float colW = inner.getWidth() / static_cast<float>( cols );
    g.setFont( juce::FontOptions( 12.5f ) );
    for ( int k = 0; k < n; ++k )
    {
        const int col = k / perCol;
        if ( col >= cols ) break;
        const auto  row = juce::Rectangle<float>( inner.getX() + static_cast<float>( col ) * colW,
                                                  inner.getY() + static_cast<float>( k % perCol ) * rowH, colW - 12.0f, rowH );
        const auto &st = j.m_steps[static_cast<size_t>( k )];
        const bool  now = playing && k == p.step();
        g.setColour( now ? colour::Accent : colour::Ink.withAlpha( 0.85f ) );
        g.drawText( juce::String( k + 1 ) + "  " + juce::String( st.m_preset ), row.withWidth( row.getWidth() * 0.55f ),
                    juce::Justification::centredLeft );
        g.setColour( colour::Dim );
        g.drawText( "stays " + juce::String( granular::Journey::rangeText( st.m_dwellLo, st.m_dwellHi ) ) + ", glide " +
                        juce::String( granular::Journey::rangeText( st.m_fadeLo, st.m_fadeHi ) ),
                    row.withTrimmedLeft( row.getWidth() * 0.55f ), juce::Justification::centredLeft );
    }
}
