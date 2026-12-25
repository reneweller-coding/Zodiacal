/**
 * @file Source.cpp
 * @brief Zodiacal Journeys: the render app's source for Zodiacal -- its journeys (the instrument's and the player's
 *        files in Documents/Zodiacal/Journeys), each rendered as the instrument plays it: every step's preset glided
 *        into, its key judged against the one before, its cast from the journey's other steps, its near events with it
 *        (JourneyWalk.h, the same function the plug-in's timer calls), the engine offline as fast as the card allows.
 *
 * The journeys draw their dwells and glides from ranges; a seed fixes them, so the length of a rendering is known
 * before it begins (journeyLength walks the JourneyPlayer) and the file holds exactly that. The first step begins at
 * once, its chord filled: a file has nothing to glide from. The presets the player marked "never again" in the
 * instrument's browser are passed over, as the instrument does it; the listener's own knobs (keptByPresets: the cast,
 * the pace, the floor's spread) stand at their defaults, the cast can be switched off in the program.
 * @author Rene Weller
 */
#include "RenderKit.h"
#include "granular/Engine.h"
#include "granular/JourneyWalk.h"
#include "granular/Params.h"

#include <juce_data_structures/juce_data_structures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace
{

constexpr int    Block = 4096;         ///< samples a call of the engine at most (the kit's block)
constexpr double FadeSeconds = 20.0;   ///< the fade over a file's end

/**
 * @brief The presets the player never wants again: the instrument's list (frame::PresetBrowser::neverAgain, in its
 *        settings), read each time and never written.
 * @return their names; none when there is no list
 */
std::vector<std::string> neverAgain()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Zodiacal";
    o.filenameSuffix = ".frame";
    o.folderName = "Zodiacal";
    const juce::PropertiesFile settings( o );
    std::vector<std::string>   names;
    for ( const juce::String &n : juce::StringArray::fromLines( settings.getValue( "never.presets" ) ) )
        if ( n.trim().isNotEmpty() ) names.push_back( n.trim().toStdString() );
    return names;
}

/** @brief A journey being rendered (granular::JourneyRender), as the kit asks for it. */
class JourneyRendering : public renderkit::Rendering
{
public:
    /**
     * @brief Sets the engine up on the journey's first step.
     * @param[in]  journey  the journey
     * @param[in]  r        the request (passes, fade, cast)
     * @param[in]  seed     the dice for this journey (renderkit::seedFor)
     * @param[out] why      receives why the engine would not start
     */
    JourneyRendering( const granular::Journey &journey, const renderkit::Request &r, std::uint64_t seed,
                      juce::String &why )
        : m_journey( journey )
    {
        m_setup.m_seed = seed;
        m_setup.m_passes = r.option( "passes" ) + 1;
        m_setup.m_cast = r.option( "cast", 1 ) != 0;
        m_setup.m_maxBlock = Block;
        m_setup.m_never = neverAgain();
        m_fade = r.option( "fade", 1 ) ? FadeSeconds : 0.0;
        std::string error;
        m_render = std::make_unique<granular::JourneyRender>( journey, m_setup, error );
        why = error;
        m_index = m_render->move().m_index;
        m_step = m_render->move().m_step.m_preset;
        if ( ok() ) look();
    }
    /** @brief Whether the engine started. @return true when it can render */
    bool ok() const { return m_render->ok(); }
    /** @brief The length. @return seconds */
    double seconds() const override { return m_render->seconds(); }
    /** @brief The fade over the end. @return seconds */
    double fadeSeconds() const override { return m_fade; }
    /**
     * @brief The next samples: a step begun where the journey says, its preset glided into.
     * @param[out] left    receives the left channel
     * @param[out] right   receives the right channel
     * @param[in]  frames  how many
     */
    void render( float *left, float *right, int frames ) override
    {
        const bool began = m_render->render( left, right, frames );
        look();
        if ( !began ) return;
        const std::lock_guard<std::mutex> hold( m_lock );
        m_index = m_render->move().m_index;
        m_step = m_render->move().m_step.m_preset;
    }
    /** @brief The step that plays, and what is missing of its recordings. @return "step 3 of 24: Velvet Tide" */
    juce::String now() const override
    {
        const std::lock_guard<std::mutex> hold( m_lock );
        return "step " + juce::String( m_index + 1 ) + " of " +
               juce::String( static_cast<int>( m_journey.m_steps.size() ) ) + ": " + juce::String( m_step ) +
               ( m_missing.empty() ? juce::String() : " (" + juce::String::fromUTF8( m_missing.c_str() ) + ")" );
    }
    /**
     * @brief The journey's time line: every step a new section for Kaleidoscope -- the first an intro, the fade over the
     *        end an outro -- and a chapter with its preset's name, the pass named when it is played more than
     *        once; drawn as the rendering draws them (the same dice).
     * @param[out] sheet  receives it
     */
    void timeline( renderkit::CueSheet &sheet ) const override
    {
        const int               passes = std::max( m_setup.m_passes, 1 );
        granular::JourneyPlayer p;
        p.setSkip( m_setup.m_never );
        p.start( m_journey, m_setup.m_seed );
        p.setCyclic( passes > 1 );
        const int             per = p.playedSteps();
        granular::JourneyStep st;
        double                fade = 0.0, at = 0.0;
        if ( per == 0 || !p.advance( 0.0, st, fade ) ) return;
        for ( int k = 0; k < per * passes; ++k )
        {
            const juce::String pass = passes > 1 ? "Pass " + juce::String( k / per + 1 ) + ", " : juce::String();
            sheet.section( at, k == 0 ? "Intro" : "Groove", k == 0 ? 0.25 : 0.4 );
            sheet.chapter( at, pass + "Step " + juce::String( p.step() + 1 ) + ": " + juce::String( st.m_preset ) );
            at += p.remaining();
            if ( k + 1 < per * passes && !p.advance( p.remaining(), st, fade ) ) break;
        }
        if ( m_fade > 0.0 ) sheet.section( std::max( 0.0, seconds() - m_fade ), "Outro", 0.2 );
    }

