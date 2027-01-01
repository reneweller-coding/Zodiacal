/**
 * @file GrainView.cpp
 * @brief The picture of what plays (GrainView.h).
 * @author Rene Weller
 */
#include "GrainView.h"

#include "Theme.h"
#include "granular/Catalog.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace
{
constexpr double Keep = 4.0;      ///< seconds a grain is kept after its birth at most
constexpr double Afterglow = 0.5; ///< seconds a grain fades after its end
constexpr double LitFor = 1.2;    ///< seconds a chosen unit glows
constexpr float  LowNote = 24.0f; ///< the cloud's lowest note
constexpr float  HighNote = 108.0f;  ///< and its highest

/**
 * @brief A category's colour: the light's warm half for the tonal clips, the cold half for the recordings.
 * @param[in] category  the category
 * @return its colour
 */
juce::Colour categoryColour( int category )
{
    if ( category < 0 ) return zodiacalui::colour::Dim;
    const bool  field = juce::String( granular::catalogCategory( category ) ).startsWith( "fr-" );
    const float h = static_cast<float>( ( category * 37 ) % 100 ) / 100.0f;
    return field ? juce::Colour::fromHSV( 0.52f + 0.16f * h, 0.45f, 0.95f, 1.0f )
                 : juce::Colour::fromHSV( 0.03f + 0.12f * h, 0.55f, 1.0f, 1.0f );
}

/**
 * @brief Who plays a grain, as its colour (21.11.2026, plan E1, after Empyrean's CloudView::sourceColour).
 * @param[in] source  a granular::GrainSourceE
 * @return its colour
 */
juce::Colour sourceColour( int source )
{
    using namespace zodiacalui;
    switch ( source )
    {
    case granular::GRAIN_CONDUCTOR: return colour::Accent;
    case granular::GRAIN_SECOND: return colour::Second;
    case granular::GRAIN_FIGURE: return colour::Figure;
    case granular::GRAIN_DROP: return colour::Dust;
    case granular::GRAIN_GROUND:
    case granular::GRAIN_BED: return colour::Ground;
    default: return colour::Played;
    }
}
}   // namespace

GrainView::GrainView( granular::Engine &engine ) : m_engine( engine )
{
    setOpaque( false );
    for ( auto &c : m_roll ) c.fill( 0 );
    startTimerHz( 30 );
}

void GrainView::resized()
{
    auto r = getLocalBounds().reduced( 6 );
    r.removeFromBottom( 18 );
    m_mapArea = r.removeFromLeft( r.getWidth() * 32 / 100 );
    r.removeFromLeft( 8 );
    m_cloudArea = r;
    if ( m_corner != nullptr )
        m_corner->setBounds( m_mapArea.reduced( 4 ).removeFromTop( 20 ).removeFromRight( std::min( 150, m_mapArea.getWidth() / 2 ) ) );
    drawMap();
}

void GrainView::placeCorner( juce::Component &c )
{
    m_corner = &c;
    addChildComponent( c );
    c.setVisible( !m_notes );
    resized();
}

void GrainView::showNotes( bool on )
{
    if ( on == m_notes ) return;
    m_notes = on;
    if ( m_corner != nullptr ) m_corner->setVisible( !on );
    repaint();
}

namespace
{
/**
 * @brief A sound's colour, as the Cast page draws its places: home in the conductor's family, the guests in three
 *        others.
 * @param[in] k  0 home, 1 .. 3 a guest
 * @return the colour
 */
juce::Colour soundColour( int k )
{
    const frame::Skin &skin = zodiacalui::skin();
    switch ( k )
    {
    case 0: return skin.family( frame::FamilyE::MOTION );
    case 1: return skin.family( frame::FamilyE::SOURCE );
    case 2: return skin.family( frame::FamilyE::FILTER );
    default: return skin.family( frame::FamilyE::ENVELOPE );
    }
}

/**
 * @brief A note's name as the panel writes it.
 * @param[in] n  MIDI
 * @return "C4", "F#3" ...
 */
juce::String noteName( int n )
{
    return juce::MidiMessage::getMidiNoteName( n, true, true, 4 );
}
}   // namespace

