/**
 * @file PluginProcessor.cpp
 * @brief The plugin (PluginProcessor.h).
 * @author Rene Weller
 */
#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "granular/Presets.h"

using granular::ParamDesc;
using granular::ParamIdE;
using granular::ParamKindE;

juce::String ZodiacalProcessor::paramId( ParamIdE id )
{
    return granular::paramDesc( id ).m_key;
}

juce::AudioProcessorValueTreeState::ParameterLayout ZodiacalProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for ( int i = 0; i < granular::NumParams; ++i )
    {
        const ParamDesc       &d = granular::paramDesc( static_cast<ParamIdE>( i ) );
        const juce::ParameterID id( d.m_key, 1 );
        if ( d.m_kind == ParamKindE::TOGGLE )
            l.add( std::make_unique<juce::AudioParameterBool>( id, d.m_name, d.m_def >= 0.5f ) );
        else if ( d.m_kind == ParamKindE::CHOICE )
        {
            juce::StringArray names;
            for ( int k = 0; k < d.m_numChoices; ++k ) names.add( d.m_choices[k] );
            l.add( std::make_unique<juce::AudioParameterChoice>( id, d.m_name, names, static_cast<int>( d.m_def ) ) );
        }
        else
        {
            juce::NormalisableRange<float> range( d.m_min, d.m_max, d.m_integer ? 1.0f : 0.0f, d.m_skew );
            l.add( std::make_unique<juce::AudioParameterFloat>(
                id, d.m_name, range, d.m_def,
                juce::AudioParameterFloatAttributes().withLabel( d.m_unit ).withStringFromValueFunction(
                    [&d]( float v, int )
                    {
                        if ( d.m_integer ) return juce::String( static_cast<int>( std::lround( v ) ) );
                        const float a = std::fabs( v );
                        return juce::String( v, a >= 1000.0f ? 0 : a >= 100.0f ? 1 : a >= 10.0f ? 1 : 2 );
                    } ) ) );
        }
    }
    return l;
}

ZodiacalProcessor::ZodiacalProcessor()
    : AudioProcessor( BusesProperties().withOutput( "Output", juce::AudioChannelSet::stereo(), true ) ),
      m_state( *this, nullptr, "Zodiacal", layout() )
{
    for ( int i = 0; i < granular::NumParams; ++i )
        m_raw[static_cast<size_t>( i )] = m_state.getRawParameterValue( granular::paramDesc( static_cast<ParamIdE>( i ) ).m_key );
    setCurrentProgram( 0 );
}

ZodiacalProcessor::~ZodiacalProcessor() = default;

void ZodiacalProcessor::prepareToPlay( double sampleRate, int samplesPerBlock )
{
    granular::EngineConfig c;
    c.m_sampleRate = sampleRate;
    c.m_maxHostBlock = std::max( samplesPerBlock, 256 );
    // the REALTIME GPU class is the whole process's: the standalone takes it, a plugin leaves its host alone
    c.m_realtimeGpuClass = wrapperType == wrapperType_Standalone;
    for ( int i = 0; i < granular::NumParams; ++i )
        m_engine.setParam( static_cast<ParamIdE>( i ), m_raw[static_cast<size_t>( i )]->load() );
    m_engine.setRealtime( !isNonRealtime() );
    std::string error;
    m_engine.prepare( c, &error );
    {
        const std::lock_guard<std::mutex> lock( m_errorLock );
        m_error = m_engine.prepared() ? std::string() : error;
    }
    setLatencySamples( m_engine.latencySamples() );
}

void ZodiacalProcessor::releaseResources()
{
    m_engine.release();
}

bool ZodiacalProcessor::isBusesLayoutSupported( const BusesLayout &layouts ) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() &&
           layouts.getMainInputChannelSet().isDisabled();
}

