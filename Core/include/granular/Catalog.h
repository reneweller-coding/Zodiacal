/**
 * @file Catalog.h
 * @brief Noctuary's sample library as data (Catalog.inc, written by Tools/corpus/make_catalog.py) and the palettes:
 *        named sets of its categories that a preset draws its corpus from.
 *
 * A palette never names files. It names categories (singing-bowl, fr-rain-roof ...), and a seed and a count draw the
 * clips from them, the categories taken in turn so that a small corpus still holds all of them. The same palette, seed
 * and count always give the same clips, which is how a preset recalls its corpus on any machine with the library.
 * @author Rene Weller
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace granular
{

/** @brief One clip of the library, as the catalogue knows it. */
struct CatalogClip
{
    const char *m_rel;        ///< its path in the library ("Textures/bell-00012_C4.flac")
    int         m_kind;       ///< 0 a tonal texture, 1 a field recording
    int         m_category;   ///< index into catalogCategory()
    int         m_world;      ///< index into catalogWorld()
    int         m_gesture;    ///< index into catalogGesture()
    int         m_harmony;    ///< index into catalogHarmony()
    int         m_midi;       ///< the note it was made at, -1 none (field recordings)
    float       m_rmsDb;      ///< its RMS, dB (clip_tonality.py)
    float       m_centroid;   ///< its spectral centroid, Hz
    float       m_flat;       ///< its spectral flatness, 0 .. 1
    float       m_harm;       ///< its harmonicity, 0 .. 1
};

/** @return how many clips the catalogue holds */
int catalogSize();
/**
 * @brief A clip of the catalogue.
 * @param[in] i  0 .. catalogSize() - 1
 * @return the clip
 */
const CatalogClip &catalogClip( int i );
/** @return how many categories there are */
int catalogCategories();
/**
 * @brief A category's name.
 * @param[in] i  the category
 * @return its name ("bell", "fr-rain-roof" ...)
 */
const char *catalogCategory( int i );
/**
 * @brief A world's name.
 * @param[in] i  the world
 * @return its name ("dark", "luminous" ...)
 */
const char *catalogWorld( int i );
/**
 * @brief A gesture's name.
 * @param[in] i  the gesture
 * @return its name ("struck", "swell" ...)
 */
const char *catalogGesture( int i );
/**
 * @brief A harmony's name.
 * @param[in] i  the harmony
 * @return its name ("single note", "maj7", "Dorian" ...)
 */
const char *catalogHarmony( int i );

constexpr int NumPalettes = 24;                   ///< the palettes
extern const char *const PaletteNames[NumPalettes];   ///< their names, as the panel shows them

/**
 * @brief The clips a palette draws for a corpus.
 * @param[in] palette  0 .. NumPalettes - 1
 * @param[in] count    how many clips at most
 * @param[in] seed     which of them
 * @param[in] there    per clip of the catalogue whether it is on the disk (clipsThere; null: all are). Drawn is from
 *                     those that are; with the whole library the draw is the same as without the list
 * @return indices into the catalogue, in the order drawn; fewer than asked when there are no more
 */
std::vector<int> paletteClips( int palette, int count, std::uint32_t seed, const std::vector<char> *there = nullptr );
/**
 * @brief The clips of a near events' colour (26.11.2026): its categories' tonal clips (Radio's all), drawn by seed.
 * @param[in] colour  1 .. NumNearColours - 1 (NearColourNames); 0 has none: the palette's own
 * @param[in] count   how many at most
 * @param[in] seed    the draw
 * @param[in] there   per clip of the catalogue whether it is on the disk, as paletteClips()
 * @return indices into the catalogue
 */
std::vector<int> nearColourClips( int colour, int count, std::uint32_t seed, const std::vector<char> *there = nullptr );
/**
 * @brief Which clips of the catalogue a library holds (25.12.2026: a smaller edition has a few hundred of the 8,328, and
 *        a draw from all of them was nearly empty): its Textures and FieldRecordings listed once each, no file touched.
 * @param[in] library  the library's folder
 * @return per clip of the catalogue 1 when its file is there, 0 when not
 */
std::vector<char> clipsThere( const std::string &library );

/**
 * @brief The categories a palette draws from.
 * @param[in] palette  0 .. NumPalettes - 1
 * @return the categories' indices
 */
std::vector<int> paletteCategories( int palette );

/**
 * @brief Where Noctuary's library is: $ZODIACAL_LIBRARY or $AMBIENT_LIBRARY when it holds Textures or FieldRecordings;
 *        else the folder chosen in Noctuary or its setup (LibraryFolder.h), Documents/Noctuary, ProgramData/Noctuary or
 *        LocalAppData/Noctuary, whichever holds the most.
 * @return the folder, empty when the library is nowhere
 */
std::string findLibrary();

}   // namespace granular