void GrainView::takeNotes()
{
    auto &col = m_roll[static_cast<size_t>( m_rollHead )];
    col.fill( 0 );
    const granular::CastPicture pic = m_engine.castPicture();
    for ( int i = 0; i < pic.m_count && i < granular::CastPicture::MaxNotes; ++i )
        if ( pic.m_note[i] >= 0 && pic.m_note[i] < 128 )
            col[static_cast<size_t>( pic.m_note[i] )] = static_cast<std::uint8_t>( 1 + std::clamp( pic.m_sound[i], 0, 3 ) );
    for ( int n = 0; n < 128; ++n )
        if ( col[static_cast<size_t>( n )] != 0 )
        {
            m_rollLo = std::min( m_rollLo, n - 2 );
            m_rollHi = std::max( m_rollHi, n + 2 );
        }
    m_rollHead = ( m_rollHead + 1 ) % RollCols;
}

void GrainView::paintNotes( juce::Graphics &g )
{
    using namespace zodiacalui;
    const auto plot = m_mapArea.toFloat().reduced( 4.0f ).withTrimmedTop( 14.0f ).withTrimmedRight( 30.0f );
    g.setColour( colour::Dim );
    g.setFont( juce::FontOptions( 11.0f ) );
    g.drawText( "notes, by the sound they play", m_mapArea.reduced( 4 ).withHeight( 14 ), juce::Justification::topLeft );
    const int   span = std::max( 12, m_rollHi - m_rollLo );
    const float rowH = plot.getHeight() / static_cast<float>( span );
    const float colW = plot.getWidth() / static_cast<float>( RollCols );
    auto        rowY = [&]( int n ) { return plot.getBottom() - ( static_cast<float>( n - m_rollLo ) + 0.5f ) * rowH; };
    g.setFont( juce::FontOptions( 9.5f ) );
    for ( int n = ( m_rollLo / 12 + 1 ) * 12; n < m_rollLo + span; n += 12 )
    {   // octave lines, a C named at its line
        const float y = plot.getBottom() - static_cast<float>( n - m_rollLo ) * rowH;
        g.setColour( colour::Faint.withAlpha( 0.5f ) );
        g.drawHorizontalLine( juce::roundToInt( y ), plot.getX(), plot.getRight() );
        g.setColour( colour::Dim.withAlpha( 0.7f ) );
        g.drawText( noteName( n ), juce::roundToInt( plot.getX() ) + 2, juce::roundToInt( y ) - 11, 28, 10,
                    juce::Justification::centredLeft );
    }
    for ( int k = 0; k < RollCols; ++k )
    {   // the newest column at the right; a held note becomes a bar
        const auto &col = m_roll[static_cast<size_t>( ( m_rollHead + k ) % RollCols )];
        const float x = plot.getX() + static_cast<float>( k ) * colW;
        const float age = static_cast<float>( k ) / static_cast<float>( RollCols );
        for ( int n = std::max( 0, m_rollLo ); n < std::min( 128, m_rollLo + span ); ++n )
            if ( const int s = col[static_cast<size_t>( n )]; s != 0 )
            {
                g.setColour( soundColour( s - 1 ).withAlpha( 0.25f + 0.7f * age ) );
                g.fillRect( x, plot.getBottom() - static_cast<float>( n - m_rollLo + 1 ) * rowH + rowH * 0.15f,
                            colW + 0.6f, rowH * 0.7f );
            }
    }
    // the notes sounding now named at the right edge, then every bar where it begins (a name that would cover
    // another is left out)
    const juce::Font font( juce::FontOptions( 9.5f ) );
    g.setFont( font );
    std::vector<juce::Rectangle<float>> taken;
    const auto &newest = m_roll[static_cast<size_t>( ( m_rollHead + RollCols - 1 ) % RollCols )];
    float       lastY = 1.0e9f;
    for ( int n = std::max( 0, m_rollLo ); n < std::min( 128, m_rollLo + span ); ++n )
        if ( const int s = newest[static_cast<size_t>( n )]; s != 0 )
        {
            const float y = std::min( rowY( n ), lastY - 10.0f );
            lastY = y;
            const juce::Rectangle<float> box( plot.getRight() + 3.0f, y - 5.0f, 28.0f, 10.0f );
            taken.push_back( box );
            g.setColour( soundColour( s - 1 ).brighter( 0.2f ) );
            g.drawText( noteName( n ), box, juce::Justification::centredLeft, false );
        }
    for ( int n = std::max( 0, m_rollLo ); n < std::min( 128, m_rollLo + span ); ++n )
    {
        int start = -1;
        for ( int k = 0; k <= RollCols; ++k )
        {
            const int s = k < RollCols ? m_roll[static_cast<size_t>( ( m_rollHead + k ) % RollCols )][static_cast<size_t>( n )] : 0;
            if ( s != 0 && start < 0 ) start = k;
            if ( s != 0 || start < 0 ) continue;
            if ( static_cast<float>( k - start ) * colW >= 20.0f )
            {
                const juce::String           name = noteName( n );
                const float                  tw = static_cast<float>( juce::GlyphArrangement::getStringWidthInt( font, name ) ) + 6.0f;
                const juce::Rectangle<float> box( plot.getX() + static_cast<float>( start ) * colW + 2.0f, rowY( n ) - 5.5f,
                                                  tw, 11.0f );
                bool free = box.getRight() < plot.getRight();
                for ( const auto &t : taken ) free = free && !t.intersects( box );
                if ( free )
                {
                    taken.push_back( box );
                    const int   was = m_roll[static_cast<size_t>( ( m_rollHead + start ) % RollCols )][static_cast<size_t>( n )];
                    const float age = static_cast<float>( start ) / static_cast<float>( RollCols );
                    g.setColour( colour::Panel.withAlpha( 0.85f ) );
                    g.fillRoundedRectangle( box, 2.5f );
                    g.setColour( soundColour( was - 1 ).brighter( 0.3f ).withAlpha( 0.45f + 0.55f * age ) );
                    g.drawText( name, box, juce::Justification::centred, false );
                }
            }
            start = -1;
        }
    }
}

