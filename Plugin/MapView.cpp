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
    const auto legend = getLocalBounds().toFloat().removeFromBottom( 18.0f ).reduced( 10.0f, 0.0f );
    g.drawText( "dark  <  >  bright        up: moving        wheel: zoom, right drag: move, double click: all", legend,
                juce::Justification::centredLeft );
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
        s.setSliderStyle( juce::Slider::LinearHorizontal );
        s.setTextBoxStyle( juce::Slider::TextBoxRight, false, 64, 20 );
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
    auto r = getLocalBounds();
    auto side = r.removeFromRight( 250 ).reduced( 10, 8 );
    r.removeFromRight( 6 );
    m_map.setBounds( r );
    m_on.setBounds( side.removeFromTop( 26 ) );
    side.removeFromTop( 22 );
    m_radius.setBounds( side.removeFromTop( 24 ).withTrimmedLeft( 70 ) );
    side.removeFromTop( 4 );
    m_glide.setBounds( side.removeFromTop( 24 ).withTrimmedLeft( 70 ) );
    side.removeFromTop( 26 );
    m_routes.setBounds( side.removeFromTop( 26 ) );
    side.removeFromTop( 6 );
    auto row = side.removeFromTop( 26 );
    m_walk.setBounds( row.removeFromLeft( 70 ) );
    row.removeFromLeft( 6 );
    m_stop.setBounds( row.removeFromLeft( 70 ) );
    row.removeFromLeft( 6 );
    m_loop.setBounds( row );
    side.removeFromTop( 6 );
    m_speed.setBounds( side.removeFromTop( 24 ).withTrimmedLeft( 70 ) );
    side.removeFromTop( 12 );
    m_status.setBounds( side );
}

void MapPage::paint( juce::Graphics &g )
{
    using namespace zodiacalui;
    auto side = getLocalBounds().removeFromRight( 250 ).toFloat();
    g.setColour( colour::Panel.withAlpha( 0.55f ) );
    g.fillRoundedRectangle( side, 6.0f );
    g.setColour( colour::Dim );
    g.setFont( juce::FontOptions( 12.0f ) );
    auto label = [&]( const juce::Component &c, const char *text )
    { g.drawText( text, c.getX() - 70, c.getY(), 66, c.getHeight(), juce::Justification::centredLeft ); };
    label( m_radius, "Radius" );
    label( m_glide, "Glide" );
    label( m_speed, "Pace" );
    g.drawText( "ROUTES", m_routes.getX(), m_routes.getY() - 20, 200, 18, juce::Justification::centredLeft );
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
    m_list.setModel( this );
    m_list.setRowHeight( 22 );
    m_list.setColour( juce::ListBox::backgroundColourId, zodiacalui::colour::Panel.withAlpha( 0.55f ) );
    addAndMakeVisible( m_list );
    m_play.onClick = [this]
    {
        const int row = m_list.getSelectedRow();
        m_proc.startJourney( row >= 0 ? row : m_shown );
    };
    m_stop.onClick = [this] { m_proc.stopJourney(); };
    addAndMakeVisible( m_play );
    addAndMakeVisible( m_stop );
    m_list.selectRow( 0 );
    startTimerHz( 2 );
}

void JourneyPage::resized()
{
    auto r = getLocalBounds();
    auto left = r.removeFromLeft( 360 );
    auto buttons = left.removeFromBottom( 34 ).reduced( 4, 4 );
    m_play.setBounds( buttons.removeFromLeft( 90 ) );
    buttons.removeFromLeft( 8 );
    m_stop.setBounds( buttons.removeFromLeft( 90 ) );
    m_list.setBounds( left );
    r.removeFromLeft( 8 );
    m_stepsArea = r;
}

int JourneyPage::getNumRows()
{
    return static_cast<int>( m_journeys.size() );
}

void JourneyPage::paintListBoxItem( int row, juce::Graphics &g, int width, int height, bool selected )
{
    using namespace zodiacalui;
    if ( row < 0 || row >= getNumRows() ) return;
    const auto &j = m_journeys[static_cast<size_t>( row )];
    const bool  playing = m_proc.journey().running() && m_proc.journeyIndex() == row;
    if ( selected )
    {
        g.setColour( colour::Accent.withAlpha( 0.25f ) );
        g.fillRect( 0, 0, width, height );
    }
    g.setFont( juce::FontOptions( 13.0f ) );
    g.setColour( playing ? colour::Accent : colour::Ink );
    g.drawText( ( playing ? "> " : "  " ) + juce::String( j.m_name ), 6, 0, width - 70, height,
                juce::Justification::centredLeft );
    g.setColour( colour::Dim );
    g.drawText( clock( j.meanLength() ), width - 66, 0, 60, height, juce::Justification::centredRight );
}

void JourneyPage::listBoxItemDoubleClicked( int row, const juce::MouseEvent & )
{
    m_proc.startJourney( row );
}

