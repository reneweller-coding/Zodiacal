/**
 * @file Presets.cpp
 * @brief The factory bank and the values' text form (Presets.h).
 * @author Rene Weller
 */
#include "granular/Presets.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace granular
{
namespace
{
#include "Presets.inc"
}   // namespace

int numPresets()
{
    return NumFactoryPresets;
}

const FactoryPreset &factoryPreset( int i )
{
    return FactoryPresets[std::clamp( i, 0, NumFactoryPresets - 1 )];
}

bool presetValues( int i, ParamValues &out )
{
    if ( i < 0 || i >= NumFactoryPresets ) return false;
    out = ParamValues();
    parseValues( FactoryPresets[i].m_values, out );
    return true;
}

int findPreset( const std::string &name )
{
    auto lower = []( std::string s )
    {
        for ( char &c : s ) c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
        return s;
    };
    const std::string want = lower( name );
    for ( int i = 0; i < NumFactoryPresets; ++i )
        if ( lower( FactoryPresets[i].m_name ) == want ) return i;
    return -1;
}

int parseValues( const std::string &text, ParamValues &out )
{
    int    known = 0;
    size_t at = 0;
    while ( at < text.size() )
    {
        size_t end = text.find( ';', at );
        if ( end == std::string::npos ) end = text.size();
        const std::string item = text.substr( at, end - at );
        at = end + 1;
        const size_t eq = item.find( '=' );
        if ( eq == std::string::npos ) continue;
        std::string key = item.substr( 0, eq );
        key.erase( std::remove_if( key.begin(), key.end(), []( unsigned char c ) { return std::isspace( c ); } ), key.end() );
        const ParamIdE id = paramByKey( key.c_str() );
        if ( id == ParamIdE::COUNT ) continue;
        out[id] = clampParam( id, static_cast<float>( std::atof( item.c_str() + eq + 1 ) ) );
        ++known;
    }
    return known;
}

std::string formatValues( const ParamValues &v )
{
    std::string s;
    char        buf[64];
    for ( int i = 0; i < NumParams; ++i )
    {
        std::snprintf( buf, sizeof( buf ), "%s=%.6g;", paramDesc( static_cast<ParamIdE>( i ) ).m_key, v.m_v[i] );
        s += buf;
    }
    return s;
}

}   // namespace granular