void GrainView::rankAcross()
{
    // 04.12.2026 (Rene: "was zeigt eigentlich oben links das Fenster unter Grains?"): the noise as measured is 0 for
    // nearly every unit -- the map was a line on its left edge. Across by rank: from one clear note (a single harmonic
    // series holds its power) over chords and inharmonic tones to noise, each unit as far right as its share of the
    // corpus that is purer than it.
    const size_t        n = m_map.m_noise.size();
    std::vector<size_t> order;
    order.reserve( n );
    for ( size_t i = 0; i < n; ++i )
        if ( m_map.m_bright[i] >= 0.0f ) order.push_back( i );
    auto pitchOf = [this]( size_t i ) { return i < m_map.m_pitch.size() ? m_map.m_pitch[i] : 0.0f; };
    std::stable_sort( order.begin(), order.end(),
                      [this, &pitchOf]( size_t a, size_t b )
                      {
                          if ( m_map.m_noise[a] != m_map.m_noise[b] ) return m_map.m_noise[a] < m_map.m_noise[b];
                          return pitchOf( a ) > pitchOf( b );
                      } );
    m_x.assign( n, 0.0f );
    const float last = static_cast<float>( std::max<size_t>( 1, order.size() - 1 ) );
    for ( size_t r = 0; r < order.size(); ++r ) m_x[order[r]] = static_cast<float>( r ) / last;
}

void GrainView::drawMap()
{
    if ( m_mapArea.isEmpty() ) return;
    m_mapImage = juce::Image( juce::Image::ARGB, m_mapArea.getWidth(), m_mapArea.getHeight(), true );
    juce::Graphics g( m_mapImage );
    const float    w = static_cast<float>( m_mapArea.getWidth() ), h = static_cast<float>( m_mapArea.getHeight() );
    const size_t   n = m_map.m_bright.size();
    const float    alpha = n > 20000 ? 0.25f : n > 5000 ? 0.4f : 0.6f;
    for ( size_t i = 0; i < n; ++i )
    {
        if ( m_map.m_bright[i] < 0.0f ) continue;   // a silent unit
        const float x = 3.0f + m_x[i] * ( w - 6.0f );
        const float y = h - 3.0f - m_map.m_bright[i] * ( h - 6.0f );
        g.setColour( categoryColour( m_map.m_category[i] ).withAlpha( alpha ) );
        g.fillRect( x - 0.75f, y - 0.75f, 1.5f, 1.5f );
    }
}

