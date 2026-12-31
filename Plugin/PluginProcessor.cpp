/**
 * @file PluginProcessor.cpp
 * @brief The plugin (PluginProcessor.h).
 * @author Rene Weller
 */
#include "PluginProcessor.h"

#include "AudioStart.h"
#include "Frame.h"
#include "PluginEditor.h"
#include "granular/Cast.h"
#include "granular/Presets.h"

#if JucePlugin_Build_Standalone
    #include <juce_audio_utils/juce_audio_utils.h>

    #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>   // needs the one before
#endif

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
        const juce::String      name( granular::hostName( static_cast<ParamIdE>( i ) ) );   // unique (as in Noctuary 09b1afd)
        if ( d.m_kind == ParamKindE::TOGGLE )
            l.add( std::make_unique<juce::AudioParameterBool>( id, name, d.m_def >= 0.5f ) );
        else if ( d.m_kind == ParamKindE::CHOICE )
        {
            juce::StringArray names;
            for ( int k = 0; k < d.m_numChoices; ++k ) names.add( d.m_choices[k] );
            l.add( std::make_unique<juce::AudioParameterChoice>( id, name, names, static_cast<int>( d.m_def ) ) );
        }
        else
        {
            juce::NormalisableRange<float> range( d.m_min, d.m_max, d.m_integer ? 1.0f : 0.0f, d.m_skew );
            l.add( std::make_unique<juce::AudioParameterFloat>(
                id, name, range, d.m_def,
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
    openDesk();
    setCurrentProgram( 0 );
    setNeverAgain( frame::PresetBrowser::neverAgain( App, BankKey ) );
    m_jam.setRole( frame::Settings::of( App ).jamRole() );   // the family jam (Jam.h): Off by default
    m_jam.setHear( frame::Settings::of( App ).jamHear() );   // "Hear leader" (plan E3): on by default
    for ( auto *p : getParameters() ) p->addListener( this );   // undo: the panel's gestures (parameterGestureChanged)
    forgetSteps();                                              // the first preset is where it begins
    // 48 kHz and ASIO, as long as nobody has chosen (30.12.2026). JUCE saves the session and the window's place on closing:
    // a test's or a picture's run gets a copy of the settings, and that without the player's last session
    frame::audioStart( testRun() );
#if JucePlugin_Build_Standalone
    if ( auto *holder = juce::StandalonePluginHolder::getInstance();
         testRun() && holder != nullptr && holder->settings != nullptr )
        holder->settings->removeValue( "filterState" );
#endif
    if ( wrapperType == wrapperType_Standalone && ( !testRun() || failCardAt() > 0.0 ) )
    {   // the process before this one lost its card and left a note: wait until it is gone, before the card is opened
        auto back = std::make_unique<frame::Relaunch>();
        if ( frame::Relaunch::take( App, *back ) ) m_back = std::move( back );
        m_cameBack = m_back != nullptr;
    }
    startTimerHz( 10 );
    m_cues = std::make_unique<frame::ScoreCues>( frame::ScoreCues::Host{
        App, "/phos", [this]( frame::ScoreCues::Now &now ) { fillScore( now ); },
        [this]( bool on ) { m_engine.setScoreMeters( on ); } } );
}

void ZodiacalProcessor::openDesk()
{
    frame::NightDesk::Host h;
    h.m_app = App;
    h.m_standalone = wrapperType == wrapperType_Standalone;
    h.m_playing = [this] { return m_userPreset.isNotEmpty() ? m_userPreset : getProgramName( m_program ); };
    h.m_journeyRuns = [this] { return m_journey.running(); };
    h.m_nightLeft = [this] { return nightLeft(); };
    h.m_journeyRound = [this] { return m_journey.player().journey().m_cyclic; };
    h.m_roundChanged = [this] { m_journey.setCyclic( m_desk->goesRound( false ) ); };
    h.m_sleep = [this]
    {   // silent already: the journey, the walk and the conductor stop, what still sounds is let go; Play wakes it
        stopJourney();
        stopRoute();
        if ( auto *p = m_state.getParameter( paramId( ParamIdE::AUTO ) ) ) p->setValueNotifyingHost( 0.0f );
        m_engine.panic();
    };
    h.m_play = [this]( const juce::String &name )
    {
        juce::String why;
        for ( const UserPreset &u : m_userPresets )
            if ( u.m_name == name )
            {
                loadUserPreset( u.m_file, why );
                return;
            }
        for ( int i = 0; i < granular::numPresets(); ++i )
            if ( name == granular::factoryPreset( i ).m_name )
            {
                setCurrentProgram( i );
                return;
            }
    };
    h.m_verdict = []( const juce::String &name ) { return frame::PresetBrowser::verdict( App, BankKey, name ); };
    h.m_rate = [this]( const juce::String &name, int verdict )
    {
        frame::PresetBrowser::setVerdict( App, BankKey, name, verdict );
        setNeverAgain( frame::PresetBrowser::neverAgain( App, BankKey ) );
    };
    m_desk = std::make_unique<frame::NightDesk>( std::move( h ), !testRun() );   // the player's lists stay as they are
}

bool ZodiacalProcessor::testRun()
{
    static const bool test = juce::SystemStats::getEnvironmentVariable( "ZODIACAL_SHOT", {} ).isNotEmpty() ||
                             juce::SystemStats::getEnvironmentVariable( "GRANULAR_MUTE", {} ).isNotEmpty();
    return test;
}

double ZodiacalProcessor::failCardAt()
{
    return juce::SystemStats::getEnvironmentVariable( "GRANULAR_FAIL_CARD", {} ).getDoubleValue();
}

void ZodiacalProcessor::logTick()
{
    static const juce::String to = juce::SystemStats::getEnvironmentVariable( "GRANULAR_LOG", {} );
    if ( to.isEmpty() ) return;
    m_logPeak = std::max( { m_logPeak, m_peak[0].load(), m_peak[1].load() } );   // (the panel's meter takes them away)
    if ( ++m_logTicks < 10 ) return;
    const granular::CorpusStatus s = m_engine.corpusStatus();
    const std::string            gone = m_engine.cardError();
    juce::File( to ).appendText( juce::Time::getCurrentTime().formatted( "%H:%M:%S" ) + ( m_cameBack ? " back" : " first" ) +
                                 ", " + ( m_userPreset.isNotEmpty() ? m_userPreset : getProgramName( m_program ) ) +
                                 ( m_journey.running() ? ", step " + juce::String( m_journey.player().step() ) : "" ) +
                                 ", palette " + juce::String( s.m_palette ) + ", meter " + juce::String( m_logPeak, 6 ) +
                                 ", card: " + juce::String( gone.empty() ? "fine" : gone ) + " " + relaunchText() + "\n" );
    m_logTicks = 0;
    m_logPeak = 0.0f;
}

double ZodiacalProcessor::nightLeft() const
{
    const granular::JourneyPlayer &p = m_journey.player();
    const granular::Journey       &j = p.journey();
    if ( !p.running() ) return -1.0;
    double left = std::max( 0.0, p.remaining() );
    for ( size_t k = static_cast<size_t>( p.step() + 1 ); k < j.m_steps.size(); ++k )
        left += 0.5 * ( j.m_steps[k].m_dwellLo + j.m_steps[k].m_dwellHi );
    return left;
}

void ZodiacalProcessor::relaunchTick()
{
    if ( m_back != nullptr )
    {   // the first tick: the standalone has given back its own state by now, what the other process left comes over it
        const std::unique_ptr<frame::Relaunch> back = std::move( m_back );
        if ( back->m_state.getSize() > 0 )
            setStateInformation( back->m_state.getData(), static_cast<int>( back->m_state.getSize() ) );
        m_desk->takeUp( back->m_desk );
        granular::Journey j;
        if ( back->m_journey.isNotEmpty() && j.parse( back->m_journey.toRawUTF8() ) && !j.m_steps.empty() )
            playJourney( j, static_cast<std::uint64_t>( juce::Time::currentTimeMillis() ) | 1ull,
                         std::clamp( back->m_step, 0, static_cast<int>( j.m_steps.size() ) - 1 ) );
        return;
    }
    if ( m_leaving || ( testRun() && failCardAt() <= 0.0 ) || wrapperType != wrapperType_Standalone || m_cardLostAt < 0.0 ||
         m_engine.cardError().empty() )
        return;
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if ( m_cardLostAt == 0.0 )
        m_cardLostAt = frame::Settings::of( App ).value( "relaunch", "1" ).getIntValue() != 0 && frame::Relaunch::allowed( App )
                           ? now
                           : -1.0;   // the player does not want it, or it has been tried too often: the message stays
    if ( m_cardLostAt < 0.0 || now - m_cardLostAt < 6.0 ) return;   // the sound has ended, the line can be read
    frame::Relaunch what;
    getStateInformation( what.m_state );
    if ( m_journey.running() )
    {
        what.m_journey = juce::String::fromUTF8( m_journey.player().journey().text().c_str() );
        what.m_step = std::max( 0, m_journey.player().step() );
    }
    what.m_desk = m_desk->carry();
    m_leaving = frame::Relaunch::go( App, what );
    if ( !m_leaving ) m_cardLostAt = -1.0;
}

juce::String ZodiacalProcessor::relaunchText() const
{
    return m_leaving || m_cardLostAt > 0.0 ? juce::String( App ) + " starts itself again and plays on." : juce::String();
}

void ZodiacalProcessor::setJamRole( frame::Settings::JamRoleE r )
{
    frame::Settings::of( App ).setJamRole( r );
    m_jam.setRole( r );
}

void ZodiacalProcessor::setJamHear( bool on )
{
    frame::Settings::of( App ).setJamHear( on );
    m_jam.setHear( on );
}

void ZodiacalProcessor::setNeverAgain( const juce::StringArray &names )
{
    std::vector<std::string> marked;
    for ( const juce::String &n : names ) marked.push_back( n.toStdString() );
    m_journey.setNeverAgain( std::move( marked ) );
}

int ZodiacalProcessor::stepPreset( int dir )
{
    const int n = granular::numPresets(), from = getCurrentProgram();
    if ( n <= 0 ) return 0;
    for ( int k = 1; k <= n; ++k )
    {
        const int i = ( ( from + dir * k ) % n + n ) % n;
        if ( !m_journey.neverAgain( i ) ) return i;
    }
    return ( ( from + dir ) % n + n ) % n;   // every one marked: the next in the bank, as before
}

void ZodiacalProcessor::fillScore( frame::ScoreCues::Now &now )
{
    now.m_root = ( ( m_engine.conductorRoot() % 12 ) + 12 ) % 12;
    const int scale = juce::roundToInt( m_raw[static_cast<size_t>( ParamIdE::SCALE )]->load() );
    now.m_tuning = granular::ScaleNames[std::clamp( scale, 0, granular::NumScaleChoices - 1 )];
    now.m_scene = m_userPreset.isNotEmpty() ? m_userPreset : getProgramName( m_program );
    now.m_count = m_engine.scoreNotes( now.m_notes, granular::ScoreHeardMost );
    m_engine.scoreLayers( now.m_layers );
}

ZodiacalProcessor::~ZodiacalProcessor()
{
    m_cues.reset();   // first: it asks the engine
    stopTimer();
    for ( auto *p : getParameters() ) p->removeListener( this );
}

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
    if ( const double at = failCardAt(); at > 0.0 && !m_cameBack && m_engine.prepared() ) m_engine.failCardAfter( at );
    m_desk->prepare( sampleRate );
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
    // the layers' mixer (18.12.2026): Mute and Solo into the engine, not a parameter (setLayerMute)
    m_engine.setLayerMix( m_layerMute.load( std::memory_order_relaxed ), m_layerSolo.load( std::memory_order_relaxed ) );
    if ( auto *head = getPlayHead() )   // the host's clock, for Clock Source Host (plan I phase 3)
        if ( const auto pos = head->getPosition() )
            m_engine.setHostClock( pos->getBpm().orFallback( 0.0 ), pos->getPpqPosition().orFallback( -1.0 ),
                                   pos->getIsPlaying() );
    m_keys.processNextMidiBuffer( midi, 0, buffer.getNumSamples(), true );
    for ( const auto meta : midi )
    {
        const auto m = meta.getMessage();
        if ( m.isNoteOn() )
            m_engine.noteOn( m.getNoteNumber(), m.getFloatVelocity(), meta.samplePosition, m.getChannel() );
        else if ( m.isNoteOff() )
            m_engine.noteOff( m.getNoteNumber(), meta.samplePosition, m.getChannel() );
        else if ( m.isAllNotesOff() )
            m_engine.allNotesOff();
        else if ( m.isAllSoundOff() )
            m_engine.panic();
        else if ( m.isController() && m.getControllerNumber() == 1 )
            m_engine.setWheel( m.getControllerValue() / 127.0f );
        else if ( m.isPitchWheel() )   // plan I phase 5: the hands on the played notes (MPE: per channel)
            m_engine.expression( m.getChannel(), 0, ( m.getPitchWheelValue() - 8192 ) / 8192.0f, meta.samplePosition );
        else if ( m.isController() && m.getControllerNumber() == 74 )
            m_engine.expression( m.getChannel(), 2, m.getControllerValue() / 127.0f, meta.samplePosition );
        else if ( m.isChannelPressure() )
        {
            m_engine.setPressure( m.getChannelPressureValue() / 127.0f );
            m_engine.expression( m.getChannel(), 1, m.getChannelPressureValue() / 127.0f, meta.samplePosition );
        }
        else if ( m.isAftertouch() )
        {
            m_engine.setPressure( m.getAfterTouchValue() / 127.0f );
            m_engine.expression( m.getChannel(), 1, m.getAfterTouchValue() / 127.0f, meta.samplePosition );
        }
    }
    midi.clear();
    // The family jam (21.11.2026, as Empyrean): following, the leader's root and, with "Hear leader", its notes;
    // leading, this conductor's root, scale and the notes both conductors sound. Off: nothing changes.
    if ( m_jam.role() == frame::Settings::JamRoleE::FOLLOW )
    {
        const frame::JamState js = m_jam.stateAt( -1.0 );
        m_engine.setJamRoot( js.m_root );
        double    heard[frame::JamNotes::MaxNotes];
        const int got = m_jam.leaderNotes( heard );
        m_engine.setJamHeard( heard, got );
        m_engine.setJamLead( false );
    }
    else
    {
        m_engine.setJamRoot( -1 );
        m_engine.setJamHeard( nullptr, 0 );
        m_engine.setJamLead( m_jam.role() == frame::Settings::JamRoleE::LEAD );
        if ( m_jam.role() == frame::Settings::JamRoleE::LEAD )
        {
            float     notes[frame::JamNotes::MaxNotes];
            const int got = m_engine.jamNotes( notes, frame::JamNotes::MaxNotes );
            m_jam.postNotes( notes, got );
            const int root = ( ( m_engine.conductorRoot() % 12 ) + 12 ) % 12;
            const int scale = std::clamp( static_cast<int>( std::lround( m_raw[static_cast<size_t>( ParamIdE::SCALE )]->load() ) ),
                                          0, granular::NumScaleChoices - 1 );
            if ( root != m_jamPostedRoot || scale != m_jamPostedScale )
            {
                m_jam.postKey( root, granular::ScaleNames[scale] );
                m_jamPostedRoot = root;
                m_jamPostedScale = scale;
            }
        }
    }
    const int n = buffer.getNumSamples();
    if ( buffer.getNumChannels() >= 2 )
    {
        m_engine.setStay( m_journeyStay.load( std::memory_order_relaxed ) );
        m_engine.process( buffer.getWritePointer( 0 ), buffer.getWritePointer( 1 ), n );
        m_cues->alive();   // a visualiser is told what sounds only while something does
        // last of all: the tape, quiet listening, the night's curve, the sleep timer
        m_desk->process( buffer.getWritePointer( 0 ), buffer.getWritePointer( 1 ), n );
    }
    else
        buffer.clear();
    for ( int ch = 0; ch < std::min( 2, buffer.getNumChannels() ); ++ch )
    {   // the mixer's meter: the larger kept until the panel reads it
        std::atomic<float> &kept = m_peak[static_cast<size_t>( ch )];
        const float         peak = buffer.getMagnitude( ch, 0, n );
        if ( peak > kept.load( std::memory_order_relaxed ) ) kept.store( peak, std::memory_order_relaxed );
    }
    // the shot mode (ZODIACAL_SHOT, PluginEditor.cpp) renders and draws, but stays silent; so does GRANULAR_MUTE=1 (a
    // test's start of the standalone, as AMBIENT_MUTE is Noctuary's; 25.12.2026)
    static const bool silent = juce::SystemStats::getEnvironmentVariable( "ZODIACAL_SHOT", {} ).isNotEmpty() ||
                               juce::SystemStats::getEnvironmentVariable( "GRANULAR_MUTE", {} ) == "1";
    if ( silent ) buffer.clear();
}

juce::AudioProcessorEditor *ZodiacalProcessor::createEditor()
{
    return new ZodiacalEditor( *this );
}

int ZodiacalProcessor::getNumPrograms()
{
    return std::max( 1, granular::numPresets() );
}

void ZodiacalProcessor::setLayerMute( int layer, bool on )
{
    if ( layer < 0 || layer >= granular::NumLayers ) return;
    const unsigned bit = 1u << layer;
    if ( on )
        m_layerMute.fetch_or( bit, std::memory_order_relaxed );
    else
        m_layerMute.fetch_and( ~bit, std::memory_order_relaxed );
}

void ZodiacalProcessor::setLayerSolo( int layer, bool on )
{
    if ( layer < 0 || layer >= granular::NumLayers ) return;
    const unsigned bit = 1u << layer;
    if ( on )
        m_layerSolo.fetch_or( bit, std::memory_order_relaxed );
    else
        m_layerSolo.fetch_and( ~bit, std::memory_order_relaxed );
}

juce::File ZodiacalProcessor::presetFolder()
{
    return juce::File::getSpecialLocation( juce::File::userDocumentsDirectory )
        .getChildFile( "Zodiacal" )
        .getChildFile( "Presets" );
}

bool ZodiacalProcessor::refreshUserPresets()
{
    std::vector<UserPreset> found;
    for ( const juce::File &f :
          presetFolder().findChildFiles( juce::File::findFiles, true, juce::String( "*" ) + PresetExtension ) )
        found.push_back( { f.getFileNameWithoutExtension(), f } );
    std::sort( found.begin(), found.end(),
               []( const UserPreset &a, const UserPreset &b ) { return a.m_name.compareNatural( b.m_name ) < 0; } );
    bool same = found.size() == m_userPresets.size();
    for ( size_t i = 0; same && i < found.size(); ++i )
        same = found[i].m_file == m_userPresets[i].m_file;
    m_userPresets = std::move( found );
    return !same;
}

bool ZodiacalProcessor::saveUserPreset( const juce::File &file, juce::String &why )
{
    if ( file == juce::File() || file.getFileNameWithoutExtension().trim().isEmpty() )
    {
        why = "a preset needs a name";
        return false;
    }
    const juce::File to = file.hasFileExtension( PresetExtension ) ? file : file.withFileExtension( PresetExtension );
    // the state's XML (every parameter under its key), with the matrix and the name, as a project keeps the sound --
    // its parameters only: the project's own marks (the program, the map, the morph's slots) stay out
    const juce::ValueTree state = m_state.copyState();
    juce::ValueTree       tree( state.getType() );
    for ( const juce::ValueTree &child : state ) tree.appendChild( child.createCopy(), nullptr );
    tree.setProperty( "mod", modText(), nullptr );
    if ( const juce::StringArray mine = recordings(); !mine.isEmpty() )
        tree.setProperty( "recordings", mine.joinIntoString( "|" ), nullptr );
    tree.setProperty( "preset", to.getFileNameWithoutExtension(), nullptr );
    const std::unique_ptr<juce::XmlElement> xml = tree.createXml();
    to.getParentDirectory().createDirectory();
    if ( xml == nullptr || !xml->writeTo( to ) )
    {
        why = "it could not be written into " + to.getParentDirectory().getFullPathName();
        return false;
    }
    refreshUserPresets();
    m_userPreset = to.getFileNameWithoutExtension();
    m_userFile = to;
    return true;
}

bool ZodiacalProcessor::loadUserPreset( const juce::File &file, juce::String &why )
{
    const std::unique_ptr<juce::XmlElement> xml = juce::XmlDocument::parse( file );
    if ( xml == nullptr || !xml->hasTagName( m_state.state.getType() ) )
    {
        why = file.getFileName() + " is not a Zodiacal preset";
        return false;
    }
    const juce::ValueTree tree = juce::ValueTree::fromXml( *xml );
    beginStep( "your preset " + file.getFileNameWithoutExtension() );
    morphOff();
    for ( int i = 0; i < granular::NumParams; ++i )
    {
        const auto  id = static_cast<ParamIdE>( i );
        const auto &d = granular::paramDesc( id );
        auto       *p = m_state.getParameter( d.m_key );
        if ( p == nullptr || granular::keptByPresets( id ) ) continue;   // the listener's own knobs stay
        const juce::ValueTree v = tree.getChildWithProperty( "id", juce::String( d.m_key ) );
        // one the file does not name (younger than it) at its default, as a factory preset leaves it
        const float value = v.isValid() ? static_cast<float>( v.getProperty( "value", d.m_def ) ) : d.m_def;
        p->setValueNotifyingHost( p->convertTo0to1( value ) );
    }
    setModText( tree.getProperty( "mod", juce::String() ).toString() );
    if ( tree.hasProperty( "recordings" ) )
        setRecordings( juce::StringArray::fromTokens( tree.getProperty( "recordings" ).toString(), "|", "" ) );
    else
        leaveRecordings();
    updateCast( -1, false );   // a player's own preset has no neighbours on the map: no guests (as in Empyrean)
    m_engine.requestFill();
    m_userPreset = file.getFileNameWithoutExtension();
    m_userFile = file;
    endStep();
    return true;
}

void ZodiacalProcessor::setCurrentProgram( int index )
{
    if ( index < 0 || index >= granular::numPresets() ) return;
    beginStep( "preset " + getProgramName( index ) );
    morphOff();
    m_program = index;
    m_userPreset.clear();   // a factory preset plays now
    m_userFile = juce::File();
    granular::ParamValues v;
    granular::presetValues( index, v );
    for ( int i = 0; i < granular::NumParams; ++i )
    {
        auto *p = m_state.getParameter( granular::paramDesc( static_cast<ParamIdE>( i ) ).m_key );
        if ( p != nullptr && !granular::keptByPresets( static_cast<ParamIdE>( i ) ) )
            p->setValueNotifyingHost( p->convertTo0to1( v.m_v[i] ) );
    }
    setModText( granular::factoryPreset( index ).m_mod );
    leaveRecordings();
    updateCast( index, false );
    m_engine.requestFill();
    endStep();
}

const juce::String ZodiacalProcessor::getProgramName( int index )
{
    return index >= 0 && index < granular::numPresets() ? juce::String( granular::factoryPreset( index ).m_name ) : "";
}

void ZodiacalProcessor::getStateInformation( juce::MemoryBlock &dest )
{
    auto tree = m_state.copyState();
    tree.setProperty( "program", m_program, nullptr );
    if ( m_userPreset.isNotEmpty() )   // the player's preset playing, for its name in the header
    {
        tree.setProperty( "userPreset", m_userPreset, nullptr );
        tree.setProperty( "userFile", m_userFile.getFullPathName(), nullptr );
    }
    else
    {   // (a state read back keeps its properties in the tree)
        tree.removeProperty( "userPreset", nullptr );
        tree.removeProperty( "userFile", nullptr );
    }
    tree.setProperty( "mod", modText(), nullptr );
    tree.setProperty( "recordings", recordings().joinIntoString( "|" ), nullptr );   // "|" is in no file's name
    tree.setProperty( "keepRecordings", keepRecordings() ? 1 : 0, nullptr );
    tree.setProperty( "map",
                      juce::String( m_map.m_on ? 1 : 0 ) + " " + juce::String( m_map.m_x ) + " " +
                          juce::String( m_map.m_y ) + " " + juce::String( m_map.m_radius ) + " " +
                          juce::String( m_map.m_glide ),
                      nullptr );
    for ( int k = 0; k < 2; ++k )   // Morph A - B's slots (plan I phase 6)
        if ( m_slotHeld[k] )
        {
            const juce::String at = "slot" + juce::String( k );
            tree.setProperty( at + "_values", juce::String( granular::formatValues( m_slotValues[k] ) ), nullptr );
            tree.setProperty( at + "_mod", juce::String( m_slotMods[k] ), nullptr );
            tree.setProperty( at + "_name", m_slotNames[k], nullptr );
        }
    if ( auto xml = tree.createXml() ) copyXmlToBinary( *xml, dest );
}

void ZodiacalProcessor::setStateInformation( const void *data, int size )
{
    if ( auto xml = getXmlFromBinary( data, size ) )
        if ( xml->hasTagName( m_state.state.getType() ) )
        {
            auto tree = juce::ValueTree::fromXml( *xml );
            m_program = std::clamp( static_cast<int>( tree.getProperty( "program", 0 ) ), 0, getNumPrograms() - 1 );
            m_userPreset = tree.getProperty( "userPreset", juce::String() ).toString();
            m_userFile = m_userPreset.isNotEmpty() ? juce::File( tree.getProperty( "userFile", juce::String() ).toString() )
                                                   : juce::File();
            m_state.replaceState( tree );
            // a state saved before Depth (Phase 7.3), the chord mask (7.2), the second conductor and Root Every (7.5),
            // the near events (26.11.2026) or the cast with Vary, Form, Answer and Pace (27.11.2026) keeps the sound it
            // was saved with: JUCE would leave a key the state lacks at its present value, not at the parameter's
            // neutral -- 0 for Depth and the mask (their defaults play what an old state did
            // not), the default for the rest (off, the old 240 s, Pace 1, the cast's pieces, split and level)
            for ( const ParamIdE id :
                  { ParamIdE::PLANE_DEPTH,     ParamIdE::CHORD_MASK,      ParamIdE::BRAIN_ROOT_EVERY,
                    ParamIdE::BRAIN2_ON,       ParamIdE::BRAIN2_INTERVAL, ParamIdE::BRAIN2_NOTES,
                    ParamIdE::BRAIN2_RATE,     ParamIdE::FIGURES,         ParamIdE::FIGURE_EVERY,
                    ParamIdE::FIGURE_NOTES,    ParamIdE::FIGURE_PACE,     ParamIdE::FIGURE_CHANGE,
                    ParamIdE::FIGURE_REGISTER, ParamIdE::FIGURE_LEVEL,    ParamIdE::FIGURE_ATTACK,
                    ParamIdE::FIGURE_RELEASE,  ParamIdE::FIGURE_DEPTH,    ParamIdE::FIGURE_PURE,
                    ParamIdE::NEAR_KIND,       ParamIdE::NEAR_COLOUR,     ParamIdE::NEAR_RATE,
                    ParamIdE::NEAR_LENGTH,     ParamIdE::NEAR_STEPS,      ParamIdE::NEAR_STEP,
                    ParamIdE::NEAR_APPROACH,   ParamIdE::NEAR_GLIDE,      ParamIdE::NEAR_MUTATION,
                    ParamIdE::NEAR_SCATTER,    ParamIdE::CAST_ON,         ParamIdE::CAST_PIECES,
                    ParamIdE::CAST_SPLIT,      ParamIdE::CAST_LEVEL,      ParamIdE::NOTE_VARY,
                    ParamIdE::PIECE_FORM,      ParamIdE::BRAIN2_ANSWER,   ParamIdE::BRAIN_PACE,
                    ParamIdE::FLOOR_SPREAD } )
            {
                const auto        &d = granular::paramDesc( id );
                const juce::String key = d.m_key;
                // (27.11.2026, for now: the cast, Vary, Form, Answer and Spread load at their DEFAULTS -- nothing of
                // them is released, the only older states are the listener's own sessions, and he is to hear what is
                // new. Before a release they may want to be among the zeros: an old project as it was saved.)
                const bool zero = id == ParamIdE::PLANE_DEPTH || id == ParamIdE::CHORD_MASK;
                if ( !tree.getChildWithProperty( "id", key ).isValid() )
                    if ( auto *p = m_state.getParameter( key ) )
                        p->setValueNotifyingHost( p->convertTo0to1( zero ? 0.0f : d.m_def ) );
            }
            // Plan I (04.12.2026): every parameter from Decay on is younger than the states saved before it; at its
            // default it plays as they were saved (Sustain 1, the filter off, the LFOs' depth 1, purity 1 ...)
            for ( int i = static_cast<int>( ParamIdE::DECAY ); i < granular::NumParams; ++i )
            {
                const auto &d = granular::paramDesc( static_cast<ParamIdE>( i ) );
                // (Rests and Harmony, 31.12.2026: whoever played played on, and the frame found its chords in the scale)
                const bool plain = d.m_id == ParamIdE::PIECE_RESTS || d.m_id == ParamIdE::PIECE_HARMONY;
                if ( !tree.getChildWithProperty( "id", juce::String( d.m_key ) ).isValid() )
                    if ( auto *p = m_state.getParameter( d.m_key ) )
                        p->setValueNotifyingHost( p->convertTo0to1( plain ? 0.0f : d.m_def ) );
            }
            // Every value told to the host again, on its parameter's grid: a switch the host had set to 0.9 (on) keeps
            // that 0.9 as its value, stays on through the state, so JUCE sees no change, and the host would keep its 0.9
            // (pluginval, 12.11.2026: Autoplay).
            for ( auto *p : getParameters() )
                if ( auto *rp = dynamic_cast<juce::RangedAudioParameter *>( p ) )
                    rp->setValueNotifyingHost( rp->convertTo0to1( rp->convertFrom0to1( rp->getValue() ) ) );
            setModText( tree.getProperty( "mod", juce::String() ).toString() );
            setKeepRecordings( static_cast<int>( tree.getProperty( "keepRecordings", 0 ) ) != 0 );
            setRecordings( juce::StringArray::fromTokens( tree.getProperty( "recordings", juce::String() ).toString(), "|", "" ) );
            for ( int k = 0; k < 2; ++k )
            {   // Morph A - B's slots (plan I phase 6)
                const juce::String at = "slot" + juce::String( k );
                if ( !tree.hasProperty( at + "_values" ) ) continue;
                m_slotValues[k] = granular::ParamValues();
                granular::parseValues( tree.getProperty( at + "_values" ).toString().toStdString(), m_slotValues[k] );
                m_slotMods[k] = tree.getProperty( at + "_mod", juce::String() ).toString().toStdString();
                m_slotNames[k] = tree.getProperty( at + "_name", juce::String() ).toString();
                m_slotHeld[k] = true;
                m_engine.setMorphSlot( k, m_slotValues[k], m_slotMods[k] );
            }
            {   // the cast (27.11.2026): the program's pool when the state is that factory preset, else none
                granular::ParamValues bank;
                bool                  same = granular::presetValues( m_program, bank );
                for ( int i = 0; i < granular::NumParams && same; ++i )
                {
                    const auto id = static_cast<ParamIdE>( i );
                    if ( granular::keptByPresets( id ) ) continue;   // the listener's knobs are not the preset
                    if ( id == ParamIdE::ROOT ) continue;      // a journey's step moves the key (journeyKey)
                    const auto &d = granular::paramDesc( id );
                    if ( auto *p = m_state.getParameter( d.m_key ) )
                        same = std::fabs( p->convertFrom0to1( p->getValue() ) - bank.m_v[i] ) <=
                               1e-3f * std::max( 1.0f, std::fabs( bank.m_v[i] ) );
                }
                updateCast( same ? m_program : -1, false );
            }
            const auto map =
                juce::StringArray::fromTokens( tree.getProperty( "map", juce::String() ).toString(), " ", "" );
            if ( map.size() == 5 )
            {   // the map's settings; its cursor plays only when moved again (the state holds the sound already)
                m_map.m_on = map[0].getIntValue() != 0;
                m_map.m_x = std::clamp( map[1].getFloatValue(), 0.0f, 1.0f );
                m_map.m_y = std::clamp( map[2].getFloatValue(), 0.0f, 1.0f );
                m_map.m_radius = std::clamp( map[3].getFloatValue(), 0.1f, 4.0f );
                m_map.m_glide = std::clamp( map[4].getFloatValue(), 0.2f, 30.0f );
            }
            forgetSteps();   // a host's state is a new beginning
        }
}

void ZodiacalProcessor::setRecordings( const juce::StringArray &paths, bool again )
{
    std::vector<std::string> utf8;
    for ( const juce::String &p : paths )
        if ( p.isNotEmpty() ) utf8.push_back( p.toStdString() );
    m_engine.setRecordings( utf8, again );
}

juce::StringArray ZodiacalProcessor::recordings() const
{
    juce::StringArray out;
    for ( const std::string &p : m_engine.recordings() ) out.add( juce::String::fromUTF8( p.c_str() ) );
    return out;
}

void ZodiacalProcessor::setModText( const juce::String &text )
{
    m_engine.setModText( text.toStdString() );
    m_rowsAt = -1.0e9;   // modRow() reads it anew
}

granular::ModRow ZodiacalProcessor::modRow( int i ) const
{
    if ( i < 0 || i >= granular::ModRows ) return {};
    const double now = juce::Time::getMillisecondCounterHiRes();
    if ( now - m_rowsAt > 50.0 )
    {
        granular::modRowsFromText( m_engine.modText(), m_rowsSeen.data(), granular::ModRows );
        m_rowsAt = now;
    }
    return m_rowsSeen[static_cast<size_t>( i )];
}

void ZodiacalProcessor::setModRow( int i, const granular::ModRow &r )
{
    if ( i < 0 || i >= granular::ModRows ) return;
    std::array<granular::ModRow, granular::ModRows> rows{};
    granular::modRowsFromText( m_engine.modText(), rows.data(), granular::ModRows );
    rows[static_cast<size_t>( i )] = r;
    editModText( juce::String( granular::modRowsToText( rows.data(), granular::ModRows ) ) );
}

// ---------------------------------------------------------------------------------------------------------------- undo

std::vector<float> ZodiacalProcessor::values() const
{
    std::vector<float> v( static_cast<size_t>( granular::NumParams ) );
    for ( size_t i = 0; i < v.size(); ++i ) v[i] = m_raw[i]->load();
    return v;
}

juce::String ZodiacalProcessor::extraState() const
{
    // a line each; the matrix's text has none of its own
    return modText() + "\n" + juce::String( m_program ) + "\n" + m_userPreset + "\n" + m_userFile.getFullPathName();
}

void ZodiacalProcessor::beginStep( const juce::String &what )
{
    if ( m_restoring || !juce::MessageManager::existsAndIsCurrentThread() ) return;
    closeMatrixStep();
    m_history.begin( what, values(), extraState(), true );
}

void ZodiacalProcessor::endStep()
{
    if ( m_restoring || !juce::MessageManager::existsAndIsCurrentThread() ) return;
    m_history.end( values(), extraState() );
}

void ZodiacalProcessor::parameterGestureChanged( int parameterIndex, bool gestureIsStarting )
{
    // Only the panel's gestures, which come on the message thread; an undo's own are no steps.
    if ( m_restoring || !juce::MessageManager::existsAndIsCurrentThread() ) return;
    if ( !gestureIsStarting )
    {
        m_history.end( values(), extraState() );
        return;
    }
    closeMatrixStep();
    const bool known = parameterIndex >= 0 && parameterIndex < granular::NumParams;
    m_history.begin( known ? juce::String( granular::hostName( static_cast<ParamIdE>( parameterIndex ) ) ) : "knob",
                     values(), extraState(), false );
    m_history.touch( parameterIndex );
}

void ZodiacalProcessor::editModText( const juce::String &text )
{
    if ( text == modText() ) return;
    if ( !m_matrixOpen )
    {
        m_history.begin( "modulation", values(), extraState(), false );
        m_matrixOpen = true;
    }
    setModText( text );
    m_matrixAt = juce::Time::getMillisecondCounterHiRes();
}

void ZodiacalProcessor::closeMatrixStep()
{
    if ( !m_matrixOpen ) return;
    m_matrixOpen = false;
    m_history.end( values(), extraState() );
}

void ZodiacalProcessor::forgetSteps()
{
    closeMatrixStep();
    m_history.clear();
}

void ZodiacalProcessor::setByHand( ParamIdE id, float value )
{
    auto *p = m_state.getParameter( paramId( id ) );
    if ( p == nullptr ) return;
    const ParamDesc &d = granular::paramDesc( id );
    p->beginChangeGesture();
    p->setValueNotifyingHost( p->convertTo0to1( std::clamp( value, d.m_min, d.m_max ) ) );
    p->endChangeGesture();
}

void ZodiacalProcessor::applyStep( const frame::UndoStep &step, bool after )
{
    const juce::ScopedValueSetter<bool> quiet( m_restoring, true );
    for ( const auto &[id, before, now] : step.m_values )
        if ( auto *p = m_state.getParameter( paramId( static_cast<ParamIdE>( id ) ) ) )
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost( p->convertTo0to1( after ? now : before ) );
            p->endChangeGesture();
        }
    if ( step.m_extraBefore == step.m_extraAfter ) return;   // a knob: the matrix and the preset's name are as they were
    const juce::StringArray to = juce::StringArray::fromLines( after ? step.m_extraAfter : step.m_extraBefore );
    const juce::StringArray from = juce::StringArray::fromLines( after ? step.m_extraBefore : step.m_extraAfter );
    if ( to[0] != modText() ) setModText( to[0] );
    m_program = std::clamp( to[1].getIntValue(), 0, getNumPrograms() - 1 );
    m_userPreset = to[2];
    m_userFile = to[3].isNotEmpty() ? juce::File( to[3] ) : juce::File();
    if ( to[1] == from[1] && to[2] == from[2] && to[3] == from[3] ) return;   // the matrix alone
    updateCast( m_userPreset.isEmpty() ? m_program : -1, false );             // another preset, as when it is chosen
    m_engine.requestFill();
}