    void listen() override { m_render->engine().setScoreMeters( true ); }
    int sounding( granular::ScoreNote *notes, int most, granular::ScoreLayer *layers ) override
    {
        m_render->engine().scoreLayers( layers );
        return m_render->engine().scoreNotes( notes, most );
    }

private:
    /** @brief Looks whether recordings are missing: said in now(), and once a step on the error stream of a script's run. */
    void look()
    {
        std::string now = m_render->note();
        if ( now == m_missing ) return;   // only this thread writes it
        if ( !now.empty() )
            std::fprintf( stderr, "step %d, %s: %s\n", m_render->move().m_index + 1,
                          m_render->move().m_step.m_preset.c_str(), now.c_str() );
        const std::lock_guard<std::mutex> hold( m_lock );
        m_missing = std::move( now );
    }
    granular::Journey                        m_journey;      ///< the journey
    granular::JourneyRenderSetup             m_setup;        ///< how it is rendered
    std::unique_ptr<granular::JourneyRender> m_render;       ///< the engine and the walk
    double                                   m_fade = 0.0;   ///< the fade over the end, s
    mutable std::mutex                       m_lock;         ///< guards m_index, m_step and m_missing
    int                                      m_index = 0;    ///< the step's place in the journey
    std::string                              m_step;         ///< the step's preset
    std::string                              m_missing;      ///< what is missing of the recordings, "" nothing
};

