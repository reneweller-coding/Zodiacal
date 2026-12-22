/**
 * @file Blur.cpp
 * @brief Fft, RealFft and the Nebula (copied from Noctuary `Core/src/Cosmos.cpp`, 13.11.2026; namespace granular).
 * @author Rene Weller
 */
#include "granular/Blur.h"
#include "granular/Simd.h"
#include <algorithm>
#include <cmath>

namespace granular
{

// ---------------------------------------------------------------- Fft

Fft::Fft( int n ) : m_n( n )
{
    // Each stage's turns stand in a row of their own: the stage of half length h reads h .. 2h - 1. They are the same
    // numbers one table of n/2 read with a stride would give.
    m_cos.resize( static_cast<size_t>( std::max( n, 2 ) ) );
    m_sin.resize( static_cast<size_t>( std::max( n, 2 ) ) );
    for ( int h = 1; h < n; h <<= 1 )
        for ( int k = 0; k < h; ++k )
        {
            const int i = k * ( n / ( 2 * h ) );
            m_cos[static_cast<size_t>( h + k )] = std::cos( TwoPi * i / n );
            m_sin[static_cast<size_t>( h + k )] = std::sin( TwoPi * i / n );
        }
    int bits = 0;
    while ( ( 1 << bits ) < n ) ++bits;
    for ( int i = 0; i < n; ++i )
    {
        int r = 0;
        for ( int b = 0; b < bits; ++b )
            if ( i & ( 1 << b ) ) r |= 1 << ( bits - 1 - b );
        if ( r > i )
        {
            m_swap.push_back( i );
            m_swap.push_back( r );
        }
    }
}

namespace
{
/**
 * @brief One stage of radix-2 butterflies, the plain loop.
 * @param[in,out] re   the real parts
 * @param[in,out] im   the imaginary parts
 * @param[in]     n    the transform length
 * @param[in]     h    half the stage's length
 * @param[in]     c    the stage's cosines, h of them
 * @param[in]     s    its sines
 * @param[in]     dir  1 for the inverse, -1 for the forward transform
 */
void fftStage( float *re, float *im, int n, int h, const float *c, const float *s, float dir )
{
    for ( int start = 0; start < n; start += 2 * h )
    {
        float *ra = re + start, *ia = im + start, *rb = ra + h, *ib = ia + h;
        for ( int k = 0; k < h; ++k )
        {
            const float w = dir * s[k];
            const float tr = rb[k] * c[k] - ib[k] * w;
            const float ti = rb[k] * w + ib[k] * c[k];
            rb[k] = ra[k] - tr;
            ib[k] = ia[k] - ti;
            ra[k] += tr;
            ia[k] += ti;
        }
    }
}

#if GRANULAR_HAS_AVX
/**
 * @brief A butterfly of eight lanes: b is turned by the twiddle, then a and b become their sum and difference.
 * @param[in,out] ra  the first real parts
 * @param[in,out] ia  the first imaginary parts
 * @param[in,out] rb  the second real parts
 * @param[in,out] ib  the second imaginary parts
 * @param[in]     c   the cosines
 * @param[in]     s   the sines, with the direction's sign
 */
inline void fftTurn( __m256 &ra, __m256 &ia, __m256 &rb, __m256 &ib, __m256 c, __m256 s )
{
    const __m256 tr = _mm256_sub_ps( _mm256_mul_ps( rb, c ), _mm256_mul_ps( ib, s ) );
    const __m256 ti = _mm256_add_ps( _mm256_mul_ps( rb, s ), _mm256_mul_ps( ib, c ) );
    rb = _mm256_sub_ps( ra, tr );
    ib = _mm256_sub_ps( ia, ti );
    ra = _mm256_add_ps( ra, tr );
    ia = _mm256_add_ps( ia, ti );
}
#endif
}   // namespace

void Fft::transform( float *re, float *im, bool inverse ) const
{
    for ( size_t p = 0; p < m_swap.size(); p += 2 )
    {
        const int i = m_swap[p], j = m_swap[p + 1];
        std::swap( re[i], re[j] );
        std::swap( im[i], im[j] );
    }
    const float *cs = m_cos.data(), *sn = m_sin.data();
    const float  dir = inverse ? 1.0f : -1.0f;
    int          h = 1;
#if GRANULAR_HAS_AVX
    if ( m_n >= 8 )
    {
        const __m256       flip = _mm256_set1_ps( inverse ? 0.0f : -0.0f );
        const FftFirstThree first( cs, sn, inverse ? 1.0f : -1.0f );
        for ( int i = 0; i < m_n; i += 8 ) first.run( re + i, im + i );
        h = 8;
        // Two stages in one pass: the array is walked half as often, which is what a long transform waits for.
        for ( ; 4 * h <= m_n; h *= 4 )
        {
            const float *ca = cs + h, *sa = sn + h, *cb = cs + 2 * h, *sb = sn + 2 * h;
            for ( int start = 0; start < m_n; start += 4 * h )
            {
                float *r0 = re + start, *r1 = r0 + h, *r2 = r1 + h, *r3 = r2 + h;
                float *i0 = im + start, *i1 = i0 + h, *i2 = i1 + h, *i3 = i2 + h;
                for ( int k = 0; k < h; k += 8 )
                {
                    __m256 x0 = _mm256_loadu_ps( r0 + k ), y0 = _mm256_loadu_ps( i0 + k );
                    __m256 x1 = _mm256_loadu_ps( r1 + k ), y1 = _mm256_loadu_ps( i1 + k );
                    __m256 x2 = _mm256_loadu_ps( r2 + k ), y2 = _mm256_loadu_ps( i2 + k );
                    __m256 x3 = _mm256_loadu_ps( r3 + k ), y3 = _mm256_loadu_ps( i3 + k );
                    const __m256 ck = _mm256_loadu_ps( ca + k ), sk = _mm256_xor_ps( _mm256_loadu_ps( sa + k ), flip );
                    fftTurn( x0, y0, x1, y1, ck, sk );
                    fftTurn( x2, y2, x3, y3, ck, sk );
                    fftTurn( x0, y0, x2, y2, _mm256_loadu_ps( cb + k ), _mm256_xor_ps( _mm256_loadu_ps( sb + k ), flip ) );
                    fftTurn( x1, y1, x3, y3, _mm256_loadu_ps( cb + h + k ),
                             _mm256_xor_ps( _mm256_loadu_ps( sb + h + k ), flip ) );
                    _mm256_storeu_ps( r0 + k, x0 );
                    _mm256_storeu_ps( i0 + k, y0 );
                    _mm256_storeu_ps( r1 + k, x1 );
                    _mm256_storeu_ps( i1 + k, y1 );
                    _mm256_storeu_ps( r2 + k, x2 );
                    _mm256_storeu_ps( i2 + k, y2 );
                    _mm256_storeu_ps( r3 + k, x3 );
                    _mm256_storeu_ps( i3 + k, y3 );
                }
            }
        }
        for ( ; h < m_n; h *= 2 )
        {   // the odd one out
            const float *ca = cs + h, *sa = sn + h;
            for ( int start = 0; start < m_n; start += 2 * h )
                for ( int k = start; k < start + h; k += 8 )
                {
                    __m256 x0 = _mm256_loadu_ps( re + k ), y0 = _mm256_loadu_ps( im + k );
                    __m256 x1 = _mm256_loadu_ps( re + h + k ), y1 = _mm256_loadu_ps( im + h + k );
                    fftTurn( x0, y0, x1, y1, _mm256_loadu_ps( ca + k - start ),
                             _mm256_xor_ps( _mm256_loadu_ps( sa + k - start ), flip ) );
                    _mm256_storeu_ps( re + k, x0 );
                    _mm256_storeu_ps( im + k, y0 );
                    _mm256_storeu_ps( re + h + k, x1 );
                    _mm256_storeu_ps( im + h + k, y1 );
                }
        }
    }
#endif
    for ( ; h < m_n; h <<= 1 ) fftStage( re, im, m_n, h, cs + h, sn + h, dir );
    if ( inverse )
    {
        const float inv = 1.0f / static_cast<float>( m_n );
        for ( int i = 0; i < m_n; ++i ) re[i] *= inv;
        for ( int i = 0; i < m_n; ++i ) im[i] *= inv;
    }
}

// ---------------------------------------------------------------- RealFft

#if GRANULAR_HAS_AVX
namespace
{
/**
 * @brief The eight lanes in the opposite order: a bin's mirror runs downwards.
 * @param[in] v  eight lanes
 * @return the same, last first
 */
inline __m256 backwards( __m256 v )
{
    return _mm256_permutevar8x32_ps( v, _mm256_setr_epi32( 7, 6, 5, 4, 3, 2, 1, 0 ) );
}
}   // namespace
#endif

RealFft::RealFft( int n ) : m_n( n ), m_half( n / 2 )
{
    const int m = n / 2;
    m_tc.resize( static_cast<size_t>( m + 1 ) );
    m_ts.resize( static_cast<size_t>( m + 1 ) );
    for ( int k = 0; k <= m; ++k )
    {
        m_tc[static_cast<size_t>( k )] = static_cast<float>( std::cos( TwoPi * k / n ) );
        m_ts[static_cast<size_t>( k )] = static_cast<float>( std::sin( TwoPi * k / n ) );
    }
    m_work.assign( static_cast<size_t>( m ), 0.0f );
}

void RealFft::forward( const float *x, float *re, float *im ) const
{
    const int m = m_n / 2;
    // The pairs, read forward so that writing re[k] cannot reach a sample not yet taken: it wants
    // x[2k] and x[2k+1], and 2k >= k.
    int p = 0;
#if GRANULAR_HAS_AVX
    for ( ; p + 8 <= m; p += 8 )
    {
        const __m256 u = _mm256_loadu_ps( x + 2 * p ), v = _mm256_loadu_ps( x + 2 * p + 8 );
        const __m256 lo = _mm256_permute2f128_ps( u, v, 0x20 ), hi = _mm256_permute2f128_ps( u, v, 0x31 );
        _mm256_storeu_ps( re + p, _mm256_shuffle_ps( lo, hi, 0x88 ) );
        _mm256_storeu_ps( im + p, _mm256_shuffle_ps( lo, hi, 0xdd ) );
    }
#endif
    for ( int k = p; k < m; ++k )
    {
        const float a = x[2 * k], b = x[2 * k + 1];
        re[k] = a;
        im[k] = b;
    }
    m_half.transform( re, im, false );
    // Apart again. k and m-k are done together because each needs the other's value, so the loop
    // runs to m/2 and the two ends are written in one step; the middle bin (k = m/2, where k and
    // m-k are the same bin) and the two ends fall out of the same formula.
    const float z0r = re[0], z0i = im[0];
    int         q = 1;
#if GRANULAR_HAS_AVX
    const __m256 half = _mm256_set1_ps( 0.5f ), minusHalf = _mm256_set1_ps( -0.5f ), minus = _mm256_set1_ps( -0.0f );
    for ( ; q + 7 < m - q - 7; q += 8 )
    {   // the loop below, eight pairs at a time, as long as the two runs do not meet
        const int    j = m - q - 7;
        const __m256 akr = _mm256_loadu_ps( re + q ), aki = _mm256_loadu_ps( im + q );
        const __m256 bkr = backwards( _mm256_loadu_ps( re + j ) ), bki = backwards( _mm256_loadu_ps( im + j ) );
        const __m256 er = _mm256_mul_ps( half, _mm256_add_ps( akr, bkr ) ), ei = _mm256_mul_ps( half, _mm256_sub_ps( aki, bki ) );
        const __m256 fr = _mm256_mul_ps( half, _mm256_add_ps( aki, bki ) ),
                     fi = _mm256_mul_ps( minusHalf, _mm256_sub_ps( akr, bkr ) );
        const __m256 wc = _mm256_loadu_ps( m_tc.data() + q ), ws = _mm256_xor_ps( _mm256_loadu_ps( m_ts.data() + q ), minus );
        const __m256 tr = _mm256_sub_ps( _mm256_mul_ps( fr, wc ), _mm256_mul_ps( fi, ws ) );
        const __m256 ti = _mm256_add_ps( _mm256_mul_ps( fr, ws ), _mm256_mul_ps( fi, wc ) );
        _mm256_storeu_ps( re + q, _mm256_add_ps( er, tr ) );
        _mm256_storeu_ps( im + q, _mm256_add_ps( ei, ti ) );
        _mm256_storeu_ps( re + j, backwards( _mm256_sub_ps( er, tr ) ) );
        _mm256_storeu_ps( im + j, backwards( _mm256_sub_ps( ti, ei ) ) );
    }
#endif
    for ( int k = q; k <= m / 2; ++k )
    {
        const int   j = m - k;
        const float akr = re[k], aki = im[k], bkr = re[j], bki = im[j];
        // Fe = (Z[k] + conj(Z[m-k])) / 2,  Fo = -i (Z[k] - conj(Z[m-k])) / 2
        const float er = 0.5f * ( akr + bkr ), ei = 0.5f * ( aki - bki );
        const float or_ = 0.5f * ( aki + bki ), oi = -0.5f * ( akr - bkr );
        const float wc = m_tc[static_cast<size_t>( k )], ws = -m_ts[static_cast<size_t>( k )];   // e^(-2 pi i k / n)
        // X[k] = Fe + W * Fo
        const float xr = er + ( or_ * wc - oi * ws ), xi = ei + ( or_ * ws + oi * wc );
        // X[m-k] is the same with W at m-k, which is the conjugate of the rotation at k reflected:
        // e^(-2 pi i (m-k) / n) = -conj(e^(-2 pi i k / n)). Fe and Fo at m-k are the conjugates.
        const float er2 = er, ei2 = -ei, or2 = or_, oi2 = -oi;
        const float wc2 = -wc, ws2 = ws;
        const float yr = er2 + ( or2 * wc2 - oi2 * ws2 ), yi = ei2 + ( or2 * ws2 + oi2 * wc2 );
        re[k] = xr;
        im[k] = xi;
        re[j] = yr;
        im[j] = yi;
    }
    // The ends: X[0] and X[n/2] are both real, and both come out of Z[0] alone.
    re[0] = z0r + z0i;
    im[0] = 0.0f;
    re[m] = z0r - z0i;
    im[m] = 0.0f;
    // The conjugate mirror, so the array reads like the one Fft leaves behind.
    q = 1;
#if GRANULAR_HAS_AVX
    for ( ; q + 8 <= m; q += 8 )
    {
        _mm256_storeu_ps( re + m_n - q - 7, backwards( _mm256_loadu_ps( re + q ) ) );
        _mm256_storeu_ps( im + m_n - q - 7, _mm256_xor_ps( minus, backwards( _mm256_loadu_ps( im + q ) ) ) );
    }
#endif
    for ( int k = q; k < m; ++k )
    {
        re[m_n - k] = re[k];
        im[m_n - k] = -im[k];
    }
}

void RealFft::inverse( const float *re, const float *im, float *x, float *scratch ) const
{
    const int m = m_n / 2;
    // Z's real parts go into x[0 .. m-1] and its imaginary parts into the scratch half, which is
    // what lets x be the caller's own `re` array: every write at k or m-k lands on a bin this
    // step has already read.
    float      *zi = scratch;
    const float x0 = re[0], xm = re[m];
    const float midR = re[m / 2], midI = im[m / 2];
    int         q = 1;
#if GRANULAR_HAS_AVX
    const __m256 half = _mm256_set1_ps( 0.5f );
    for ( ; q + 7 < m - q - 7; q += 8 )
    {
        const int    j = m - q - 7;
        const __m256 akr = _mm256_loadu_ps( re + q ), aki = _mm256_loadu_ps( im + q );
        const __m256 bkr = backwards( _mm256_loadu_ps( re + j ) ), bki = backwards( _mm256_loadu_ps( im + j ) );
        const __m256 er = _mm256_mul_ps( half, _mm256_add_ps( akr, bkr ) ), ei = _mm256_mul_ps( half, _mm256_sub_ps( aki, bki ) );
        const __m256 dr = _mm256_mul_ps( half, _mm256_sub_ps( akr, bkr ) ), di = _mm256_mul_ps( half, _mm256_add_ps( aki, bki ) );
        const __m256 wc = _mm256_loadu_ps( m_tc.data() + q ), ws = _mm256_loadu_ps( m_ts.data() + q );
        const __m256 fr = _mm256_sub_ps( _mm256_mul_ps( dr, wc ), _mm256_mul_ps( di, ws ) );
        const __m256 fi = _mm256_add_ps( _mm256_mul_ps( dr, ws ), _mm256_mul_ps( di, wc ) );
        _mm256_storeu_ps( x + q, _mm256_sub_ps( er, fi ) );
        _mm256_storeu_ps( zi + q, _mm256_add_ps( ei, fr ) );
        _mm256_storeu_ps( x + j, backwards( _mm256_add_ps( er, fi ) ) );
        _mm256_storeu_ps( zi + j, backwards( _mm256_sub_ps( fr, ei ) ) );
    }
#endif
    for ( int k = q; k < m - k; ++k )
    {
        const int   j = m - k;
        const float akr = re[k], aki = im[k], bkr = re[j], bki = im[j];
        // Fe = (X[k] + conj(X[m-k])) / 2
        const float er = 0.5f * ( akr + bkr ), ei = 0.5f * ( aki - bki );
        // Fo = (X[k] - conj(X[m-k])) / 2 * e^(+2 pi i k / n), undoing the rotation the forward put on
        const float dr = 0.5f * ( akr - bkr ), di = 0.5f * ( aki + bki );
        const float wc = m_tc[static_cast<size_t>( k )], ws = m_ts[static_cast<size_t>( k )];
        const float fr = dr * wc - di * ws, fi = dr * ws + di * wc;
        // Z[k] = Fe + i Fo,  Z[m-k] = conj(Fe) + i conj(Fo)
        x[k] = er - fi;
        zi[k] = ei + fr;
        x[j] = er + fi;
        zi[j] = fr - ei;
    }
    // Z[0], out of the two bins that are real: X[0] = Re Z0 + Im Z0, X[n/2] = Re Z0 - Im Z0.
    x[0] = 0.5f * ( x0 + xm );
    zi[0] = 0.5f * ( x0 - xm );
    // The middle bin, where k and m-k are the same one and the pair above would write it twice:
    // the forward leaves X[m/2] = conj(Z[m/2]), so this is its own inverse.
    if ( m > 1 && ( m & 1 ) == 0 )
    {
        const int k = m / 2;
        x[k] = midR;
        zi[k] = -midI;
    }
    m_half.transform( x, zi, true );
    // z[k] -> x[2k], x[2k+1], backward: the write at 2k is past every x[k'] with k' < k still to
    // be read, and the imaginary parts come from the scratch, which nothing here writes.
    int top = m;
#if GRANULAR_HAS_AVX
    for ( ; top >= 8; top -= 8 )
    {
        const __m256 a = _mm256_loadu_ps( x + top - 8 ), b = _mm256_loadu_ps( zi + top - 8 );
        const __m256 lo = _mm256_unpacklo_ps( a, b ), hi = _mm256_unpackhi_ps( a, b );
        _mm256_storeu_ps( x + 2 * top - 16, _mm256_permute2f128_ps( lo, hi, 0x20 ) );
        _mm256_storeu_ps( x + 2 * top - 8, _mm256_permute2f128_ps( lo, hi, 0x31 ) );
    }
#endif
    for ( int k = top - 1; k >= 0; --k )
    {
        const float a = x[k];
        x[2 * k] = a;
        x[2 * k + 1] = zi[k];
    }
}

// ---------------------------------------------------------------- Nebula

void Nebula::prepare( double, uint64_t seed )
{
    m_window.resize( N );
    for ( int i = 0; i < N; ++i ) m_window[static_cast<size_t>( i )] = 0.5f - 0.5f * std::cos( TwoPi * i / N );
    Rng r;
    r.seed( seed );
    for ( auto &c : m_ch )
    {
        c.m_in.assign( N, 0.0f );
        c.m_out.assign( 2 * N, 0.0f );
        c.m_mag.assign( N / 2 + 1, 0.0f );
        c.m_re.assign( N, 0.0f );
        c.m_im.assign( N, 0.0f );
        c.m_inPos = 0;
        c.m_outPos = 0;
        c.m_rng.seed( r.fork() );
    }
    m_hopCounter = 0;
}

void Nebula::set( float smear )
{
    const float s = clampv( smear, 0.0f, 1.0f );
    // The floor matters. Without it, Smear = 1 gives alpha = 0 exactly, the magnitude smoother
    // never updates, every bin stays at the zero it started from, and the Nebula falls silent --
    // so the top of the knob was not "the smoothest setting" but "off", with nothing to say so.
    // At 2e-4 and this hop rate the time constant is minutes, which is what the top of a smear
    // control should be. Found by rendering the preset bank: one preset out of 257 sat exactly
    // on that corner and measured as the carrier, untouched.
    m_alpha = std::max( ( 1.0f - s ) * ( 1.0f - s ), 2.0e-4f );
}

void scatterPhases( const float *mag, float *re, float *im, int count, Rng &rng )
{
    int k = 0;
#if GRANULAR_HAS_AVX
    // The phases are drawn one after another, the rest goes by eights. A phase is a whole number of 2^-24, so a quarter
    // turn on and the place in the table are exact in single precision: the numbers are sin01()'s.
    const float *table = sineTable().m_v;
    const auto   sine = [table]( __m256 phase )
    {
        const __m256  x = _mm256_mul_ps( phase, _mm256_set1_ps( static_cast<float>( SineTable::N ) ) );
        const __m256i i = _mm256_cvttps_epi32( x );
        const __m256  f = _mm256_sub_ps( x, _mm256_cvtepi32_ps( i ) );
        const __m256  a = _mm256_i32gather_ps( table, i, 4 ), b = _mm256_i32gather_ps( table + 1, i, 4 );
        return _mm256_add_ps( a, _mm256_mul_ps( f, _mm256_sub_ps( b, a ) ) );
    };
    for ( ; k + 8 <= count; k += 8 )
    {
        alignas( 32 ) float draw[8];
        for ( float &d : draw ) d = rng.uniform();
        const __m256 ph = _mm256_load_ps( draw ), m = _mm256_loadu_ps( mag + k );
        const __m256 on = _mm256_add_ps( ph, _mm256_set1_ps( 0.25f ) );
        const __m256 over = _mm256_cmp_ps( ph, _mm256_set1_ps( 0.75f ), _CMP_GE_OQ );
        const __m256 quarter = _mm256_blendv_ps( on, _mm256_sub_ps( ph, _mm256_set1_ps( 0.75f ) ), over );
        _mm256_storeu_ps( re + k, _mm256_mul_ps( m, sine( quarter ) ) );
        _mm256_storeu_ps( im + k, _mm256_mul_ps( m, sine( ph ) ) );
    }
#endif
    for ( ; k < count; ++k )
    {
        const float ph = rng.uniform();
        const float m = mag[k];
        re[k] = m * sin01( ph + 0.25 >= 1.0 ? ph - 0.75 : ph + 0.25 );
        im[k] = m * sin01( ph );
    }
}

void Nebula::frame( Channel &c )
{
    const int inMask = N - 1, outMask = 2 * N - 1;
    // The windowed frame, written into the buffer the spectrum will take its place in: the real
    // transform reads and writes the same array (13.09.2026 -- this was a complex transform on a
    // signal whose imaginary half was a row of zeros, and the row had to be written first).
    for ( int i = 0; i < N; ++i )
        c.m_re[static_cast<size_t>( i )] =
            c.m_in[static_cast<size_t>( ( c.m_inPos - N + i ) & inMask )] * m_window[static_cast<size_t>( i )];
    m_fft.forward( c.m_re.data(), c.m_re.data(), c.m_im.data() );
    for ( int k = 0; k <= N / 2; ++k )
    {
        const float m = std::sqrt( c.m_re[static_cast<size_t>( k )] * c.m_re[static_cast<size_t>( k )] +
                                   c.m_im[static_cast<size_t>( k )] * c.m_im[static_cast<size_t>( k )] );
        c.m_mag[static_cast<size_t>( k )] += m_alpha * ( m - c.m_mag[static_cast<size_t>( k )] );
    }
    scatterPhases( c.m_mag.data(), c.m_re.data(), c.m_im.data(), N / 2 + 1, c.m_rng );
    c.m_im[0] = 0.0f;
    c.m_im[N / 2] = 0.0f;
    // The spectrum of a real signal, so the way back is the real inverse; what is above N/2 is read by nothing.
    m_fft.inverse( c.m_re.data(), c.m_im.data(), c.m_re.data() );
    for ( int i = 0; i < N; ++i )
        c.m_out[static_cast<size_t>( ( c.m_outPos + i ) & outMask )] +=
            c.m_re[static_cast<size_t>( i )] * m_window[static_cast<size_t>( i )] *
            1.3f;   // measured: unity level for random-phase resynthesis
}

void Nebula::process( const float *inL, const float *inR, float *wetL, float *wetR, int n )
{
    const int    inMask = N - 1, outMask = 2 * N - 1;
    const float *ins[2] = { inL, inR };
    float       *wets[2] = { wetL, wetR };
    for ( int i = 0; i < n; ++i )
    {
        for ( int c = 0; c < 2; ++c )
        {
            Channel &ch = m_ch[c];
            ch.m_in[static_cast<size_t>( ch.m_inPos & inMask )] = ins[c][i];
            ++ch.m_inPos;
            const size_t o = static_cast<size_t>( ch.m_outPos & outMask );
            wets[c][i] = ch.m_out[o];
            ch.m_out[o] = 0.0f;
            ++ch.m_outPos;
        }
        if ( ++m_hopCounter >= Hop )
        {
            m_hopCounter = 0;
            frame( m_ch[0] );
            frame( m_ch[1] );
        }
    }
}

// ---------------------------------------------------------------- ChordMask

void ChordMask::prepare( double sampleRate )
{
    m_window.resize( N );
    for ( int i = 0; i < N; ++i ) m_window[static_cast<size_t>( i )] = 0.5f - 0.5f * std::cos( TwoPi * i / N );
    for ( auto &c : m_ch )
    {
        c.m_in.assign( N, 0.0f );
        c.m_out.assign( 2 * N, 0.0f );
        c.m_re.assign( N, 0.0f );
        c.m_im.assign( N, 0.0f );
    }
    m_gain.assign( N / 2 + 1, 1.0f );
    m_aim.assign( N / 2 + 1, 1.0f );
    m_shape.assign( N / 2 + 1, 0.0f );
    m_hz.assign( MaxPartials, 0.0f );
    m_next.assign( MaxPartials, 0.0f );
    m_count = m_nextCount = 0;
    m_inPos = m_outPos = m_hopCounter = 0;
    m_binHz = static_cast<float>( sampleRate / N );
    m_floor = 1.0f;
    m_aimFloor = -1.0f;
    const double frames = sampleRate / Hop;   // frames a second
    m_up = static_cast<float>( 1.0 - std::exp( -1.0 / ( Rise * frames ) ) );
    m_down = static_cast<float>( 1.0 - std::exp( -1.0 / ( Fall * frames ) ) );
    m_dirty = true;
}

void ChordMask::set( float amount )
{
    m_floor = std::pow( 10.0f, FloorDb * clampv( amount, 0.0f, 1.0f ) / 20.0f );
}

void ChordMask::setPartials( const float *hz, int count )
{
    // sorted into a scratch, compared with what the aims were made for: a chord that holds costs nothing
    int k = 0;
    for ( int i = 0; i < count && k < MaxPartials; ++i )
        if ( hz[i] > 0.0f && hz[i] < Top ) m_next[static_cast<size_t>( k++ )] = hz[i];
    std::sort( m_next.begin(), m_next.begin() + k );
    m_nextCount = k;
    if ( k != m_count || !std::equal( m_next.begin(), m_next.begin() + k, m_hz.begin() ) ) m_dirty = true;
}

void ChordMask::aim()
{
    m_count = m_nextCount;
    std::copy( m_next.begin(), m_next.begin() + m_count, m_hz.begin() );
    m_aimFloor = m_floor;
    m_dirty = false;
    const int bins = N / 2 + 1;
    std::fill( m_shape.begin(), m_shape.end(), 0.0f );
    const float wide = std::pow( 2.0f, Cents / 1200.0f ) - 1.0f;
    auto        sigma = [this, wide]( float f ) { return std::max( f * wide, m_binHz ); };
    for ( int p = 0; p < m_count; ++p )
    {
        const float f = m_hz[static_cast<size_t>( p )], s = sigma( f );
        const int   lo = std::max( 0, static_cast<int>( ( f - 4.0f * s ) / m_binHz ) );
        const int   hi = std::min( bins - 1, static_cast<int>( ( f + 4.0f * s ) / m_binHz ) + 1 );
        for ( int k = lo; k <= hi; ++k )
        {
            const float d = ( static_cast<float>( k ) * m_binHz - f ) / s;
            m_shape[static_cast<size_t>( k )] =
                std::max( m_shape[static_cast<size_t>( k )], std::exp( -0.5f * d * d ) );
        }
    }
    // two partials closer than the mask is wide: the stretch between them open, not a notch narrower than a partial
    for ( int p = 0; p + 1 < m_count; ++p )
    {
        const float a = m_hz[static_cast<size_t>( p )], b = m_hz[static_cast<size_t>( p + 1 )];
        if ( b - a >= 1.5f * ( sigma( a ) + sigma( b ) ) ) continue;
        for ( int k = static_cast<int>( a / m_binHz ); k <= std::min( bins - 1, static_cast<int>( b / m_binHz ) + 1 );
              ++k )
            m_shape[static_cast<size_t>( k )] = 1.0f;
    }
    // no note sounding: nothing to hold to, the mask stands open
    for ( int k = 0; k < bins; ++k )
        m_aim[static_cast<size_t>( k )] = m_count == 0 || static_cast<float>( k ) * m_binHz >= Top
                                              ? 1.0f
                                              : m_floor + ( 1.0f - m_floor ) * m_shape[static_cast<size_t>( k )];
}

float ChordMask::gainAt( float hz ) const
{
    const int k = std::clamp( static_cast<int>( std::lround( hz / m_binHz ) ), 0, N / 2 );
    return m_gain[static_cast<size_t>( k )];
}

void ChordMask::frame( Channel &c )
{
    const int inMask = N - 1, outMask = 2 * N - 1;
    for ( int i = 0; i < N; ++i )
        c.m_re[static_cast<size_t>( i )] =
            c.m_in[static_cast<size_t>( ( m_inPos - N + i ) & inMask )] * m_window[static_cast<size_t>( i )];
    m_fft.forward( c.m_re.data(), c.m_re.data(), c.m_im.data() );
    for ( int k = 0; k <= N / 2; ++k )
    {
        c.m_re[static_cast<size_t>( k )] *= m_gain[static_cast<size_t>( k )];
        c.m_im[static_cast<size_t>( k )] *= m_gain[static_cast<size_t>( k )];
    }
    m_fft.inverse( c.m_re.data(), c.m_im.data(), c.m_re.data() );
    // Hann in and out at a quarter of the frame: the squared windows overlap to 1.5
    constexpr float Norm = 1.0f / 1.5f;
    for ( int i = 0; i < N; ++i )
        c.m_out[static_cast<size_t>( ( m_outPos + i ) & outMask )] +=
            c.m_re[static_cast<size_t>( i )] * m_window[static_cast<size_t>( i )] * Norm;
}

void ChordMask::process( float *L, float *R, int n )
{
    const int inMask = N - 1, outMask = 2 * N - 1;
    float    *io[2] = { L, R };
    for ( int i = 0; i < n; ++i )
    {
        for ( int c = 0; c < 2; ++c )
        {
            Channel &ch = m_ch[c];
            ch.m_in[static_cast<size_t>( m_inPos & inMask )] = io[c][i];
            const size_t o = static_cast<size_t>( m_outPos & outMask );
            io[c][i] = ch.m_out[o];
            ch.m_out[o] = 0.0f;
        }
        m_inPos = ( m_inPos + 1 ) & outMask;   // both rings' positions kept within 2 N (no overflow after hours)
        m_outPos = ( m_outPos + 1 ) & outMask;
        if ( ++m_hopCounter >= Hop )
        {
            m_hopCounter = 0;
            if ( m_dirty || m_aimFloor != m_floor ) aim();
            for ( size_t k = 0; k < m_gain.size(); ++k )
                m_gain[k] += ( m_aim[k] > m_gain[k] ? m_up : m_down ) * ( m_aim[k] - m_gain[k] );
            frame( m_ch[0] );
            frame( m_ch[1] );
        }
    }
}

}   // namespace granular
