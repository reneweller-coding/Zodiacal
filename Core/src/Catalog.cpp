/**
 * @file Catalog.cpp
 * @brief The catalogue (Catalog.inc), the palettes and where the library lies (Catalog.h).
 * @author Rene Weller
 */
#include "granular/Catalog.h"

#include "granular/Dsp.h"
#include "granular/LibraryFolder.h"   // the folder chosen for the library in Noctuary or its setup
#include "granular/Params.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <unordered_set>

namespace granular
{
namespace
{
#include "Catalog.inc"

/** @brief A palette: its name and the categories it draws from (empty lists with a kind: all of that kind). */
struct PaletteDef
{
    const char *m_name;           ///< as the panel shows it
    int         m_allKinds = -1;  ///< -1: the list below; 0 every texture category; 1 every field one; 2 every one
    const char *m_cats[10];       ///< the categories, ends at the first null
};

/** @brief The palettes, in the order of PaletteNames. */
const PaletteDef Palettes[NumPalettes] = {
    { "Bowls & Bells", -1, { "singing-bowl", "crystal-bowl", "bell", "digital-bell", "gong", "tine" } },
    { "Glass & Ice", -1, { "glass", "ice", "crystal-bowl", "water-tone", "fr-ice-snow" } },
    { "Choir & Chant", -1, { "choir", "chant", "solo-voice", "overtone-voice" } },
    { "Strings", -1, { "string-ensemble", "long-string", "bowed-low-string", "drone-string", "bowed-folk" } },
    { "Organs & Horns", -1, { "pipe-organ", "reed-organ", "overtone-horn", "brass", "blown-vessel" } },
    { "Pads & Drones", -1,
      { "analog-pad", "modular-drone", "drone-ensemble", "sub-drone", "feedback-drone", "just-chord" } },
    { "Keys & Mallets", -1, { "piano", "electric-piano", "mallet", "gamelan", "tape-keyboard" } },
    { "Plucked", -1, { "guitar", "steel-guitar", "zither-harp", "tine" } },
    { "Breath", -1, { "flute", "blown-vessel", "pipe-tank", "low-wind", "cave-wind" } },
    { "Metal & Wire", -1, { "bowed-metal", "singing-wire", "waterphone", "gong", "pipe-tank" } },
    { "Tape & Radio", -1,
      { "tape-loop", "tape-keyboard", "radio", "electrical-hum", "fr-radio-space", "fr-crackle-media" } },
    { "Pure & Just", -1, { "pure-tone", "just-chord", "crystal-bowl", "overtone-voice" } },
    { "Water", -1,
      { "water-tone", "waterphone", "fr-river", "fr-sea", "fr-underwater", "fr-rain-roof", "fr-rain-land",
        "fr-wetland" } },
    { "Weather", -1,
      { "low-wind", "cave-wind", "fr-wind", "fr-rain-roof", "fr-rain-land", "fr-ice-snow", "fr-cave" } },
    { "Night Country", -1, { "fr-night-country", "fr-insects", "fr-foliage", "fr-wetland", "fr-rainforest" } },
    { "Industrial", -1,
      { "engine-hull", "electrical-hum", "fr-factory", "fr-ventilation", "fr-metal-creak", "fr-electric",
        "fr-contact-structure", "fr-ship-port" } },
    { "Deep Space", -1,
      { "radio", "sub-drone", "feedback-drone", "fr-radio-space", "fr-empty-space", "fr-dark-drone-noise",
        "fr-seismic" } },
    { "Ritual", -1,
      { "gong", "chant", "singing-bowl", "overtone-voice", "fr-ritual-objects", "fr-fire", "fr-cave" } },
    { "Grain & Crackle", -1, { "fr-grain-texture", "fr-crackle-media", "fr-fire", "fr-foliage", "fr-mud-bubbles" } },
    { "Cities & Ports", -1, { "fr-city", "fr-transport", "fr-ship-port", "fr-murmur", "fr-tunnel", "fr-abandoned" } },
    { "Earth", -1, { "fr-geothermal", "fr-seismic", "fr-cave", "fr-desert", "fr-polar-station", "sub-drone" } },
    { "Tonal Mix", 0, {} },
    { "Field Mix", 1, {} },
    { "Everything", 2, {} },
};

/**
 * @brief The near events' colours (26.11.2026), in the order of NearColourNames after "Palette": the categories a
 *        colour's clips come from -- the instruments that play a line near the ear.
 */
const char *const NearColours[NumNearColours - 1][4] = {
    { "flute", "blown-vessel", "overtone-horn", nullptr },
    { "solo-voice", "overtone-voice", "chant", nullptr },
    { "bowed-folk", "long-string", "drone-string", nullptr },
    { "singing-bowl", "crystal-bowl", "water-tone", nullptr },
    { "bell", "gamelan", "tine", "digital-bell" },
    { "mallet", "zither-harp", "glass", nullptr },
    { "piano", "electric-piano", "tape-keyboard", nullptr },
    { "guitar", "steel-guitar", nullptr, nullptr },
    { "radio", nullptr, nullptr, nullptr },
};

/**
 * @brief A category's index by name.
 * @param[in] name  the category
 * @return its index, -1 when there is none of that name
 */
int categoryByName( const char *name )
{
    for ( int i = 0; i < NumCatalogCategories; ++i )
        if ( std::strcmp( CatalogCategories[i], name ) == 0 ) return i;
    return -1;
}

constexpr float TonalHarm = 0.5f;    ///< a tonal texture's harmonicity at least (Phase 7.2)
constexpr float TonalShare = 0.6f;   ///< a tonal palette's clips that are tonal textures at least

/**
 * @brief Whether a palette is one of the field palettes (make_presets.py's FIELD_PALETTES): its presets are weather and
 *        places, and the tonal share does not hold for it.
 * @param[in] palette  0 .. NumPalettes - 1
 * @return true for a field palette
 */
bool fieldPalette( int palette )
{
    static const char *const Field[] = { "Water",           "Weather",        "Night Country", "Industrial",
                                         "Grain & Crackle", "Cities & Ports", "Earth",         "Field Mix" };
    for ( const char *f : Field )
        if ( std::strcmp( Palettes[palette].m_name, f ) == 0 ) return true;
    return false;
}

/**
 * @brief Whether a clip is a tonal texture: a texture, not a field recording, of harmonicity TonalHarm or more.
 * @param[in] i  its index in the catalogue
 * @return true when it is
 */
bool tonalClip( int i )
{
    return CatalogClips[i].m_kind == 0 && CatalogClips[i].m_harm >= TonalHarm;
}

/**
 * @brief Whether a clip is on the disk.
 * @param[in] there  the list (clipsThere), null when every clip is
 * @param[in] i      its index in the catalogue
 * @return true when it is
 */
bool isThere( const std::vector<char> *there, int i )
{
    return there == nullptr || ( static_cast<size_t>( i ) < there->size() && ( *there )[static_cast<size_t>( i )] != 0 );
}

/**
 * @brief Whether a folder holds the library's audio.
 * @param[in] dir  the folder
 * @return true when it has Textures or FieldRecordings in it
 */
bool holdsLibrary( const std::filesystem::path &dir )
{
    std::error_code ec;
    return std::filesystem::is_directory( dir / "Textures", ec ) ||
           std::filesystem::is_directory( dir / "FieldRecordings", ec );
}
}   // namespace

const char *const PaletteNames[NumPalettes] = {
    Palettes[0].m_name,  Palettes[1].m_name,  Palettes[2].m_name,  Palettes[3].m_name,  Palettes[4].m_name,
    Palettes[5].m_name,  Palettes[6].m_name,  Palettes[7].m_name,  Palettes[8].m_name,  Palettes[9].m_name,
    Palettes[10].m_name, Palettes[11].m_name, Palettes[12].m_name, Palettes[13].m_name, Palettes[14].m_name,
    Palettes[15].m_name, Palettes[16].m_name, Palettes[17].m_name, Palettes[18].m_name, Palettes[19].m_name,
    Palettes[20].m_name, Palettes[21].m_name, Palettes[22].m_name, Palettes[23].m_name,
};

int catalogSize()
{
    return NumCatalogClips;
}

const CatalogClip &catalogClip( int i )
{
    return CatalogClips[std::clamp( i, 0, NumCatalogClips - 1 )];
}

int catalogCategories()
{
    return NumCatalogCategories;
}

const char *catalogCategory( int i )
{
    return i >= 0 && i < NumCatalogCategories ? CatalogCategories[i] : "";
}

const char *catalogWorld( int i )
{
    return i >= 0 && i < NumCatalogWorlds ? CatalogWorlds[i] : "";
}

const char *catalogGesture( int i )
{
    return i >= 0 && i < NumCatalogGestures ? CatalogGestures[i] : "";
}

const char *catalogHarmony( int i )
{
    return i >= 0 && i < NumCatalogHarmonies ? CatalogHarmonies[i] : "";
}

std::vector<int> paletteCategories( int palette )
{
    const PaletteDef &p = Palettes[std::clamp( palette, 0, NumPalettes - 1 )];
    std::vector<int>  cats;
    if ( p.m_allKinds >= 0 )
    {
        for ( int c = 0; c < NumCatalogCategories; ++c )
        {
            const bool field = std::strncmp( CatalogCategories[c], "fr-", 3 ) == 0;
            if ( p.m_allKinds == 2 || ( p.m_allKinds == 1 ) == field ) cats.push_back( c );
        }
        return cats;
    }
    for ( const char *name : p.m_cats )
    {
        if ( name == nullptr ) break;
        if ( const int c = categoryByName( name ); c >= 0 ) cats.push_back( c );
    }
    return cats;
}

std::vector<char> clipsThere( const std::string &library )
{
    const auto small = []( std::string s )
    {
        for ( char &c : s ) c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
        return s;
    };
    std::unordered_set<std::string> files;
    for ( const char *folder : { "Textures", "FieldRecordings" } )
    {
        std::error_code ec;
        for ( std::filesystem::directory_iterator it( std::filesystem::path( library ) / folder, ec ), end; !ec && it != end;
              it.increment( ec ) )
        {
            std::string        name = std::string( folder ) + "/";
            const std::wstring file = it->path().filename().wstring();
            for ( const wchar_t c : file ) name += c < 128 ? static_cast<char>( c ) : '?';   // the catalogue's are ASCII
            files.insert( small( name ) );
        }
    }
    std::vector<char> there( static_cast<size_t>( NumCatalogClips ) );
    for ( int i = 0; i < NumCatalogClips; ++i )
        there[static_cast<size_t>( i )] = files.count( small( CatalogClips[i].m_rel ) ) != 0;
    return there;
}

std::vector<int> nearColourClips( int colour, int count, std::uint32_t seed, const std::vector<char> *there )
{
    std::vector<int> out;
    if ( colour <= 0 || colour >= NumNearColours || count <= 0 ) return out;
    const bool anyClip = colour == NumNearColours - 1;   // Radio: its voices are noise with a tone in it
    for ( int i = 0; i < NumCatalogClips; ++i )
        for ( const char *name : NearColours[colour - 1] )
            if ( name != nullptr && CatalogClips[i].m_category == categoryByName( name ) &&
                 ( anyClip || tonalClip( i ) ) && isThere( there, i ) )
                out.push_back( i );
    Rng rng;
    rng.seed( 0x4E3A2C01ull ^ ( static_cast<std::uint64_t>( seed ) * 0x9E3779B97F4A7C15ull ) ^
              static_cast<std::uint64_t>( colour ) << 32 );
    for ( size_t i = out.size(); i > 1; --i ) std::swap( out[i - 1], out[rng.next() % i] );
    if ( static_cast<int>( out.size() ) > count ) out.resize( static_cast<size_t>( count ) );
    return out;
}

std::vector<int> paletteClips( int palette, int count, std::uint32_t seed, const std::vector<char> *there )
{
    const std::vector<int>        cats = paletteCategories( palette );
    std::vector<std::vector<int>> byCat( cats.size() );
    for ( int i = 0; i < NumCatalogClips; ++i )
        for ( size_t k = 0; k < cats.size(); ++k )
            if ( CatalogClips[i].m_category == cats[k] && isThere( there, i ) ) byCat[k].push_back( i );
    Rng rng;
    rng.seed( 0x2D1AC00Bull ^ ( static_cast<std::uint64_t>( seed ) * 0x9E3779B97F4A7C15ull ) ^
              static_cast<std::uint64_t>( palette ) << 32 );
    auto shuffle = [&rng]( std::vector<int> &v )
    {
        for ( size_t i = v.size(); i > 1; --i ) std::swap( v[i - 1], v[rng.next() % i] );
    };
    for ( auto &v : byCat ) shuffle( v );
    std::vector<int> order( cats.size() );
    for ( size_t k = 0; k < order.size(); ++k ) order[k] = static_cast<int>( k );
    shuffle( order );
    std::vector<int> out;
    for ( size_t round = 0; static_cast<int>( out.size() ) < count; ++round )
    {
        bool any = false;
        for ( int k : order )
            if ( round < byCat[k].size() && static_cast<int>( out.size() ) < count )
            {
                out.push_back( byCat[k][round] );
                any = true;
            }
        if ( !any ) break;
    }
    // Phase 7.2: a tonal palette's clips at least 60 % tonal textures -- Deep Space and Ritual drew half of theirs from
    // field recordings, which the tonal voices then fitted to their notes by their noise. The tonal clips not drawn yet
    // come in the categories' order and take the places of the last other clips; the rest stays for the texture voices
    // and the drops.
    if ( !fieldPalette( std::clamp( palette, 0, NumPalettes - 1 ) ) )
    {
        const int need = static_cast<int>( std::ceil( TonalShare * static_cast<float>( out.size() ) ) );
        int       have = 0;
        for ( int i : out ) have += tonalClip( i ) ? 1 : 0;
        if ( have < need )
        {
            std::vector<std::vector<int>> spare( byCat.size() );
            for ( size_t k = 0; k < byCat.size(); ++k )
                for ( int i : byCat[k] )
                    if ( tonalClip( i ) && std::find( out.begin(), out.end(), i ) == out.end() )
                        spare[k].push_back( i );
            std::vector<int> extra;
            for ( size_t round = 0; have + static_cast<int>( extra.size() ) < need; ++round )
            {
                bool any = false;
                for ( int k : order )
                    if ( round < spare[k].size() && have + static_cast<int>( extra.size() ) < need )
                    {
                        extra.push_back( spare[k][round] );
                        any = true;
                    }
                if ( !any ) break;
            }
            size_t next = 0;
            for ( size_t i = out.size(); i-- > 0 && next < extra.size(); )
                if ( !tonalClip( out[i] ) ) out[i] = extra[next++];
        }
    }
    return out;
}

std::string findLibrary()
{
    for ( const char *env : { "ZODIACAL_LIBRARY", "AMBIENT_LIBRARY" } )
        if ( const char *v = std::getenv( env ); v != nullptr && *v && holdsLibrary( v ) ) return v;
    std::vector<std::filesystem::path> found;
    for ( const auto &place : libraryPlaces() )
        if ( holdsLibrary( place ) ) found.push_back( place );
    if ( found.empty() ) return {};
    // In more than one place, the starter on C: and the full library on another drive, say: the one with more in it.
    size_t best = 0, most = 0;
    for ( size_t i = 0; i < found.size() && found.size() > 1; ++i )
    {
        size_t n = 0;
        for ( const char *folder : { "Textures", "FieldRecordings" } )
        {
            std::error_code ec;
            for ( std::filesystem::directory_iterator it( found[i] / folder, ec ), end; !ec && it != end; it.increment( ec ) ) ++n;
        }
        if ( n > most )
        {
            most = n;
            best = i;
        }
    }
    try
    {
        return found[best].string();
    }
    catch ( const std::exception & )
    {   // a folder whose name the system's code page has no letters for: the files could not be opened by it either
        return {};
    }
}

}   // namespace granular