void GrainView::timerCallback()
{
    if ( m_engine.corpusMap( m_map ) )
    {
        m_lit.assign( m_map.m_bright.size(), -100.0 );
        rankAcross();
        drawMap();
    }
    if ( ( ++m_tick & 1 ) == 0 ) takeNotes();   // the roll runs on, seen or not, so it is full when shown
    m_fresh.clear();
    m_now = m_engine.grainDots( m_fresh, m_since );
    for ( const auto &d : m_fresh )
    {
        m_since = std::max( m_since, d.m_born );
        m_dots.push_back( d );
        if ( d.m_unit >= 0 && d.m_unit < static_cast<int>( m_lit.size() ) ) m_lit[static_cast<size_t>( d.m_unit )] = d.m_born;
    }
    while ( !m_dots.empty() && ( m_dots.front().m_born < m_now - Keep || m_dots.size() > 12000 ) ) m_dots.pop_front();
    // The dots and the roll above are kept while away; the status lines and the drawing, thirty times a second, only
    // while in sight (18.12.2026, as Noctuary's browser in 2ff6b79): the map and the journeys' pages hide this view.
    if ( !isShowing() ) return;

    const auto  cs = m_engine.corpusStatus();
    const auto  st = m_engine.stats();
    juce::String line;
    switch ( cs.m_state )
    {
    case granular::CorpusStatus::StateE::NO_LIBRARY:
        line = "Noctuary's library was not found (the manual names the places it is looked for)";
        break;
    case granular::CorpusStatus::StateE::LOADING:
        line = "reading: " + juce::String( cs.m_done ) + " of " + juce::String( cs.m_total ) + " clips";
        break;
    case granular::CorpusStatus::StateE::READY:
        line = juce::String( cs.m_clips ) + " clips, " + juce::String( cs.m_seconds / 60.0, 1 ) + " min, " +
               juce::String( cs.m_units ) + " places to start a grain";
        break;
    default: line = "no corpus yet"; break;
    }
    line += "   |   " + juce::String( st.m_live ) + " grains alive, " + juce::String( std::lround( st.m_birthsPerSecond ) ) +
            " born a second, GPU " + juce::String( st.m_gpuMs, 2 ) + " ms a block";
    if ( st.m_dropped > 0 ) line += ", " + juce::String( st.m_dropped ) + " dropped";
    m_line = line;
    m_warn = cs.m_state == granular::CorpusStatus::StateE::LOADING ? juce::String()
                                                                   : juce::String::fromUTF8( corpusNote( cs ).c_str() );
    // who plays (plan E1): the notes sounding, by who began them
    m_who = juce::String( st.m_voices + st.m_figures ) + " notes: " + juce::String( st.m_conductor ) + " conductor, " +
            juce::String( st.m_second ) + " brain 2, " + juce::String( st.m_figures ) + " figures, " +
            juce::String( st.m_played ) + " played";
    repaint();
}