bool ZodiacalProcessor::undo()
{
    closeMatrixStep();
    const frame::UndoStep *s = m_history.undo();
    if ( s != nullptr ) applyStep( *s, false );
    return s != nullptr;
}

bool ZodiacalProcessor::redo()
{
    closeMatrixStep();
    const frame::UndoStep *s = m_history.redo();
    if ( s != nullptr ) applyStep( *s, true );
    return s != nullptr;
}

std::string ZodiacalProcessor::engineError() const
{
    const std::lock_guard<std::mutex> lock( m_errorLock );
    return m_error;
}

void ZodiacalProcessor::morphOff()
{
    if ( auto *p = m_state.getParameter( paramId( ParamIdE::MORPH_ACTIVE ) ); p != nullptr && p->getValue() >= 0.5f )
        p->setValueNotifyingHost( 0.0f );
}

void ZodiacalProcessor::setSlotFromSound( int slot )
{
    slot &= 1;
    for ( int i = 0; i < granular::NumParams; ++i ) m_slotValues[slot].m_v[i] = m_raw[static_cast<size_t>( i )]->load();
    m_slotMods[slot] = m_engine.modText();
    m_slotHeld[slot] = true;
    m_engine.setMorphSlot( slot, m_slotValues[slot], m_slotMods[slot] );
    m_slotNames[slot] = "the sound of " + getProgramName( m_program );
}

