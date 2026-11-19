/**
 * @file Blur.cpp
 * @brief Fft, RealFft and the Nebula (copied from Noctuary `Core/src/Cosmos.cpp`, 13.11.2026; namespace granular).
 * @author Rene Weller
 */
#include "granular/Blur.h"
#include <algorithm>
#include <cmath>

namespace granular
{

// ---------------------------------------------------------------- Fft

Fft::Fft( int n ) : m_n( n )
{
    m_cos.resize( static_cast<size_t>( n / 2 ) );
    m_sin.resize( static_cast<size_t>( n / 2 ) );
    for ( int i = 0; i < n / 2; ++i )
    {
        m_cos[static_cast<size_t>( i )] = std::cos( TwoPi * i / n );
        m_sin[static_cast<size_t>( i )] = std::sin( TwoPi * i / n );
    }
    m_rev.resize( static_cast<size_t>( n ) );
    int bits = 0;
    while ( ( 1 << bits ) < n ) ++bits;
    for ( int i = 0; i < n; ++i )
    {
        int r = 0;
        for ( int b = 0; b < bits; ++b )
            if ( i & ( 1 << b ) ) r |= 1 << ( bits - 1 - b );
        m_rev[static_cast<size_t>( i )] = r;
    }
}

void Fft::transform( float *re, float *im, bool inverse ) const
{
    for ( int i = 0; i < m_n; ++i )
    {
        const int j = m_rev[static_cast<size_t>( i )];
        if ( j > i )
        {
            std::swap( re[i], re[j] );
            std::swap( im[i], im[j] );
        }
    }
    for ( int len = 2; len <= m_n; len <<= 1 )
    {
        const int half = len / 2, stride = m_n / len;
        for ( int start = 0; start < m_n; start += len )
        {
            for ( int k = 0; k < half; ++k )
            {
                const float c = m_cos[static_cast<size_t>( k * stride )];
                const float s =
                    inverse ? m_sin[static_cast<size_t>( k * stride )] : -m_sin[static_cast<size_t>( k * stride )];
                const int   a = start + k, b = a + half;
                const float tr = re[b] * c - im[b] * s;
                const float ti = re[b] * s + im[b] * c;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }
    if ( inverse )
    {
        const float inv = 1.0f / static_cast<float>( m_n );
        for ( int i = 0; i < m_n; ++i )
        {
            re[i] *= inv;
            im[i] *= inv;
        }
    }
}

// ---------------------------------------------------------------- RealFft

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
    for ( int k = 0; k < m; ++k )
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
    for ( int k = 1; k <= m / 2; ++k )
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
    for ( int k = 1; k < m; ++k )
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
    for ( int k = 1; k < m - k; ++k )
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
        x[k] = re[k];
        zi[k] = -im[k];
    }
    m_half.transform( x, zi, true );
    // z[k] -> x[2k], x[2k+1], backward: the write at 2k is past every x[k'] with k' < k still to
    // be read, and the imaginary parts come from the scratch, which nothing here writes.
    for ( int k = m - 1; k >= 0; --k )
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
    for ( int k = 0; k <= N / 2; ++k )
    {
        const float ph = c.m_rng.uniform();
        const float m = c.m_mag[static_cast<size_t>( k )];
        const float r = m * sin01( ph + 0.25 >= 1.0 ? ph - 0.75 : ph + 0.25 ), q = m * sin01( ph );
        c.m_re[static_cast<size_t>( k )] = r;
        c.m_im[static_cast<size_t>( k )] = q;
        if ( k > 0 && k < N / 2 )
        {
            c.m_re[static_cast<size_t>( N - k )] = r;
            c.m_im[static_cast<size_t>( N - k )] = -q;
        }
    }
    c.m_im[0] = 0.0f;
    c.m_im[N / 2] = 0.0f;
    // The spectrum above is built conjugate symmetric on purpose, so the way back is the real
    // inverse; the mirror it writes above N/2 is read by nothing and could be left out.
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
