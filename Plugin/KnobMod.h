/**
 * @file KnobMod.h
 * @brief Modulation at the knob (04.12.2026, Empyrean's, plan G): what moves a knob is seen and changed where the knob
 *        is, not only on the Modulation page. Every matrix row on a knob draws an arc round it in its source's colour
 *        (the span it can move the knob over, and a dot where it moves it now); the knob's right-click menu lists those
 *        rows, each with its depth to drag and a button to remove it, and offers every source to modulate it with (a
 *        new row in the first free one); a source's chip dragged from the dock onto a knob makes such a row. The rows
 *        are the engine's matrix, as the Modulation page writes it: the page follows on its own.
 * @author Rene Weller
 */
#pragma once

#include "PluginProcessor.h"

#include "granular/Modulation.h"

namespace knobmod
{

/**
 * @brief A source's colour: by its kind, as the menus section them (LFOs and envelopes, macros and the hands, fields
 *        and chaos, the reservoir, the piece, what the instrument hears) -- the same everywhere.
 * @param[in] s  the source
 * @return the colour
 */
juce::Colour sourceColour( granular::ModSourceE s );

/**
 * @brief Whether a parameter can be a matrix row's target.
 * @param[in] id  the parameter (ParamIdE)
 * @return true then
 */
bool canTarget( int id );

/**
 * @brief A new row in the first free one: @p source on parameter @p id at @p depth -- or the row that already has that
 *        source on that parameter (without a via source).
 * @param[in,out] proc    the processor
 * @param[in]     source  where from
 * @param[in]     id      the parameter (ParamIdE)
 * @param[in]     depth   how far, of the knob's range (a fifth: heard, and easy to change)
 * @return the row, -1 when every row is taken or the parameter is no target
 */
int addRow( ZodiacalProcessor &proc, granular::ModSourceE source, int id, float depth = 0.2f );

/**
 * @brief What a source's chip carries while it is dragged onto a knob (DragAndDropContainer).
 * @param[in] s  the source
 * @return the drag's description
 */
juce::var dragOf( granular::ModSourceE s );

/**
 * @brief The source a drag carries.
 * @param[in] description  the drag's description
 * @return the source, OFF when it carries none
 */
granular::ModSourceE sourceOfDrag( const juce::var &description );

/**
 * @brief Adds the modulation items for parameter @p id to a knob's menu: the rows on it (depth, remove) and "Modulate
 *        with". Nothing for a parameter that cannot be a target.
 * @param[in,out] proc  the processor (its matrix holds the rows)
 * @param[in,out] m     the menu
 * @param[in]     id    the parameter (ParamIdE)
 */
void addMenuItems( ZodiacalProcessor &proc, juce::PopupMenu &m, int id );

/**
 * @brief Draws the rows on a knob as arcs outside its ring: per row the span it moves the knob over (both ways for a
 *        source that swings either way), faint, and a dot where it moves it now.
 * @param[in,out] g     where (the knob's parent's graphics)
 * @param[in,out] proc  the processor
 * @param[in,out] knob  the knob
 * @param[in]     id    its parameter (ParamIdE)
 * @return true when any row is on it (the parent repaints it while the sources move)
 */
bool paintArcs( juce::Graphics &g, ZodiacalProcessor &proc, juce::Slider &knob, int id );

}   // namespace knobmod
