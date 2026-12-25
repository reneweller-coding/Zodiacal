/**
 * @file OwnSounds.cpp
 * @brief The player's own recordings on the panel (OwnSounds.h).
 * @author Rene Weller
 */
#include "OwnSounds.h"

namespace
{
constexpr const char *SoundFiles = "*.wav;*.wave;*.flac;*.aif;*.aiff;*.aifc";   ///< what can be read (Recordings.h)
}

OwnSounds::OwnSounds( ZodiacalProcessor &proc ) : m_proc( proc )
{
    setTooltip( "Your own recordings instead of the palette: a folder or files (WAV, AIFF, FLAC), chosen here or dropped "
                "on the panel. They are cut, listened to and chosen grain by grain on the sounding chord like the "
                "library's; Clips says how many excerpts, Draw which. Your folder is only read, never written to" );
    timerCallback();
    startTimerHz( 4 );
}

bool OwnSounds::takes( const juce::StringArray &files )
{
    for ( const juce::String &f : files )
        if ( juce::File( f ).isDirectory() || juce::File( f ).hasFileExtension( "wav;wave;flac;aif;aiff;aifc" ) ) return true;
    return false;
}

void OwnSounds::drop( const juce::StringArray &files )
{
    m_proc.setRecordings( files, true );
    timerCallback();
}

void OwnSounds::timerCallback()
{
    const juce::StringArray mine = m_proc.recordings();
    const auto              cs = m_proc.engine().corpusStatus();
    juce::String            label = "My recordings ...";
    if ( mine.size() == 1 )
        label = juce::File( mine[0] ).getFileName();
    else if ( mine.size() > 1 )
        label = juce::String( mine.size() ) + " recordings";
    if ( !mine.isEmpty() && cs.m_state == granular::CorpusStatus::StateE::LOADING )
        label = "Reading " + juce::String( cs.m_done ) + " of " + juce::String( cs.m_total );
    setButtonText( label );
    setToggleState( !mine.isEmpty(), juce::dontSendNotification );
}

void OwnSounds::clicked()
{
    const juce::StringArray mine = m_proc.recordings();
    const bool reading = m_proc.engine().corpusStatus().m_state == granular::CorpusStatus::StateE::LOADING;
    juce::PopupMenu         m;
    m.setLookAndFeel( &getLookAndFeel() );   // a menu does not take the look of what it belongs to
    juce::Component::SafePointer<OwnSounds> self( this );
    m.addSectionHeader( mine.isEmpty() ? juce::String( "Play your own recordings" )
                                       : "Playing: " + mine[0] + ( mine.size() > 1 ? " ..." : "" ) );
    m.addItem( "Choose a folder ...", [self] { if ( self != nullptr ) self->choose( true ); } );
    m.addItem( "Choose files ...", [self] { if ( self != nullptr ) self->choose( false ); } );
    m.addItem( "Read them again", !mine.isEmpty(), false,
               [self, mine] { if ( self != nullptr ) self->m_proc.setRecordings( mine, true ); } );
    m.addItem( reading && !mine.isEmpty() ? "Stop reading, the preset's palette" : "The preset's palette again",
               !mine.isEmpty(), false, [self] { if ( self != nullptr ) self->m_proc.setRecordings( {} ); } );
    m.addSeparator();
    m.addItem( "Keep them for every preset", true, m_proc.keepRecordings(),
               [self] { if ( self != nullptr ) self->m_proc.setKeepRecordings( !self->m_proc.keepRecordings() ); } );
    m.showMenuAsync( juce::PopupMenu::Options().withTargetComponent( this ) );
}

void OwnSounds::choose( bool folder )
{
    const juce::StringArray mine = m_proc.recordings();
    const juce::File        from = mine.isEmpty() ? juce::File::getSpecialLocation( juce::File::userMusicDirectory )
                                                  : juce::File( mine[0] ).getParentDirectory();
    m_chooser = std::make_unique<juce::FileChooser>( folder ? "A folder of your recordings" : "Your recordings", from,
                                                     folder ? "*" : SoundFiles );
    const int what = folder ? juce::FileBrowserComponent::canSelectDirectories
                            : juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems;
    m_chooser->launchAsync( juce::FileBrowserComponent::openMode | what,
                            [this]( const juce::FileChooser &fc )
                            {
                                juce::StringArray paths;
                                for ( const juce::File &f : fc.getResults() )
                                    if ( f.exists() ) paths.add( f.getFullPathName() );
                                if ( !paths.isEmpty() ) drop( paths );
                            } );
}
