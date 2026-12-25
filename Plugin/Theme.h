/**
 * @file Theme.h
 * @brief Zodiacal's look on the family's frame: the night before dawn, and the faint cone of light that dust
 *        scatters up from the horizon -- the zodiacal light the instrument is named after.
 * @author Rene Weller
 */
#pragma once

#include "Frame.h"

namespace zodiacalui
{

/** @brief The colours. */
namespace colour
{
inline const juce::Colour Bg{ 0xff070910u };          ///< the window: the sky before dawn
inline const juce::Colour Panel{ 0xd00c1019u };       ///< a page
inline const juce::Colour GroupColour{ 0xc0121826u }; ///< a group box
inline const juce::Colour Raised{ 0xff1a2132u };      ///< buttons, menus, knob bodies
inline const juce::Colour Edge{ 0xff2a3348u };        ///< hairlines
inline const juce::Colour Ink{ 0xffe8e4dau };         ///< text
inline const juce::Colour Dim{ 0xff9a9ba4u };         ///< names
inline const juce::Colour Faint{ 0xff3a4152u };       ///< tracks
inline const juce::Colour Accent{ 0xfff2c27au };      ///< the light: warm, low, golden
inline const juce::Colour Dust{ 0xffb9c6ffu };        ///< the drops: cold starlight
inline const juce::Colour Onset{ 0xffffe6b0u };       ///< a playhead
inline const juce::Colour Good{ 0xff8fd19eu };        ///< in range
inline const juce::Colour Bad{ 0xffe0705au };         ///< over
// who plays a grain (21.11.2026, plan E1; GrainView): the conductor in the light's gold (Accent)
inline const juce::Colour Second{ 0xffa98ff0u };      ///< the second conductor: violet, far behind
inline const juce::Colour Figure{ 0xfff59ac2u };      ///< the figures: rose (Empyrean's)
inline const juce::Colour Played{ 0xff8fd19eu };      ///< a key played by hand or by the host
inline const juce::Colour Ground{ 0xffb3875au };      ///< the ground and the bed: dark amber
}   // namespace colour

/**
 * @brief Draws the logo into a square: a cone of light leaning up from a horizon, made of grains.
 * @param[in,out] g  the graphics context
 * @param[in]     r  the square
 */
void drawLogo( juce::Graphics &g, juce::Rectangle<float> r );

/** @return the skin */
const frame::Skin &skin();

/** @brief The family's look in Zodiacal's colours, its menus on a full ground: nothing under them shines through. */
class Look final : public frame::LookAndFeel
{
public:
    /** @brief The look, drawing with skin(). */
    Look();
    /**
     * @brief The ground of a menu and its hairline.
     * @param[in,out] g       the graphics context
     * @param[in]     width   the menu's width
     * @param[in]     height  its height
     */
    void drawPopupMenuBackground( juce::Graphics &g, int width, int height ) override;
};

}   // namespace zodiacalui
