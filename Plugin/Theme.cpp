/**
 * @file Theme.cpp
 * @brief Zodiacal's look (Theme.h).
 * @author Rene Weller
 */
#include "Theme.h"

#include "ZodiacalData.h"

#include <cmath>

namespace zodiacalui
{

void drawLogo( juce::Graphics &g, juce::Rectangle<float> r )
{
    const float                  side = std::min( r.getWidth(), r.getHeight() );
    const juce::Rectangle<float> box = r.withSizeKeepingCentre( side, side );
    const float                  horizon = box.getY() + 0.88f * side;
    // the cone: grains thinning away from the horizon, leaning to the right as the ecliptic does at dusk
    juce::Random rng( 2026 );
    for ( int i = 0; i < 140; ++i )
    {
        const float h = std::pow( rng.nextFloat(), 1.6f );               // most of them low
        const float spread = ( 0.32f - 0.24f * h ) * ( rng.nextFloat() * 2.0f - 1.0f );
        const float x = box.getX() + ( 0.42f + 0.28f * h + spread ) * side;
        const float y = horizon - 0.8f * h * side;
        const float s = ( 0.035f - 0.02f * h ) * side * ( 0.6f + 0.8f * rng.nextFloat() );
        g.setColour( colour::Accent.interpolatedWith( colour::Dust, h ).withAlpha( 0.85f - 0.55f * h ) );
        g.fillEllipse( x - s * 0.5f, y - s * 0.5f, s, s );
    }
    g.setColour( colour::Accent.withAlpha( 0.7f ) );
    g.drawLine( box.getX() + 0.04f * side, horizon, box.getRight() - 0.04f * side, horizon, std::max( 1.0f, 0.03f * side ) );
}

const frame::Skin &skin()
{
    static const frame::Skin s = []
    {
        frame::Skin k;
        k.m_name = "Zodiacal";
        k.m_bg = colour::Bg;
        k.m_panel = colour::Panel;
        k.m_group = colour::GroupColour;
        k.m_raised = colour::Raised;
        k.m_edge = colour::Edge;
        k.m_ink = colour::Ink;
        k.m_dim = colour::Dim;
        k.m_faint = colour::Faint;
        k.m_accent = colour::Accent;
        k.m_onset = colour::Onset;
        k.m_good = colour::Good;
        k.m_bad = colour::Bad;
        k.m_families[static_cast<int>( frame::FamilyE::SOURCE )] = colour::Accent;
        k.m_families[static_cast<int>( frame::FamilyE::FILTER )] = juce::Colour( 0xffe8957a );
        k.m_families[static_cast<int>( frame::FamilyE::ENVELOPE )] = juce::Colour( 0xffc9a3e8 );
        k.m_families[static_cast<int>( frame::FamilyE::MOTION )] = juce::Colour( 0xff7fb8ff );
        k.m_families[static_cast<int>( frame::FamilyE::SPACE )] = colour::Dust;
        for ( int d = 0; d < 3; ++d ) k.m_decks[d] = colour::Accent;
        k.m_radius = 6.0f;
        k.m_tracking = 0.3f;
        k.m_typeface = "Segoe UI Light";
        k.m_titleBold = false;
        k.m_glow = true;
        k.m_backdropData = ZodiacalData::backdrop_jpg;
        k.m_backdropSize = ZodiacalData::backdrop_jpgSize;
        k.m_backdropTop = 0.85f;
        k.m_backdropPage = 0.4f;
        k.m_logo = []( juce::Graphics &g, juce::Rectangle<float> r ) { drawLogo( g, r ); };
        return k;
    }();
    return s;
}

Look::Look() : frame::LookAndFeel( zodiacalui::skin() )
{
    setColour( juce::PopupMenu::backgroundColourId, colour::GroupColour.withAlpha( 1.0f ) );
}

void Look::drawPopupMenuBackground( juce::Graphics &g, int width, int height )
{
    g.fillAll( findColour( juce::PopupMenu::backgroundColourId ) );
    g.setColour( colour::Edge );
    g.drawRect( 0, 0, width, height, 1 );
}

}   // namespace zodiacalui