void ZodiacalProcessor::setSlotFromPreset( int slot, int index )
{
    if ( index < 0 || index >= granular::numPresets() ) return;
    slot &= 1;
    granular::presetValues( index, m_slotValues[slot] );
    m_slotMods[slot] = granular::factoryPreset( index ).m_mod;
    m_slotHeld[slot] = true;
    m_engine.setMorphSlot( slot, m_slotValues[slot], m_slotMods[slot] );
    m_slotNames[slot] = juce::String( granular::factoryPreset( index ).m_group ) + ": " + granular::factoryPreset( index ).m_name;
}

void ZodiacalProcessor::applySound( const granular::MorphState &s, double seconds )
{
    morphOff();
    m_userPreset.clear();   // a factory preset or the map's blend plays now
    m_userFile = juce::File();
    m_engine.beginGlide( seconds );
    for ( int i = 0; i < granular::NumParams; ++i )
    {
        auto *p = m_state.getParameter( granular::paramDesc( static_cast<ParamIdE>( i ) ).m_key );
        if ( p == nullptr || granular::keptByPresets( static_cast<ParamIdE>( i ) ) ) continue;   // the listener's
        const float to = p->convertTo0to1( s.m_values.m_v[i] );
        if ( std::fabs( to - p->getValue() ) > 1e-6f ) p->setValueNotifyingHost( to );
    }
    setModText( s.modText() );
    leaveRecordings();
}

