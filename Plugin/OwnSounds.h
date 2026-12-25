/**
 * @file OwnSounds.h
 * @brief The button in the map's corner for the player's own recordings (25.12.2026): a folder or files chosen from
 *        its menu, or dropped on the panel, play in the palette's place; it says which play and how far the reading is.
 * @author Rene Weller
 */
#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

/** @brief The button (see the file comment). */
class OwnSounds final : public juce::TextButton, private juce::Timer
{
public:
    /**
     * @brief Makes the button.
     * @param[in,out] proc  the processor (outlives it)
     */
    explicit OwnSounds( ZodiacalProcessor &proc );
    /** @brief Opens the menu. */
    void clicked() override;
    /**
     * @brief Whether files dragged over the panel are any of ours: a folder, or a sound file.
     * @param[in] files  their paths
     * @return true when one is
     */
    static bool takes( const juce::StringArray &files );
    /**
     * @brief Files dropped on the panel play.
     * @param[in] files  their paths
     */
    void drop( const juce::StringArray &files );

private:
    /** @brief The button's words, a few times a second. */
    void timerCallback() override;
    /**
     * @brief Asks for a folder or for files.
     * @param[in] folder  true a folder, false files
     */
    void choose( bool folder );

    ZodiacalProcessor                 &m_proc;      ///< the processor
    std::unique_ptr<juce::FileChooser> m_chooser;   ///< the chooser while it is open
};
