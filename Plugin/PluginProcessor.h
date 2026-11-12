/**
 * @file PluginProcessor.h
 * @brief The plugin: the engine behind the host's parameters, the factory bank as the host's programs, MIDI in, and
 *        the state (every parameter and the program chosen).
 * @author Rene Weller
 */
#pragma once

#include "granular/Engine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <mutex>
#include <string>

/** @brief The processor. */
class ZodiacalProcessor final : public juce::AudioProcessor
{
public:
    ZodiacalProcessor();
    ~ZodiacalProcessor() override;

    /**
     * @brief Opens the engine at the host's rate (real time unless the host renders offline).
     * @param[in] sampleRate       the rate
     * @param[in] samplesPerBlock  the largest block
     */
    void prepareToPlay( double sampleRate, int samplesPerBlock ) override;
    /** @brief Closes the engine. */
    void releaseResources() override;
    /**
     * @brief Stereo out, no input.
     * @param[in] layouts  the layout asked for
     * @return true for stereo out and no input
     */
    bool isBusesLayoutSupported( const BusesLayout &layouts ) const override;
    /**
     * @brief Passes the parameters and the notes to the engine and takes its samples.
     * @param[in,out] buffer  the output
     * @param[in,out] midi    the notes
     */
    void processBlock( juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi ) override;
    using juce::AudioProcessor::processBlock;

    /** @return the editor */
    juce::AudioProcessorEditor *createEditor() override;
    /** @return true */
    bool hasEditor() const override { return true; }
    /** @return the name */
    const juce::String getName() const override { return "Zodiacal"; }
    /** @return true: notes in */
    bool acceptsMidi() const override { return true; }
    /** @return false */
    bool producesMidi() const override { return false; }
    /** @return false */
    bool isMidiEffect() const override { return false; }
    /** @return the hall's tail */
    double getTailLengthSeconds() const override { return 30.0; }
    /** @return the factory presets */
    int getNumPrograms() override;
    /** @return the program chosen */
    int getCurrentProgram() override { return m_program; }
    /**
     * @brief Chooses a factory preset.
     * @param[in] index  the preset
     */
    void setCurrentProgram( int index ) override;
    /**
     * @brief A preset's name.
     * @param[in] index  the preset
     * @return its name
     */
    const juce::String getProgramName( int index ) override;
    /**
     * @brief Renaming is not supported.
     * @param[in] index  ignored
     * @param[in] name   ignored
     */
    void changeProgramName( int index, const juce::String &name ) override
    {
        juce::ignoreUnused( index, name );
    }
    /**
     * @brief Writes every parameter and the program.
     * @param[out] dest  receives the state
     */
    void getStateInformation( juce::MemoryBlock &dest ) override;
    /**
     * @brief Reads them back.
     * @param[in] data  the state
     * @param[in] size  its size
     */
    void setStateInformation( const void *data, int size ) override;

    /** @return the engine (the editor's pictures read it) */
    granular::Engine &engine() { return m_engine; }
    /** @return the host's parameters */
    juce::AudioProcessorValueTreeState &state() { return m_state; }
    /**
     * @brief A parameter's id as the host knows it.
     * @param[in] id  the parameter
     * @return its key
     */
    static juce::String paramId( granular::ParamIdE id );
    /** @return why the engine did not open, empty when it did */
    std::string engineError() const;
    /**
     * @brief Sets the modulation matrix (the editor's Matrix page, a preset).
     * @param[in] text  the rows as text
     */
    void setModText( const juce::String &text );
    /** @return the matrix as text */
    juce::String modText() const { return m_engine.modText(); }
    /** @return the panel's keyboard (its notes join the host's) */
    juce::MidiKeyboardState &keys() { return m_keys; }

private:
    /** @return the host's parameters, from the table */
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();

    juce::AudioProcessorValueTreeState                       m_state;    ///< the host's parameters
    granular::Engine                                         m_engine;   ///< the instrument
    std::array<std::atomic<float> *, granular::NumParams>   m_raw{};    ///< the parameters' plain values
    int                                                      m_program = 0;   ///< the preset chosen
    mutable std::mutex                                       m_errorLock;     ///< guards m_error
    std::string                                              m_error;         ///< why the engine did not open
    juce::MidiKeyboardState                                  m_keys;          ///< the panel's keyboard

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR( ZodiacalProcessor )
};
