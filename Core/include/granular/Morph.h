/**
 * @file Morph.h
 * @brief One sound becoming another, and a sound blended from several (12.11.2026, after Empyrean's Morph.h): every
 *        number in its own (skewed) domain, the choices from the heavier side, the matrix as weighted rows.
 *
 * What Empyrean glides partial by partial, a granular instrument glides grain by grain: the numbers move in each
 * parameter's own domain (paramToNorm, so a density travels in its log-like skew and not linearly through the
 * thousands), and a choice -- a scale, a root, an LFO's shape, the conductor's mode -- changes at the middle. A
 * corpus cannot be blended -- a palette is the recordings it holds --, so the palette, its clips and its draw come as
 * one from the heavier side; the engine fades the grains from the old corpus into the new one over the glide
 * (Engine::beginGlide: every grain born chooses the new corpus with the glide's share).
 *
 * The matrix is a list of weighted rows: a blend takes every row of both sounds with its depth times the sound's
 * weight, rows alike (source, target, via) merged, and past MorphRows the weakest dropped. Every sound shares the
 * one set of modulators (their rates and shapes are parameters, and blend as those do).
 * @author Rene Weller
 */
#pragma once

#include "granular/Modulation.h"
#include "granular/Params.h"

#include <string>

namespace granular
{

constexpr int MorphRows = 64;   ///< weighted matrix rows a sound can hold (the engine's matrix holds as many)

/** @brief A sound: every parameter and the weighted rows of its matrix. */
struct MorphState
{
    ParamValues m_values;            ///< every parameter, in its own units
    int         m_rowCount = 0;      ///< rows in use
    ModRow      m_rows[MorphRows];   ///< the matrix, each depth already weighted

    /**
     * @brief Takes parameters and plain rows as they stand.
     * @param[in] v      the values
     * @param[in] r      the rows (rows with no source, no target or no depth are left out)
     * @param[in] count  how many
     */
    void set( const ParamValues &v, const ModRow *r, int count );

    /**
     * @brief Takes a preset's values and matrix text.
     * @param[in] v        the values
     * @param[in] modText  the matrix as modRowsToText writes it
     */
    void set( const ParamValues &v, const std::string &modText );

    /** @return the rows as text (up to MorphRows of them) */
    std::string modText() const;
};

/**
 * @param[in] id  a parameter
 * @return whether it names the corpus (palette, clips, draw, the near colour): those change together, never blended
 */
inline bool isCorpusParam( ParamIdE id )
{
    return id == ParamIdE::PALETTE || id == ParamIdE::PALETTE_CLIPS || id == ParamIdE::PALETTE_SEED ||
           id == ParamIdE::NEAR_COLOUR;
}

/**
 * @param[in] id  a parameter
 * @return whether it glides as a number (a float, whole numbers included, not a choice or a switch)
 */
inline bool morphGlides( ParamIdE id )
{
    return paramDesc( id ).m_kind == ParamKindE::FLOAT && !isCorpusParam( id );
}

/**
 * @brief A value between two, by the morph's rules: a number in its own domain (rounded when it takes whole numbers),
 *        anything else from the heavier side.
 * @param[in] id  the parameter
 * @param[in] a   its value at 0
 * @param[in] b   its value at 1
 * @param[in] w   0 .. 1
 * @return the value at w
 */
float morphValue( ParamIdE id, float a, float b, float w );

/**
 * @brief The sound at a point between two: the rules of the file comment.
 * @param[in]  a    the sound at 0
 * @param[in]  b    the sound at 1
 * @param[in]  w    0 .. 1 (clamped)
 * @param[out] out  receives the blend; must not be a or b
 */
void blendMorph( const MorphState &a, const MorphState &b, float w, MorphState &out );

/**
 * @brief Two matrices weighted into one: every row of the first times 1 - w, of the second times w, rows alike merged,
 *        past cap the weakest dropped.
 * @param[in]  a    the first's rows
 * @param[in]  na   how many
 * @param[in]  b    the second's rows
 * @param[in]  nb   how many
 * @param[in]  w    0 .. 1
 * @param[out] out  receives the rows; must not be a or b
 * @param[in]  cap  rows out holds
 * @return how many rows out has
 */
int blendRows( const ModRow *a, int na, const ModRow *b, int nb, float w, ModRow *out, int cap );

/**
 * @brief The glide's shape over time: smoothstep, so a glide leaves and arrives gently.
 * @param[in] t  0 .. 1 of the glide's time
 * @return 0 .. 1 of the way
 */
inline float morphCurve( float t )
{
    const float x = t < 0.0f ? 0.0f : ( t > 1.0f ? 1.0f : t );
    return x * x * ( 3.0f - 2.0f * x );
}

}   // namespace granular