void GrainView::paint( juce::Graphics &g )
{
    using namespace zodiacalui;
    g.setColour( colour::Panel.withAlpha( 0.55f ) );
    g.fillRoundedRectangle( getLocalBounds().toFloat(), 6.0f );

    // the map (on the Harmony pages the notes)
    g.setColour( colour::Faint.withAlpha( 0.6f ) );
    g.drawRoundedRectangle( m_mapArea.toFloat(), 4.0f, 1.0f );
    if ( m_notes ) paintNotes( g );
    else if ( m_mapImage.isValid() ) g.drawImageAt( m_mapImage, m_mapArea.getX(), m_mapArea.getY() );
    const float mw = static_cast<float>( m_mapArea.getWidth() ), mh = static_cast<float>( m_mapArea.getHeight() );
    for ( size_t i = 0; i < m_lit.size() && !m_notes; ++i )
    {
        const double age = m_now - m_lit[i];
        if ( age > LitFor || age < -0.5 ) continue;
        const float a = static_cast<float>( 1.0 - std::max( 0.0, age ) / LitFor );
        const float x = static_cast<float>( m_mapArea.getX() ) + 3.0f + m_x[i] * ( mw - 6.0f );
        const float y = static_cast<float>( m_mapArea.getBottom() ) - 3.0f - m_map.m_bright[i] * ( mh - 6.0f );
        g.setColour( colour::Accent.withAlpha( 0.25f * a ) );
        g.fillEllipse( x - 5.0f, y - 5.0f, 10.0f, 10.0f );
        g.setColour( colour::Onset.withAlpha( a ) );
        g.fillEllipse( x - 1.8f, y - 1.8f, 3.6f, 3.6f );
    }
    g.setColour( colour::Dim );
    g.setFont( juce::FontOptions( 11.0f ) );
    if ( m_notes )
        g.drawText( "the conductors' notes, the newest at the right", m_mapArea.withTop( m_mapArea.getBottom() + 2 ).withHeight( 14 ),
                    juce::Justification::centred );
    else
    {
        g.drawText( "one note  <  where grains start  >  noise",
                    m_mapArea.withTop( m_mapArea.getBottom() + 2 ).withHeight( 14 ), juce::Justification::centred );
        g.drawText( "bright", m_mapArea.reduced( 4 ).withHeight( 14 ), juce::Justification::topLeft );
        g.drawText( "dark", m_mapArea.reduced( 4 ).withTop( m_mapArea.getBottom() - 18 ),
                    juce::Justification::bottomLeft );
    }

    // the cloud
    g.setColour( colour::Faint.withAlpha( 0.6f ) );
    g.drawRoundedRectangle( m_cloudArea.toFloat(), 4.0f, 1.0f );
    const float cx = static_cast<float>( m_cloudArea.getX() ), cy = static_cast<float>( m_cloudArea.getY() );
    const float cw = static_cast<float>( m_cloudArea.getWidth() ), ch = static_cast<float>( m_cloudArea.getHeight() );
    g.setColour( colour::Faint.withAlpha( 0.35f ) );
    for ( int octave = 1; octave <= 8; ++octave )
    {
        const float y = cy + ch - ( static_cast<float>( octave * 12 + 12 ) - LowNote ) / ( HighNote - LowNote ) * ch;
        if ( y > cy && y < cy + ch ) g.drawHorizontalLine( static_cast<int>( y ), cx + 2.0f, cx + cw - 2.0f );
    }
    for ( const auto &d : m_dots )
    {
        const double age = m_now - d.m_born;
        if ( age < 0.0 ) continue;
        const double end = d.m_length;
        float        a = age < end ? 1.0f : static_cast<float>( 1.0 - ( age - end ) / Afterglow );
        if ( a <= 0.0f ) continue;
        a *= 0.25f + 0.75f * std::min( 1.0f, std::sqrt( d.m_gain * 6.0f ) );
        const float depth = 1.0f - 0.55f * d.m_far;
        const float x = cx + ( 0.5f + 0.47f * d.m_pan ) * cw;
        const float y = cy + ch - ( std::clamp( d.m_pitch, LowNote, HighNote ) - LowNote ) / ( HighNote - LowNote ) * ch;
        const float size = ( 1.6f + 7.0f * std::sqrt( std::min( d.m_length, 2.0f ) ) ) * depth;
        const juce::Colour c = sourceColour( d.m_source );
        if ( d.m_voice == granular::DropStream || size > 4.0f )
        {
            g.setColour( c.withAlpha( 0.18f * a * depth ) );
            g.fillEllipse( x - size, y - size, 2.0f * size, 2.0f * size );
        }
        g.setColour( c.withAlpha( a * depth ) );
        const float core = std::max( 1.2f, size * 0.35f );
        g.fillEllipse( x - core * 0.5f, y - core * 0.5f, core, core );
    }
    g.setColour( colour::Dim );
    g.drawText( "left  <  place  >  right        (height: pitch, size: length, faint: far)",
                m_cloudArea.withTop( m_cloudArea.getBottom() + 2 ).withHeight( 14 ), juce::Justification::centred );

    g.setColour( colour::Ink.withAlpha( 0.8f ) );
    g.setFont( juce::FontOptions( 12.0f ) );
    g.drawText( m_line, m_cloudArea.reduced( 8, 6 ).withHeight( 16 ), juce::Justification::topLeft );
    g.setColour( colour::Dim );
    g.drawText( m_who, m_cloudArea.reduced( 8, 6 ).withTrimmedTop( 16 ).withHeight( 16 ), juce::Justification::topLeft );
    if ( m_warn.isNotEmpty() )
    {
        g.setColour( colour::Bad );
        g.drawText( m_warn, m_cloudArea.reduced( 8, 6 ).withTrimmedTop( 32 ).withTrimmedRight( 90 ).withHeight( 16 ),
                    juce::Justification::topLeft );
    }

    // the legend (plan E1): who plays, in the colours the grains wear
    const std::pair<const char *, int> keys[] = { { "conductor", granular::GRAIN_CONDUCTOR },
                                                  { "brain 2", granular::GRAIN_SECOND },
                                                  { "figures", granular::GRAIN_FIGURE },
                                                  { "played", granular::GRAIN_PLAYED },
                                                  { "ground, bed", granular::GRAIN_GROUND },
                                                  { "drops", granular::GRAIN_DROP } };
    g.setFont( juce::FontOptions( 11.0f ) );
    int ly = m_cloudArea.getY() + 8;
    for ( const auto &[name, source] : keys )
    {
        const int lx = m_cloudArea.getRight() - 92;
        g.setColour( sourceColour( source ) );
        g.fillEllipse( static_cast<float>( lx ), static_cast<float>( ly ) + 3.0f, 7.0f, 7.0f );
        g.setColour( colour::Dim );
        g.drawText( name, lx + 12, ly, 80, 13, juce::Justification::centredLeft );
        ly += 14;
    }
}