/** @brief Zodiacal's journeys for the render app. */
class ZodiacalSource : public renderkit::Source
{
public:
    juce::String product() const override { return "Zodiacal"; }
    juce::String title() const override { return "Zodiacal Journeys"; }
    juce::String subtitle() const override { return "Render journeys into files, faster than real time"; }
    juce::String noun() const override { return "journey"; }
    std::vector<renderkit::Column> columns() const override
    {
        return { { "Steps", 56, true }, { "Shortest .. longest", 150, true }, { "Kind", 100, false } };
    }
    std::vector<renderkit::Item> list() override
    {
        std::vector<renderkit::Item> out;
        auto                         add = [&out, this]( granular::Journey &&j, bool own, const juce::String &fallback )
        {
            renderkit::Item item;
            item.m_name = j.m_name.empty() ? fallback : juce::String( j.m_name );
            item.m_kind = own                                       ? "Yours"
                          : item.m_name.startsWith( "Whole Night" ) ? "Whole night"
                          : item.m_name.startsWith( "Voyage" )      ? "Voyage"
                          : item.m_name.endsWith( " - Night" )      ? "Night"
                                                                    : "Journey";
            double shortest = 0.0, longest = 0.0;
            for ( const granular::JourneyStep &st : j.m_steps )
            {
                shortest += st.m_dwellLo;
                longest += st.m_dwellHi;
                item.m_detail << st.m_preset << " ";
            }
            item.m_cells.add( juce::String( static_cast<int>( j.m_steps.size() ) ) );
            item.m_cells.add( renderkit::clockText( shortest ) + " .. " + renderkit::clockText( longest ) );
            item.m_cells.add( item.m_kind );
            item.m_keys = { static_cast<double>( j.m_steps.size() ), shortest, std::nan( "" ) };
            const std::lock_guard<std::mutex> hold( m_lock );
            item.m_index = static_cast<int>( m_store.size() );
            m_store.push_back( std::make_shared<const granular::Journey>( std::move( j ) ) );
            out.push_back( std::move( item ) );
        };
        for ( int i = 0; i < granular::numBuiltinJourneys(); ++i )
        {
            granular::Journey j;
            if ( j.parse( granular::builtinJourneyText( i ) ) && !j.m_steps.empty() ) add( std::move( j ), false, {} );
        }
        juce::Array<juce::File> files = juce::File::getSpecialLocation( juce::File::userDocumentsDirectory )
                                            .getChildFile( "Zodiacal" )
                                            .getChildFile( "Journeys" )
                                            .findChildFiles( juce::File::findFiles, false, "*.journey" );
        files.sort();
        for ( const juce::File &f : files )
        {
            granular::Journey j;
            if ( j.load( f.getFullPathName().toRawUTF8() ) && !j.m_steps.empty() )
                add( std::move( j ), true, f.getFileNameWithoutExtension() );
        }
        return out;
    }
    std::vector<renderkit::Option> options() const override
    {
        renderkit::Option passes{ "passes",
                                  "Passes",
                                  "How many times the journey is played, each pass gliding into the next.",
                                  {},
                                  0,
                                  true };
        for ( int p = 1; p <= 8; ++p ) passes.m_choices.add( juce::String( p ) );
        return {
            passes,
            { "fade",
              "Fade out over the last 20 seconds",
              "The end faded out, so the file does not stop dead.",
              {},
              1,
              false },
            { "cast",
              "The cast",
              "Guests from the journey's other steps take some of the notes, as on the instrument's Cast page. Off: "
              "every step plays alone.",
              {},
              static_cast<int>( granular::paramDesc( granular::ParamIdE::CAST_ON ).m_def ),
              false },
            renderkit::nightCurveOption()
        };
    }
    double length( const renderkit::Item &item, const renderkit::Request &r ) override
    {
        return granular::journeyLength( *journey( item ), renderkit::seedFor( item, r ), r.option( "passes" ) + 1,
                                        neverAgain() );
    }
    juce::String describe( const renderkit::Item &item, const renderkit::Request &r ) override
    {
        const std::shared_ptr<const granular::Journey> j = journey( item );
        double                                         shortest = 0.0, longest = 0.0;
        for ( const granular::JourneyStep &st : j->m_steps )
        {
            shortest += st.m_dwellLo;
            longest += st.m_dwellHi;
        }
        juce::String s;
        s << juce::String( static_cast<int>( j->m_steps.size() ) ) << " steps\n"
          << "A pass: " << renderkit::clockText( shortest ) << " .. " << renderkit::clockText( longest ) << " (about "
          << renderkit::clockText( j->meanLength() ) << ")";
        const int passes = r.option( "passes" ) + 1;
        if ( passes > 1 ) s << "\n" << juce::String( passes ) << " passes";
        return s;
    }
    std::unique_ptr<renderkit::Rendering> open( const renderkit::Item &item, const renderkit::Request &r,
                                                juce::String &why ) override
    {
        auto rendering = std::make_unique<JourneyRendering>( *journey( item ), r, renderkit::seedFor( item, r ), why );
        if ( !rendering->ok() ) return nullptr;
        return rendering;
    }

private:
    /**
     * @brief A row's journey.
     * @param[in] item  the row
     * @return it (shared: a rendering may outlive a Refresh)
     */
    std::shared_ptr<const granular::Journey> journey( const renderkit::Item &item ) const
    {
        const std::lock_guard<std::mutex> hold( m_lock );
        return m_store[static_cast<size_t>( item.m_index )];
    }
    mutable std::mutex                                    m_lock;    ///< guards m_store
    std::vector<std::shared_ptr<const granular::Journey>> m_store;   ///< every journey listed (only ever added to)
};

}   // namespace

std::unique_ptr<renderkit::Source> renderkit::makeSource()
{
    return std::make_unique<ZodiacalSource>();
}