void ZodiacalProcessor::glideToPreset( int index, double seconds )
{
    if ( index < 0 || index >= granular::numPresets() ) return;
    beginStep( "preset " + getProgramName( index ) );
    m_program = index;
    applySound( m_blender.state( index ), seconds );
    updateCast( index, true );
    endStep();
}

void ZodiacalProcessor::updateCast( int home, bool journey )
{
    m_engine.setCastPool( m_journey.guests( home, journey ) );
}

void ZodiacalProcessor::setMapOn( bool on )
{
    if ( on && !m_map.m_on ) stopJourney();
    m_map.m_on = on;
    m_mapMoved = on;
    if ( !on ) stopRoute();
}

void ZodiacalProcessor::setMapCursor( float x, float y )
{
    m_map.m_x = std::clamp( x, 0.0f, 1.0f );
    m_map.m_y = std::clamp( y, 0.0f, 1.0f );
    m_mapMoved = true;
}

void ZodiacalProcessor::setMapRadius( float radius )
{
    m_map.m_radius = std::clamp( radius, 0.1f, 4.0f );
    m_mapMoved = true;
}

void ZodiacalProcessor::setMapGlide( float seconds )
{
    m_map.m_glide = std::clamp( seconds, 0.2f, 30.0f );
}

void ZodiacalProcessor::startRoute( int index, bool loop )
{
    if ( index < 0 || index >= granular::numRoutePresets() ||
         !m_route.parse( granular::routePreset( index ).m_points ) )
        return;
    setMapOn( true );
    m_routeIndex = index;
    m_route.start( m_map.m_x, m_map.m_y, m_map.m_radius, loop );
}