void ZodiacalProcessor::processBlock( juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi )
{
    juce::ScopedNoDenormals nd;
    if ( m_engine.realtime() == isNonRealtime() )
    {   // the host switched between live and a bounce: the engine follows at once (it renders the same blocks)
        m_engine.setRealtime( !isNonRealtime() );
        setLatencySamples( m_engine.latencySamples() );
    }
    for ( int i = 0; i < granular::NumParams; ++i )
        m_engine.setParam( static_cast<ParamIdE>( i ), m_raw[static_cast<size_t>( i )]->load( std::memory_order_relaxed ) );
    m_keys.processNextMidiBuffer( midi, 0, buffer.getNumSamples(), true );
    for ( const auto meta : midi )
    {
        const auto m = meta.getMessage();
        if ( m.isNoteOn() )
            m_engine.noteOn( m.getNoteNumber(), m.getFloatVelocity(), meta.samplePosition );
        else if ( m.isNoteOff() )
            m_engine.noteOff( m.getNoteNumber(), meta.samplePosition );
        else if ( m.isAllNotesOff() )
            m_engine.allNotesOff();
        else if ( m.isAllSoundOff() )
            m_engine.panic();
        else if ( m.isController() && m.getControllerNumber() == 1 )
            m_engine.setWheel( m.getControllerValue() / 127.0f );
        else if ( m.isChannelPressure() )
            m_engine.setPressure( m.getChannelPressureValue() / 127.0f );
        else if ( m.isAftertouch() )
            m_engine.setPressure( m.getAfterTouchValue() / 127.0f );
    }
    midi.clear();
    const int n = buffer.getNumSamples();
    if ( buffer.getNumChannels() >= 2 )
        m_engine.process( buffer.getWritePointer( 0 ), buffer.getWritePointer( 1 ), n );
    else
        buffer.clear();
    // the shot mode (ZODIACAL_SHOT, PluginEditor.cpp) renders and draws, but stays silent
    static const bool shot = juce::SystemStats::getEnvironmentVariable( "ZODIACAL_SHOT", {} ).isNotEmpty();
    if ( shot ) buffer.clear();
}

juce::AudioProcessorEditor *ZodiacalProcessor::createEditor()
{
    return new ZodiacalEditor( *this );
}

int ZodiacalProcessor::getNumPrograms()
{
    return std::max( 1, granular::numPresets() );
}

void ZodiacalProcessor::setCurrentProgram( int index )
{
    if ( index < 0 || index >= granular::numPresets() ) return;
    m_program = index;
    granular::ParamValues v;
    granular::presetValues( index, v );
    for ( int i = 0; i < granular::NumParams; ++i )
    {
        auto *p = m_state.getParameter( granular::paramDesc( static_cast<ParamIdE>( i ) ).m_key );
        if ( p != nullptr ) p->setValueNotifyingHost( p->convertTo0to1( v.m_v[i] ) );
    }
    setModText( granular::factoryPreset( index ).m_mod );
    m_engine.requestFill();
}

const juce::String ZodiacalProcessor::getProgramName( int index )
{
    return index >= 0 && index < granular::numPresets() ? juce::String( granular::factoryPreset( index ).m_name ) : "";
}

void ZodiacalProcessor::getStateInformation( juce::MemoryBlock &dest )
{
    auto tree = m_state.copyState();
    tree.setProperty( "program", m_program, nullptr );
    tree.setProperty( "mod", modText(), nullptr );
    if ( auto xml = tree.createXml() ) copyXmlToBinary( *xml, dest );
}

void ZodiacalProcessor::setStateInformation( const void *data, int size )
{
    if ( auto xml = getXmlFromBinary( data, size ) )
        if ( xml->hasTagName( m_state.state.getType() ) )
        {
            auto tree = juce::ValueTree::fromXml( *xml );
            m_program = std::clamp( static_cast<int>( tree.getProperty( "program", 0 ) ), 0, getNumPrograms() - 1 );
            m_state.replaceState( tree );
            setModText( tree.getProperty( "mod", juce::String() ).toString() );
        }
}

void ZodiacalProcessor::setModText( const juce::String &text )
{
    m_engine.setModText( text.toStdString() );
}

std::string ZodiacalProcessor::engineError() const
{
    const std::lock_guard<std::mutex> lock( m_errorLock );
    return m_error;
}

/**
 * @brief JUCE's factory.
 * @return a new processor
 */
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new ZodiacalProcessor();
}
