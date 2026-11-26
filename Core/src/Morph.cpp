/**
 * @file Morph.cpp
 * @brief One sound becoming another (Morph.h).
 * @author Rene Weller
 */
#include "granular/Morph.h"

#include <algorithm>
#include <cmath>

namespace granular
{

namespace
{
/**
 * @brief Adds a row with a weight: merged into one alike (source, target, via), else appended.
 * @param[in,out] s       the sound
 * @param[in]     r       the row
 * @param[in]     weight  its weight
 * @param[in]     cap     rows the list may hold before the weakest is dropped
 */
void addRow( MorphState &s, const ModRow &r, float weight, int cap )
{
    const float depth = r.m_depth * weight;
    if ( std::fabs( depth ) < 1e-5f ) return;
    for ( int k = 0; k < s.m_rowCount; ++k )
    {
        ModRow &o = s.m_rows[k];
        if ( o.m_source == r.m_source && o.m_target == r.m_target && o.m_via == r.m_via )
        {
            o.m_depth += depth;
            return;
        }
    }
    ModRow n = r;
    n.m_depth = depth;
    if ( s.m_rowCount < cap )
    {
        s.m_rows[s.m_rowCount++] = n;
        return;
    }
    // full: the weakest row makes room, if it is weaker than the new one
    int weakest = 0;
    for ( int k = 1; k < s.m_rowCount; ++k )
        if ( std::fabs( s.m_rows[k].m_depth ) < std::fabs( s.m_rows[weakest].m_depth ) ) weakest = k;
    if ( std::fabs( s.m_rows[weakest].m_depth ) < std::fabs( depth ) ) s.m_rows[weakest] = n;
}
}   // namespace

void MorphState::set( const ParamValues &v, const ModRow *r, int count )
{
    m_values = v;
    m_rowCount = 0;
    for ( int i = 0; i < count; ++i )
        if ( r[i].m_source != ModSourceE::OFF && r[i].m_target >= 0 && r[i].m_depth != 0.0f )
            addRow( *this, r[i], 1.0f, MorphRows );
}

void MorphState::set( const ParamValues &v, const std::string &modText )
{
    ModRow    rows[MorphRows];
    const int n = modRowsFromText( modText, rows, MorphRows );
    set( v, rows, n );
}

std::string MorphState::modText() const
{
    return modRowsToText( m_rows, m_rowCount );
}

int blendRows( const ModRow *a, int na, const ModRow *b, int nb, float w, ModRow *out, int cap )
{
    MorphState s;
    cap = std::clamp( cap, 0, MorphRows );
    for ( int k = 0; k < na; ++k )
        if ( a[k].m_source != ModSourceE::OFF && a[k].m_target >= 0 ) addRow( s, a[k], 1.0f - w, cap );
    for ( int k = 0; k < nb; ++k )
        if ( b[k].m_source != ModSourceE::OFF && b[k].m_target >= 0 ) addRow( s, b[k], w, cap );
    for ( int k = 0; k < s.m_rowCount; ++k ) out[k] = s.m_rows[k];
    for ( int k = s.m_rowCount; k < cap; ++k ) out[k] = ModRow{};
    return s.m_rowCount;
}

float morphValue( ParamIdE id, float a, float b, float w )
{
    if ( !morphGlides( id ) ) return w < 0.5f ? a : b;
    const float na = paramToNorm( id, a ), nb = paramToNorm( id, b );
    const float v = paramFromNorm( id, na + ( nb - na ) * w );
    return paramDesc( id ).m_integer ? std::round( v ) : v;
}

void blendMorph( const MorphState &a, const MorphState &b, float w, MorphState &out )
{
    w = std::clamp( w, 0.0f, 1.0f );
    for ( int i = 0; i < NumParams; ++i )
    {
        const auto id = static_cast<ParamIdE>( i );
        out.m_values.m_v[i] = morphValue( id, a.m_values.m_v[i], b.m_values.m_v[i], w );
    }
    // the corpus as one, from the heavier side
    const MorphState &heavy = w < 0.5f ? a : b;
    for ( ParamIdE id : { ParamIdE::PALETTE, ParamIdE::PALETTE_CLIPS, ParamIdE::PALETTE_SEED, ParamIdE::NEAR_COLOUR } )
        out.m_values[id] = heavy.m_values[id];
    out.m_rowCount = 0;
    for ( int k = 0; k < a.m_rowCount; ++k ) addRow( out, a.m_rows[k], 1.0f - w, MorphRows );
    for ( int k = 0; k < b.m_rowCount; ++k ) addRow( out, b.m_rows[k], w, MorphRows );
}

}   // namespace granular