void JourneyPage::selectedRowsChanged( int row )
{
    if ( row >= 0 ) m_shown = row;
    repaint();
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
    if ( !m_timeline.contains( e.position ) || m_shown < 0 || m_shown >= getNumRows() ) return;
    const auto bs = blocks( m_journeys[static_cast<size_t>( m_shown )], m_timeline );
    for ( size_t k = 0; k < bs.size(); ++k )
        if ( e.position.x >= bs[k].first && e.position.x < bs[k].second )
        {
            m_proc.startJourney( m_shown, static_cast<int>( k ) );
            m_list.repaint();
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
        m_list.repaint();
        repaint();
    }
}

void JourneyPage::paint( juce::Graphics &g )
{
    using namespace zodiacalui;
    auto r = m_stepsArea.toFloat();
    g.setColour( colour::Panel.withAlpha( 0.55f ) );
    g.fillRoundedRectangle( r, 6.0f );
    auto        inner = r.reduced( 12.0f, 8.0f );
    const auto &p = m_proc.journey();
    const bool  playing = p.running() && m_proc.journeyIndex() == m_shown;
    if ( m_shown < 0 || m_shown >= getNumRows() ) return;
    const auto &j = m_journeys[static_cast<size_t>( m_shown )];
    g.setFont( juce::FontOptions( 15.0f ) );
    g.setColour( colour::Accent );
    g.drawText( j.m_name, inner.removeFromTop( 22.0f ), juce::Justification::centredLeft );
    g.setFont( juce::FontOptions( 12.0f ) );
    g.setColour( colour::Dim );
    juce::String line = juce::String( static_cast<int>( j.m_steps.size() ) ) + " presets, about " +
                        clock( j.meanLength() ) + ( j.m_cyclic ? " a round, then again" : "" );
    if ( p.running() )
        line << "        playing: "
             << ( m_proc.journeyIndex() >= 0 ? m_journeys[static_cast<size_t>( m_proc.journeyIndex() )].m_name : "" )
             << ", step " << ( p.step() + 1 ) << ", " << clock( p.remaining() ) << " left";
    g.drawText( line, inner.removeFromTop( 18.0f ), juce::Justification::centredLeft );
    inner.removeFromTop( 6.0f );
    // The timeline (04.12.2026): a block a step, as long as its mean hold; where it plays, a line; a click goes there.
    m_timeline = inner.removeFromTop( 26.0f );
    {
        const auto bs = blocks( j, m_timeline );
        for ( size_t k = 0; k < bs.size(); ++k )
        {
            const bool now = playing && static_cast<int>( k ) == p.step();
            const auto b = juce::Rectangle<float>( bs[k].first, m_timeline.getY(), bs[k].second - bs[k].first,
                                                   m_timeline.getHeight() )
                               .reduced( 1.0f, 2.0f );
            g.setColour( now ? colour::Accent.withAlpha( 0.55f ) : colour::Ink.withAlpha( k % 2 ? 0.16f : 0.24f ) );
            g.fillRoundedRectangle( b, 3.0f );
            if ( now )
            {
                const auto  &st = j.m_steps[k];
                const double hold = std::max( 1.0, 0.5 * ( st.m_dwellLo + st.m_dwellHi ) );
                const float  x = b.getX() + b.getWidth() *
                                               static_cast<float>( juce::jlimit( 0.0, 1.0, 1.0 - p.remaining() / hold ) );
                g.setColour( colour::Accent );
                g.drawVerticalLine( static_cast<int>( x ), b.getY() - 2.0f, b.getBottom() + 2.0f );
            }
        }
    }
    g.setColour( colour::Dim );
    g.drawText( "click a step in the timeline to go there", inner.removeFromTop( 16.0f ),
                juce::Justification::centredLeft );
    inner.removeFromTop( 4.0f );
    const float rowH =
        std::min( 20.0f, inner.getHeight() / std::max<float>( 1.0f, static_cast<float>( j.m_steps.size() ) ) );
    for ( size_t k = 0; k < j.m_steps.size(); ++k )
    {
        auto       row = inner.removeFromTop( rowH );
        const bool now = playing && static_cast<int>( k ) == p.step();
        g.setColour( now ? colour::Accent : colour::Ink.withAlpha( 0.85f ) );
        g.drawText( ( now ? "> " : "  " ) + juce::String( j.m_steps[k].m_preset ),
                    row.removeFromLeft( row.getWidth() * 0.55f ), juce::Justification::centredLeft );
        g.setColour( colour::Dim );
        g.drawText( "hold " +
                        juce::String( granular::Journey::rangeText( j.m_steps[k].m_dwellLo, j.m_steps[k].m_dwellHi ) ) +
                        ",  glide " +
                        juce::String( granular::Journey::rangeText( j.m_steps[k].m_fadeLo, j.m_steps[k].m_fadeHi ) ),
                    row, juce::Justification::centredLeft );
    }
}