void ZodiacalProcessor::stopRoute()
{
    m_route.stop();
}

void ZodiacalProcessor::startJourney( int index, int step )
{
    if ( index < 0 || index >= granular::numBuiltinJourneys() ) return;
    granular::Journey j;
    if ( !j.parse( granular::builtinJourneyText( index ) ) || j.m_steps.empty() ) return;
    playJourney( j, static_cast<std::uint64_t>( juce::Time::currentTimeMillis() ) | 1ull, step );
    m_journeyIndex = index;
}

void ZodiacalProcessor::playJourney( const granular::Journey &journey, std::uint64_t seed, int step )
{
    setMapOn( false );
    m_journeyIndex = -1;
    m_journey.start( journey, seed, step );
    m_journey.setCyclic( m_desk->goesRound( journey.m_cyclic ) );
}

void ZodiacalProcessor::stopJourney()
{
    m_journey.stop();
}

void ZodiacalProcessor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double dt = m_lastTick > 0.0 ? std::min( 1.0, ( now - m_lastTick ) * 0.001 ) : 0.0;
    m_lastTick = now;
    relaunchTick();
    logTick();
    tick( now, dt );
}

void ZodiacalProcessor::tick( double now, double dt )
{
    if ( m_matrixOpen && now - m_matrixAt > 500.0 ) closeMatrixStep();   // the hand has let go of the matrix
    // the route moves the cursor
    if ( m_route.running() )
    {
        float x = m_map.m_x, y = m_map.m_y, r = m_map.m_radius;
        m_route.update( static_cast<float>( dt ) * m_routeSpeed, x, y, r );
        if ( x != m_map.m_x || y != m_map.m_y || r != m_map.m_radius )
        {
            m_map.m_x = x;
            m_map.m_y = y;
            m_map.m_radius = r;
            m_mapMoved = true;
        }
    }
    // the cursor's blend, at most four times a second: each a glide from where the sound is
    if ( m_map.m_on && m_mapMoved && now - m_lastBlend >= 250.0 )
    {
        granular::MorphState s;
        m_blender.blend( m_map.m_x, m_map.m_y, m_map.m_radius, s, &m_around );
        applySound( s, m_map.m_glide );
        m_program = m_around.m_count > 0 ? m_around.m_index[0] : m_program;
        if ( m_around.m_count > 0 ) updateCast( m_program, false );   // the nearest preset's pool
        m_mapMoved = false;
        m_lastBlend = now;
        forgetSteps();
    }
    // the journey's steps (JourneyWalk.h: what a step does, for the renderers as well)
    const int root = static_cast<int>( std::lround( m_raw[static_cast<size_t>( ParamIdE::ROOT )]->load() ) );
    granular::JourneyMove move;
    const bool            begins = m_journey.advance( dt, root, move );
    m_journeyStay.store( m_journey.player().stay(), std::memory_order_relaxed );   // the pieces are cut to it (31.12.2026)
    if ( begins && move.m_preset >= 0 )
    {
        m_program = move.m_preset;
        applySound( move.m_sound, move.m_glide );
        m_engine.setCastPool( move.m_guests );
        forgetSteps();
    }
}

/**
 * @brief JUCE's factory.
 * @return a new processor
 */
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new ZodiacalProcessor();
}
