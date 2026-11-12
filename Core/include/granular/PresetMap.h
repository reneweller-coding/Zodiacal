/**
 * @file PresetMap.h
 * @brief The preset map (12.11.2026, after Empyrean's and Noctuary's): every factory preset a point on a square --
 *        across dark to bright, up still to moving, as they were measured (Tools/presets/make_map.py lays it out) --
 *        and a cursor anywhere on it that blends the presets around it, weighted by a Gaussian of the distance whose
 *        width is the radius in the spacing of the presets there.
 *
 * On a preset's point the blend is that preset; between points it is a sound that was never saved. The blend is made
 * with the morph's rules (Morph.h) -- the numbers in their own domains, the choices and the corpus from the heavier
 * side, the matrices weighted -- one neighbour after another, so the weights come out as a weighted mean.
 * @author Rene Weller
 */
#pragma once

#include "granular/Morph.h"

#include <unordered_map>

namespace granular
{

/**
 * @brief A factory preset's place on the map.
 * @param[in]  index  the preset (clamped)
 * @param[out] x      receives across, 0 .. 1 (dark to bright)
 * @param[out] y      receives up, 0 .. 1 (still to moving)
 */
void presetMapPosition( int index, float &x, float &y );

/** @return how many presets the map holds (the bank's, when the map was made for it) */
int presetMapSize();

/** @brief The presets around a place and their weights. */
struct MapNeighbours
{
    static constexpr int Max = 6;              ///< the closest presets that take part
    int                  m_count = 0;          ///< how many are valid
    int                  m_index[Max] = {};    ///< presets, closest first
    float                m_weight[Max] = {};   ///< normalised weights, the closest heaviest
    float                m_sigma = 0.0f;   ///< the Gaussian's width there, in map units (the radius times the spacing)
};

/**
 * @brief The presets closest to a place and their Gaussian weights. The Gaussian's width is the radius times the
 *        distance to the second nearest preset -- the spacing of the map there: the measured map is dense in its core
 *        and empty at its edges. Every weight is continuous in the place, so a cursor that moves never makes the sound
 *        jump: the weight the seventh nearest would have is taken off the six, and so are 2 % of the whole.
 * @param[in] x       across, 0 .. 1
 * @param[in] y       up, 0 .. 1
 * @param[in] radius  the Gaussian's width in the spacing of the presets there (0.1 .. 4)
 * @return the neighbours
 */
MapNeighbours mapNeighbours( float x, float y, float radius );

/**
 * @brief Blends the presets around a place into one sound (MorphState). Keeps every preset it has read, so moving the
 *        cursor costs only the blend. Not for the audio thread: reading a preset allocates.
 */
class MapBlender
{
public:
    /**
     * @brief The sound at a place on the map.
     * @param[in]  x       across
     * @param[in]  y       up
     * @param[in]  radius  the blend's width in the spacing of the presets there (0.1 .. 4)
     * @param[out] out     receives the blend
     * @param[out] around  receives the neighbours (may be null)
     */
    void blend( float x, float y, float radius, MorphState &out, MapNeighbours *around = nullptr );

    /**
     * @brief One preset as a sound.
     * @param[in] index  the preset
     * @return its state (kept)
     */
    const MorphState &state( int index );

private:
    std::unordered_map<int, MorphState> m_cache;   ///< the presets read so far
};

}   // namespace granular
