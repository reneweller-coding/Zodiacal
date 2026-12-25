/**
 * @file Grains.cu
 * @brief The GPU half (Grains.h): choosing every grain from the corpus, rendering every live one, summing them.
 * @author Rene Weller
 */
#include "granular/Grains.h"

#include <cuda_runtime.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace granular
{
namespace
{
constexpr int    SelectThreads = 256;       ///< threads of a choosing block
constexpr int    MaxClipsPerGen = 4096;     ///< clips a generation can hold
constexpr size_t StagingBytes = 8u << 20;   ///< the pinned buffer the corpus goes up through
constexpr float  ShiftCost = 0.01f;         ///< cost of a semitone of transposition (fits as they are win ties)
constexpr float  BrightOverCost = 5.0f;     ///< brighter than asked weighs this many times darker (3 until 7.1)
constexpr float  OctaveCost = 0.02f;        ///< cost of an octave moved
constexpr float  NoiseFit = 0.35f;          ///< how well a noise unit "fits" any template
constexpr float  OctavesOfBright = 6.6439f; ///< octaves from 100 Hz to 10 kHz, the brightness axis
constexpr int    BlockBudget = 4 << 20;     ///< units scored per block at most, over all requests (a dense haze samples)
constexpr int    LeastCap = 4096;           ///< units a request scores at least (all of them when there are fewer)
// the cloud's phase (30.11.2026, alignStart)
constexpr float AlignMaxPeriod = 4096.0f;   ///< a heard period longer than this many of the clip's frames is not aligned
constexpr int   AlignMaxFrames = 8192;      ///< frames the phase is read over at most (four periods, fewer down there)
constexpr int   AlignOctaves = 6;           ///< octaves of the note it looks in for the partial to align ...
constexpr int   AlignLowest = -3;           ///< ... from this one (three under the note to two over it)
constexpr float AlignCoherence = 0.7f;      ///< how much of the in-phase sum's lift a grain's level gives back (real grains
                                            ///< hold only part of it: detune, vibrato -- Choir Psalm 0.44, Cloud Bowl 0.82,
                                            ///< Mosaic Chime 0.97 kept each level)
// the strands (30.11.2026, wsolaStart)
constexpr int   WsolaProducts = 1024;   ///< products a candidate's likeness sums at most (a longer overlap in steps)
constexpr float WsolaLeast = 0.004f;    ///< seconds of its clip a strand's grain may move by at least ...
constexpr float WsolaMost = 0.02f;      ///< ... and at most (a period of its voice's pitch between)
// a strand's choice (25.12.2026, pathCost). Set on 40 presets' palettes of 640 strands each, offline over the unit
// cache: 8 points left a trace of what 16 and 32 do not, and one place a thread was as good as four
constexpr int   PathPoints = 16;        ///< points along the stretch a strand would read
constexpr float RubCost = 1.0f;         ///< cost of power on a foreign note a semitone from one of the chord's (a tone
                                        ///< and a tritone less), beside ForeignCost
constexpr float FallCost = 0.05f;       ///< cost of a dB the strand falls under where it begins, over its life ...
constexpr float FallFree = 1.0f;        ///< ... past the first
constexpr float EndCost = 0.5f;         ///< cost of a strand that has reached its clip's end all its life
constexpr float PathRise = 4.0f;        ///< a place louder than the first counts this much more at most (6 dB)
constexpr float PathDice = 3.0f;        ///< the dice among the 256 stretches against the dice among the places: the
                                        ///< stretches' costs lie further apart, and at one a palette narrowed to three
                                        ///< quarters of its clips; at three it stays as wide as it was, and a stretch
                                        ///< that leaves the chord wins in one of a hundred
// Phase 7.2 (19.11.2026): harmony
constexpr float ForeignCost = 1.5f;       ///< cost of a unit's power on notes its voice's template does not hold
constexpr float ForeignEdge = 0.05f;      ///< a template weight under this is a foreign note
constexpr float SalienceCost = 0.5f;      ///< cost of the power no single note explains, for a tonal request
constexpr float TonalAsk = 0.35f;         ///< a request asking for less noise than this wants tone
constexpr float PresTrimDb = 3.0f;        ///< a grain's gain falls by this at most when its presence is too much
                                          ///< (6 dB from the upper quartile took 3-4 LU off the tonal presets and the
                                          ///< loud tenth's presence under Rich's corridor; the ticks did not move)
constexpr float PresPerOctave = 0.15f;    ///< how far a unit's presence moves on its axis an octave up (6 dB)
constexpr float PresAllowAt = 0.18f;      ///< the presence a voice allows: the library's upper tenth at its
constexpr float PresAllowSlope = 1.55f;   ///< brightness (150 clips, 16,858 units: 0.49 at 0.2, 0.80 at 0.4)
constexpr float PresTrimSpan = 0.25f;     ///< the excess over which the trim comes to its full depth

/** @brief A unit's words on the device: six float4 (Corpus.h, CorpusUnit). */
constexpr int UnitWords = 6;
/// how far a grain may carry its first unit's lift over the loudest unit it reads (Phase 7.4, 21.11.2026: a grain born
/// in the hush before a bell's stroke carried the hush's 24 dB into the stroke -- 1 % of the bank went over full scale)
constexpr float SpanLiftSlack = 2.0f;   // 6 dB

/** @brief A clip as the device reads it. */
struct DevClip
{
    int   m_offset;   ///< its first frame in the generation's audio
    int   m_frames;   ///< its length
    float m_rate;     ///< its sample rate
    int   m_loop;     ///< a seamless loop
    int   m_firstUnit;   ///< its first unit in the generation's units
    int   m_units;       ///< how many (one every UnitHop frames, the silent ones too)
};

/** @brief The layers' mixer for one block (18.12.2026): each layer's gain at its start and at its end. */
struct LayerGains
{
    float m_from[GrainGroups];   ///< at the block's start
    float m_to[GrainGroups];     ///< at its end
};

/** @brief A slot: a live grain (64 bytes). */
struct DevGrain
{
    int   m_base;     ///< the frame it reads at the start of this block (absolute in its generation)
    float m_frac;     ///< and the fraction of a frame
    float m_inc;      ///< frames per output sample, negative backwards
    int   m_age;      ///< samples since it began at the start of this block (negative before its onset)
    int   m_length;   ///< its length in samples, 0 for a free slot
    float m_gainL;    ///< left gain (pan, level, the unit's gain)
    float m_gainR;    ///< right gain
    float m_far;      ///< the far share
    float m_shape;    ///< the window's lean
    float m_flat;     ///< the window's plateau
    float m_width;    ///< the clip's own stereo kept
    int   m_gen;      ///< its generation
    int   m_lo;       ///< its clip's first frame
    int   m_hi;       ///< one past its clip's last
    int   m_loop;     ///< its clip loops
    int   m_bus;      ///< 0 near and far, 1 the floor, 2 clear (near) and far; its layer in bits 8 .. 11 (the mixer)
};
static_assert( sizeof( DevGrain ) == 64, "a slot is 64 bytes" );

/** @brief A voice's last grain, for the scan; or a strand's (REQ_STRAND). */
struct DevStream
{
    double m_pos;        ///< where in its clip it last read, frames (a strand: where it began)
    int    m_clip;       ///< which clip, -1 none yet
    int    m_gen;        ///< in which generation
    float  m_semis;      ///< its transposition
    float  m_gain;       ///< its unit's gain
    double m_last;       ///< a strand: the frame its last grain began at ...
    float  m_lastRate;   ///< ... and that grain's frames per sample
};

/**
 * @brief A hash of two words (for the dice of a request and a unit).
 * @param[in] a  the first
 * @param[in] b  the second
 * @return 32 well-mixed bits
 */
__device__ __forceinline__ unsigned int hash2( unsigned int a, unsigned int b )
{
    unsigned int h = a * 0x9E3779B1u ^ ( b + 0x7F4A7C15u ) * 0x85EBCA6Bu;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

/**
 * @brief A uniform number in (0, 1) from a hash.
 * @param[in] h  the hash
 * @return never 0 nor 1
 */
__device__ __forceinline__ float unit01( unsigned int h )
{
    return ( static_cast<float>( h >> 8 ) + 0.5f ) * ( 1.0f / 16777216.0f );
}

/**
 * @brief The grain's window.
 * @param[in] x      0 .. 1 through the grain
 * @param[in] shape  -1 struck (fast rise, an exponential-like fall) .. 0 even .. 1 swelling
 * @param[in] flat   0 a bell .. 1 almost square
 * @return the gain, 0 .. 1
 */
__device__ __forceinline__ float window( float x, float shape, float flat )
{
    const float edges = fmaxf( 1.0f - flat, 0.02f );
    const float rise = edges * ( 0.5f + 0.45f * shape );
    const float fall = edges - rise;
    if ( x < rise )
    {
        const float c = 0.5f - 0.5f * cospif( x / rise );
        return shape > 0.0f ? __powf( c, 1.0f + 2.0f * shape ) : c;
    }
    if ( x > 1.0f - fall )
    {
        const float c = 0.5f + 0.5f * cospif( ( x - ( 1.0f - fall ) ) / fall );
        return shape < 0.0f ? __powf( c, 1.0f - 2.0f * shape ) : c;
    }
    return 1.0f;
}

/**
 * @brief The presence trim (Phase 7.2): a grain whose unit, moved by its transposition, holds more of 1.4-5.7 kHz than
 *        its voice's brightness allows comes in up to PresTrimDb quieter -- grain edges there are what the ear reads as
 *        grit, and the tamer only sees them after they are summed.
 * @param[in] pres    the unit's presence (m_pres)
 * @param[in] semis   the grain's transposition
 * @param[in] bright  the brightness its voice asks for
 * @return the gain factor, 0.5 .. 1
 */
__device__ __forceinline__ float presTrim( float pres, float semis, float bright )
{
    const float after = pres + semis * ( PresPerOctave / 12.0f );
    const float allow = fmaxf( PresAllowAt + PresAllowSlope * bright, 0.05f );
    const float over = fminf( fmaxf( ( after - allow ) / PresTrimSpan, 0.0f ), 1.0f );
    return exp10f( -PresTrimDb * over * ( 1.0f / 20.0f ) );
}

/**
 * @brief A grain's speed through its clip.
 * @param[in] r      the request (its cents)
 * @param[in] clip   its clip
 * @param[in] semis  its transposition, semitones
 * @param[in] fs     the engine's rate
 * @return frames of the clip per output sample, positive
 */
__device__ __forceinline__ float grainRate( const GrainRequest &r, const DevClip &clip, float semis, float fs )
{
    const float base = clip.m_rate / fs;
    const float rate = exp2f( ( semis + r.m_cents * 0.01f ) * ( 1.0f / 12.0f ) ) * base;
    return fminf( fmaxf( rate, base * 0.125f ), base * 8.0f );
}

/**
 * @brief The cloud's phase (30.11.2026; the user: "ganz viele kleine kurze Grains ... so dass echte, dichte Wolken
 *        entstehen, wie eben in Empyrean"). Short grains read at random phases add up to a partial that flutters at
 *        the rate they come and go, and smear its pitch over a window's width; the grain is moved by less than a
 *        period instead, so that its partial at the heard frequency m_alignHz starts on the voice's running phase --
 *        the voice's grains then add up to one standing tone, as Empyrean's partials, whatever each one's colour.
 *        The phase is the source's own, read over four periods round the grain's middle. Every thread of the block
 *        calls it (they share the sums); a grain played backwards, a noise unit's -- whatever it reads -- or a period
 *        out of range is left where it was.
 *        Added in phase, the partial of N overlapping grains stands N / 2 times as high where it stood sqrt(3 N / 8)
 *        at random phases: the grain comes in quieter by as much as its partial's share tau of its power lifts the
 *        sum, 1 / sqrt( 1 + AlignCoherence tau ( 2 N / 3 - 1 ) ), so the voice keeps its level and its noise
 *        recedes behind the tone.
 * @param[in] r           the request (REQ_ALIGN, m_alignHz, m_alignPhase)
 * @param[in] clip        its clip
 * @param[in] audio       its generation's audio
 * @param[in] start       the frame it would start reading at
 * @param[in] semis       its transposition, semitones
 * @param[in] length      its length, samples
 * @param[in] fs          the engine's rate
 * @param[in] red         shared scratch, 3 x AlignOctaves floats per thread
 * @param[out] cohere     receives the gain factor that keeps the voice's level (1 when it is left where it was)
 * @return the frame it starts reading at
 */
__device__ double alignStart( const GrainRequest &r, const DevClip &clip, const short2 *__restrict__ audio, double start,
                              float semis, float length, float fs, float *red, float &cohere )
{
    cohere = 1.0f;
    if ( !( r.m_flags & REQ_ALIGN ) || ( r.m_flags & REQ_REVERSE ) || !( r.m_alignHz > 0.0f ) || clip.m_frames < 64 )
        return start;
    const int    tid = threadIdx.x, nt = blockDim.x;
    const float  rate = grainRate( r, clip, semis, fs );
    const double mid = start + 0.5 * static_cast<double>( rate ) * static_cast<double>( length );
    // the octaves round the note: a clip whose note is not known keeps its own octave, so the partial the grain holds
    // on the note's pitch class may lie octaves off m_alignHz -- the strongest of them is the one aligned
    float re[AlignOctaves], im[AlignOctaves], pw[AlignOctaves];
    for ( int o = 0; o < AlignOctaves; ++o )
    {
        re[o] = im[o] = pw[o] = 0.0f;
        const float P = rate * fs / ( r.m_alignHz * exp2f( static_cast<float>( o + AlignLowest ) ) );
        if ( !( P >= 3.0f && P <= AlignMaxPeriod ) ) continue;
        const int   M = min( AlignMaxFrames, max( 16, static_cast<int>( 4.0f * P ) ) );
        const int   i0 = static_cast<int>( floor( mid ) ) - M / 2;
        const float off = static_cast<float>( static_cast<double>( i0 ) - start );   // the first frame from the start
        const float w0 = TwoPi / P;
        for ( int j = tid; j < M; j += nt )
        {
            int idx = i0 + j;
            if ( clip.m_loop )
            {
                idx %= clip.m_frames;
                if ( idx < 0 ) idx += clip.m_frames;
            }
            else if ( idx < 0 || idx >= clip.m_frames )
                continue;
            const short2 s = audio[clip.m_offset + idx];
            const float  x = static_cast<float>( s.x ) + static_cast<float>( s.y );
            const float  w =
                0.5f - 0.5f * __cosf( TwoPi * ( static_cast<float>( j ) + 0.5f ) / static_cast<float>( M ) );
            float sn, cs;
            __sincosf( w0 * ( off + static_cast<float>( j ) ), &sn, &cs );
            re[o] += x * w * cs;
            im[o] -= x * w * sn;
            pw[o] += x * x * w;
        }
    }
    for ( int o = 0; o < AlignOctaves; ++o )
    {
        red[( 3 * o ) * nt + tid] = re[o];
        red[( 3 * o + 1 ) * nt + tid] = im[o];
        red[( 3 * o + 2 ) * nt + tid] = pw[o];
    }
    __syncthreads();
    for ( int half = nt / 2; half > 0; half >>= 1 )
    {
        if ( tid < half )
            for ( int k = 0; k < 3 * AlignOctaves; ++k ) red[k * nt + tid] += red[k * nt + tid + half];
        __syncthreads();
    }
    // the strongest octave, by its amplitude (the sums over half the window's length)
    int   best = -1;
    float bestAmp = 0.0f, bestP = 0.0f;
    for ( int o = 0; o < AlignOctaves; ++o )
    {
        const float P = rate * fs / ( r.m_alignHz * exp2f( static_cast<float>( o + AlignLowest ) ) );
        if ( !( P >= 3.0f && P <= AlignMaxPeriod ) ) continue;
        const int   M = min( AlignMaxFrames, max( 16, static_cast<int>( 4.0f * P ) ) );
        const float a = hypotf( red[( 3 * o ) * nt], red[( 3 * o + 1 ) * nt] ) / ( 0.5f * static_cast<float>( M ) );
        if ( a > bestAmp )
        {
            bestAmp = a;
            best = o;
            bestP = P;
        }
    }
    const float sre = best >= 0 ? red[( 3 * best ) * nt] : 0.0f, sim = best >= 0 ? red[( 3 * best + 1 ) * nt] : 0.0f;
    const float power = best >= 0 ? red[( 3 * best + 2 ) * nt] : 0.0f;
    __syncthreads();   // red may be used again by the caller
    if ( best < 0 || ( sre == 0.0f && sim == 0.0f ) ) return start;
    // the partial's share of the window's power: A = 2 a for the window's sums, its power A^2 / 2 against the mean
    // square (the window's sum is half its length)
    const int   M = min( AlignMaxFrames, max( 16, static_cast<int>( 4.0f * bestP ) ) );
    const float tau = fminf( 1.0f, 2.0f * bestAmp * bestAmp / fmaxf( power / ( 0.5f * static_cast<float>( M ) ), 1e-12f ) );
    const float N = fmaxf( r.m_alignOverlap, 1.0f );
    cohere = rsqrtf( 1.0f + AlignCoherence * tau * fmaxf( 2.0f * N / 3.0f - 1.0f, 0.0f ) );
    const double have = static_cast<double>( atan2f( sim, sre ) ) * ( 1.0 / TwoPiD );   // cycles at start
    // the voice's running phase at the onset, in the octave found (m_alignPhase is kept modulo eight cycles: three
    // octaves down still know where they are)
    double want = static_cast<double>( r.m_alignPhase ) * exp2( static_cast<double>( best + AlignLowest ) );
    want -= floor( want );
    double d = want - have;
    d -= floor( d + 0.5 );   // -0.5 .. 0.5 of a period
    return start + d * static_cast<double>( bestP );
}

/**
 * @brief One frame of a clip, its channels summed (0 outside a clip that does not loop).
 * @param[in] clip   the clip
 * @param[in] audio  its generation's audio
 * @param[in] idx    the frame
 * @return the frame's mono value
 */
__device__ __forceinline__ float monoAt( const DevClip &clip, const short2 *__restrict__ audio, int idx )
{
    if ( clip.m_loop )
    {
        idx %= clip.m_frames;
        if ( idx < 0 ) idx += clip.m_frames;
    }
    else if ( idx < 0 || idx >= clip.m_frames )
        return 0.0f;
    const short2 v = audio[clip.m_offset + idx];
    return static_cast<float>( v.x ) + static_cast<float>( v.y );
}

/**
 * @brief Where a strand's grain starts (30.11.2026; the user: "Kriegen wir das irgendwie weg?" -- the noise short
 *        grains from random places add). WSOLA: of the frames within reach of where the strand's scan has come to,
 *        the one whose stretch of the clip is most like the stretch its last grain goes on into, over the samples the
 *        two overlap -- the new grain continues the last one's waveform, every partial of it, and the strand sums to
 *        the recording itself, held, slowed or transposed, without a noise of its own. Every thread of the block
 *        calls it (they share the candidates).
 * @param[in] clip     its clip
 * @param[in] audio    its generation's audio
 * @param[in] target   the frame the scan has come to
 * @param[in] natural  the frame the strand's last grain reads at the new one's onset
 * @param[in] span     frames the two overlap over
 * @param[in] reach    frames it may move by, either way
 * @param[in] red      shared scratch, WsolaProducts + 2 x blockDim floats
 * @return the frame it starts reading at
 */
__device__ double wsolaStart( const DevClip &clip, const short2 *__restrict__ audio, double target, double natural,
                              float span, int reach, float *red )
{
    const int tid = threadIdx.x, nt = blockDim.x;
    if ( clip.m_frames < 64 || span < 16.0f || reach < 1 ) return target;
    const int step = max( 1, static_cast<int>( ceilf( span / static_cast<float>( WsolaProducts ) ) ) );
    const int count = min( WsolaProducts, static_cast<int>( span ) / step );
    const int n0 = static_cast<int>( floor( natural ) );
    const int t0 = static_cast<int>( floor( target ) );
    int       lo = t0 - reach, hi = t0 + reach;
    if ( !clip.m_loop )
    {   // both stretches inside the clip: past its end there is nothing to go on into
        lo = max( lo, 0 );
        hi = min( hi, clip.m_frames - 1 - count * step );
        if ( hi < lo || n0 < 0 || n0 + count * step >= clip.m_frames ) return target;
    }
    float *a = red, *score = red + WsolaProducts, *where = red + WsolaProducts + nt;
    for ( int j = tid; j < count; j += nt ) a[j] = monoAt( clip, audio, n0 + j * step );
    __syncthreads();
    float myScore = -1e30f;
    int   myOff = 0;
    for ( int c = lo + tid; c <= hi; c += nt )
    {
        float ab = 0.0f, bb = 0.0f;
        for ( int j = 0; j < count; ++j )
        {
            const float b = monoAt( clip, audio, c + j * step );
            ab += a[j] * b;
            bb += b * b;
        }
        const float sc = ab * rsqrtf( bb + 1.0f );
        if ( sc > myScore )
        {
            myScore = sc;
            myOff = c - lo;
        }
    }
    score[tid] = myScore;
    where[tid] = static_cast<float>( myOff );   // under 2 reach: exact as a float
    __syncthreads();
    for ( int half = nt / 2; half > 0; half >>= 1 )
    {
        if ( tid < half && score[tid + half] > score[tid] )
        {
            score[tid] = score[tid + half];
            where[tid] = where[tid + half];
        }
        __syncthreads();
    }
    const float  best = score[0];
    const double off = static_cast<double>( where[0] );
    __syncthreads();   // red may be used again by the caller
    if ( !( best > 0.0f ) ) return target;   // nothing like it (silence): where the scan says
    return static_cast<double>( lo ) + off + ( natural - static_cast<double>( n0 ) );
}

/**
 * @brief Writes a newborn grain into its slot.
 * @param[out] g      the slot
 * @param[in]  r      the request
 * @param[in]  clip   its clip
 * @param[in]  start  the frame of its clip it starts reading at
 * @param[in]  semis  its transposition, semitones (the request's cents added here)
 * @param[in]  gain   its unit's gain
 * @param[in]  gen    its generation
 * @param[in]  fs     the engine's rate
 * @param[in]  units  its generation's units (the gains of the stretch it reads)
 * @return the frame it starts at (kept inside a clip that does not loop)
 */
__device__ double bear( DevGrain &g, const GrainRequest &r, const DevClip &clip, double start, float semis, float gain,
                      int gen, float fs, const float4 *__restrict__ units )
{
    const float rate = grainRate( r, clip, semis, fs );
    const bool  rev = ( r.m_flags & REQ_REVERSE ) != 0;
    const float inc = rev ? -rate : rate;
    int         length = max( 1, static_cast<int>( r.m_length ) );
    if ( !clip.m_loop )
    {   // the whole grain inside its clip: a grain read past the end would break off with a click
        const double room = static_cast<double>( clip.m_frames ) - 2.0;
        if ( static_cast<double>( rate ) * length > room ) length = max( 1, static_cast<int>( room / rate ) );
        start = fmin( fmax( start, 0.0 ), fmax( 0.0, room - static_cast<double>( rate ) * length ) );
    }
    if ( clip.m_units > 0 )
    {   // the lift is its first unit's; the loudest unit it reads on into may take no more than SpanLiftSlack over its
        // own -- a stroke after a hush keeps its level, the hush its quiet (a steady stretch is not touched)
        const int first = static_cast<int>( floor( start / UnitHop ) );
        const int last = static_cast<int>( floor( ( start + static_cast<double>( rate ) * length ) / UnitHop ) );
        float     least = 1e30f;
        for ( int k = first; k <= last; ++k )
        {
            const int u = clip.m_loop ? ( k % clip.m_units + clip.m_units ) % clip.m_units
                                      : min( clip.m_units - 1, max( 0, k ) );
            const int4 e = __ldg( reinterpret_cast<const int4 *>( units ) + UnitWords * ( clip.m_firstUnit + u ) + 4 );
            if ( e.w & UNIT_SILENT ) continue;
            least = fminf( least, __ldg( units + UnitWords * ( clip.m_firstUnit + u ) + 3 ).w );
        }
        gain = fminf( gain, least * SpanLiftSlack );
    }
    const double first = start;
    if ( rev ) start += static_cast<double>( rate ) * length;   // backwards over the same stretch
    const int age = -r.m_onsetSample;
    // the read position belongs to the age, which is negative before the onset
    double pos = start + static_cast<double>( inc ) * age;
    if ( clip.m_loop && clip.m_frames > 0 )
    {
        pos = fmod( pos, static_cast<double>( clip.m_frames ) );
        if ( pos < 0.0 ) pos += clip.m_frames;
    }
    const double fl = floor( pos );
    g.m_base = clip.m_offset + static_cast<int>( fl );
    g.m_frac = static_cast<float>( pos - fl );
    g.m_inc = inc;
    g.m_age = age;
    g.m_length = length;
    g.m_gainL = r.m_gainL * gain;
    g.m_gainR = r.m_gainR * gain;
    g.m_far = r.m_far;
    g.m_shape = r.m_shape;
    g.m_flat = r.m_flat;
    g.m_width = r.m_sourceWidth;
    g.m_gen = gen;
    g.m_lo = clip.m_offset;
    g.m_hi = clip.m_offset + clip.m_frames;
    g.m_loop = clip.m_loop;
    g.m_bus = r.m_bus;
    return first;
}

/**
 * @brief What a strand that begins at a unit would hold over its whole life (25.12.2026). Until then a strand was chosen
 *        by the one place it begins at and read on for a median of three seconds wherever its clip led: into other
 *        notes, into the clip's decay, to its end. Here the stretch is looked at in PathPoints places, each weighted by
 *        the strand's window there and by how loud it would sound: the misfit to the chord, the brightness and the
 *        noise as chooseKernel weighs them, foreign notes that rub against the chord's, the strikes on the way, the
 *        level falling away, the clip ending first.
 * @param[in] r            the request (REQ_PATH)
 * @param[in] tmpl         its template
 * @param[in] rubs         per pitch class, how hard it rubs against the template's notes, 0 .. 1
 * @param[in] units        its generation's units
 * @param[in] clips        its clips
 * @param[in] unit         the unit it would begin at
 * @param[in] semis        its transposition, semitones
 * @param[in] harmonic     the template counts
 * @param[in] tonalAsk     the request asks for tone
 * @param[in] foreignCost  the cost of foreign notes
 * @return the cost, on chooseKernel's scale (the transposition's own not in it)
 */
__device__ float pathCost( const GrainRequest &r, const float *__restrict__ tmpl, const float *__restrict__ rubs,
                           const float4 *__restrict__ units, const DevClip *__restrict__ clips, int unit, float semis,
                           bool harmonic, bool tonalAsk, float foreignCost )
{
    const float    gain0 = __ldg( units + UnitWords * unit + 3 ).w;
    const float    level0 = __ldg( units + UnitWords * unit + 5 ).w;
    const DevClip &c = clips[__ldg( reinterpret_cast<const int4 *>( units ) + UnitWords * unit + 4 ).x];
    const int      turn = ( __float2int_rn( semis ) % 12 + 12 ) % 12;
    const float    moved = ( semis + r.m_cents * 0.01f ) * ( 1.0f / ( 12.0f * OctavesOfBright ) );
    const float    from = static_cast<float>( unit - c.m_firstUnit );
    const float    way = ( ( r.m_flags & REQ_REVERSE ) ? -r.m_scan : r.m_scan ) * c.m_rate / static_cast<float>( UnitHop );
    float          fits = 0.0f, power = 0.0f, window = 0.0f, onsets = 0.0f, past = 0.0f;
    for ( int p = 0; p < PathPoints; ++p )
    {
        const float x = ( static_cast<float>( p ) + 0.5f ) / static_cast<float>( PathPoints );
        const float s = sinpif( r.m_hop + ( 1.0f - r.m_hop ) * x );   // the strand's own window (scheduleVoice)
        const float w = s * s, at = from + way * x;
        int         k = static_cast<int>( floorf( at + 0.5f ) );
        if ( c.m_loop )
            k = ( k % c.m_units + c.m_units ) % c.m_units;
        else
        {   // past its end it holds the last stretch
            if ( at < 0.0f || at > static_cast<float>( c.m_units - 1 ) ) past += w;
            k = min( c.m_units - 1, max( 0, k ) );
        }
        const float4 *u = units + UnitWords * ( c.m_firstUnit + k );
        const float4  a = __ldg( u ), b = __ldg( u + 1 ), cc = __ldg( u + 2 ), d = __ldg( u + 3 ), pu = __ldg( u + 5 );
        const float   chroma[12] = { a.x, a.y, a.z, a.w, b.x, b.y, b.z, b.w, cc.x, cc.y, cc.z, cc.w };
        // how loud it stands there against its beginning: the follower takes the quieter gain of the two
        const float lift = fminf( d.w, gain0 ) / fmaxf( gain0, 1e-9f );
        const bool  silent = ( __ldg( reinterpret_cast<const int4 *>( u ) + 4 ).w & UNIT_SILENT ) != 0;
        const float loud = silent ? 1e-5f : fminf( exp10f( 0.1f * ( pu.w - level0 ) ) * lift * lift, PathRise );
        float       fit = 0.0f, foreign = 0.0f, rub = 0.0f;
        if ( harmonic )
        {
#pragma unroll
            for ( int j = 0; j < 12; ++j )
            {
                const int   note = ( j + turn ) % 12;
                const float t = tmpl[note], share = chroma[j] * chroma[j];
                fit += chroma[j] * t;
                if ( t < ForeignEdge ) foreign += share;
                rub += rubs[note] * share;
            }
        }
        const float tonal = 1.0f - d.y;
        const float fitEff = tonalAsk ? tonal * fit : tonal * fit + d.y * NoiseFit;
        const float over = d.x + moved - r.m_bright;
        const float misfit =
            ( harmonic ? r.m_harmony * ( 1.0f - fitEff + tonal * ( foreignCost * foreign + RubCost * rub ) +
                                         ( tonalAsk ? SalienceCost * ( 1.0f - pu.y ) : 0.0f ) )
                       : 0.0f ) +
            r.m_focus * 4.0f * ( over * over * ( over > 0.0f ? BrightOverCost : 1.0f ) + ( d.y - r.m_noise ) * ( d.y - r.m_noise ) );
        fits += w * loud * misfit;
        power += w * loud;
        window += w;
        onsets += w * ( d.z - r.m_onset ) * ( d.z - r.m_onset );
    }
    window = fmaxf( window, 1e-6f );
    const float fall = -10.0f * log10f( fmaxf( power / window, 1e-6f ) );
    return fits / fmaxf( power, 1e-9f ) + r.m_onsetWeight * onsets / window + FallCost * fmaxf( 0.0f, fall - FallFree ) +
           EndCost * past / window;
}

/**
 * @brief Chooses every request's grain (one block per request) and writes it into its slot.
 * @param[in]     req      the requests (each names its generation)
 * @param[in]     units0   generation 0's units, six float4 each (UnitWords)
 * @param[in]     units1   generation 1's
 * @param[in]     nUnits0  how many in generation 0
 * @param[in]     nUnits1  and in generation 1
 * @param[in]     clips0   generation 0's clips
 * @param[in]     clips1   generation 1's
 * @param[in,out] grains   the slots
 * @param[in,out] streams  the voices' last grains
 * @param[in]     nStreams how many voices
 * @param[out]    choices  what was chosen, per request
 * @param[in]     fs       the engine's rate
 * @param[in]     cap      units one request scores at most (an even sample of the rest)
 * @param[in]     phase    0: the requests that choose; 1: the ones that follow (after the anchors are written)
 * @param[in]     audio0   generation 0's audio (the cloud's phase is read from it)
 * @param[in]     audio1   generation 1's
 */
__global__ void __launch_bounds__( SelectThreads )
    chooseKernel( const GrainRequest *__restrict__ req, const float4 *__restrict__ units0,
                  const float4 *__restrict__ units1, int nUnits0, int nUnits1, const DevClip *__restrict__ clips0,
                  const DevClip *__restrict__ clips1, DevGrain *__restrict__ grains, DevStream *__restrict__ streams,
                  int nStreams, GrainChoice *__restrict__ choices, float fs, int cap, int phase,
                  const short2 *__restrict__ audio0, const short2 *__restrict__ audio1 )
{
    const GrainRequest &r = req[blockIdx.x];
    const int           tid = threadIdx.x;
    const int           s = r.m_stream;
    const bool          haveStream = s >= 0 && s < nStreams;
    if ( ( ( r.m_flags & REQ_FOLLOW ) != 0 ) != ( phase == 1 ) ) return;   // not this launch's
    const int gen = r.m_gen & 1;
    const float4 *__restrict__ units = gen ? units1 : units0;
    const int nUnits = gen ? nUnits1 : nUnits0;
    const DevClip *__restrict__ clips = gen ? clips1 : clips0;
    const short2 *__restrict__ audio = gen ? audio1 : audio0;
    if ( nUnits <= 0 ) return;   // a generation being filled: no grain
    __shared__ float red[3 * AlignOctaves * SelectThreads];   // alignStart's sums (18 KB)
    // 1. Follow: read on in the voice's clip from its anchor (read only: the order of the blocks does not matter).
    if ( ( r.m_flags & REQ_FOLLOW ) && haveStream && streams[s].m_clip >= 0 && streams[s].m_gen == gen )
    {
        const DevStream &st = streams[s];
        const DevClip   &c = clips[st.m_clip];
        if ( r.m_flags & REQ_STRAND )
        {   // a strand reads on: where its scan has come to, moved to go on from its last grain (wsolaStart)
            const float rate = grainRate( r, c, st.m_semis, fs );
            const bool  rev = ( r.m_flags & REQ_REVERSE ) != 0;   // backwards its scan goes down the clip too
            double      target = st.m_pos + ( rev ? -1.0 : 1.0 ) * static_cast<double>( r.m_scan ) * c.m_rate;
            if ( c.m_loop )
            {
                target = fmod( target, static_cast<double>( max( 1, c.m_frames ) ) );
                if ( target < 0.0 ) target += c.m_frames;
            }
            else   // a clip that does not loop holds its last stretch
                target = fmin( fmax( target, 0.0 ), fmax( 0.0, static_cast<double>( c.m_frames ) - 2.0 -
                                                                   static_cast<double>( rate ) * r.m_length ) );
            // read backwards (01.12.2026), a grain overlaps its last one over its stretch's upper part, which
            // begins hop frames over its first frame -- where the last grain's first frame is: matched there, it
            // starts that much lower
            const double shift = rev ? static_cast<double>( rate ) * r.m_hop : 0.0;
            const double natural = rev ? st.m_last : st.m_last + static_cast<double>( st.m_lastRate ) * r.m_hop;
            const float  period = r.m_alignHz > 0.0f ? rate * fs / r.m_alignHz : 0.0f;
            const int    reach =
                static_cast<int>( fminf( fmaxf( period, WsolaLeast * c.m_rate ), WsolaMost * c.m_rate ) );
            const float  span = rate * fmaxf( r.m_length - r.m_hop, 0.0f );
            const double at = wsolaStart( c, audio, target + shift, natural, span, reach, red ) - shift;   // all
            if ( tid != 0 ) return;
            // the anchor's lift at most: a strand reading into a quiet stretch keeps its quiet (a decay stays one)
            float gain = st.m_gain;
            if ( c.m_units > 0 )
            {
                int k = static_cast<int>( floor( at / UnitHop ) );
                k = c.m_loop ? ( k % c.m_units + c.m_units ) % c.m_units : min( c.m_units - 1, max( 0, k ) );
                gain = fminf( gain, __ldg( units + UnitWords * ( c.m_firstUnit + k ) + 3 ).w *
                                        presTrim( __ldg( units + UnitWords * ( c.m_firstUnit + k ) + 5 ).z,
                                                  st.m_semis, r.m_bright ) );
            }
            double used = bear( grains[r.m_slot], r, c, at, st.m_semis, gain, gen, fs, units );
            if ( c.m_loop && c.m_frames > 0 )
            {
                used = fmod( used, static_cast<double>( c.m_frames ) );
                if ( used < 0.0 ) used += c.m_frames;
            }
            streams[s].m_last = used;
            streams[s].m_lastRate = rate;
            choices[blockIdx.x] = { -1, st.m_clip, st.m_semis + r.m_cents * 0.01f, 0.0f };
            return;
        }
        double           pos = st.m_pos + static_cast<double>( r.m_scan ) * c.m_rate;
        // the scan wraps round its clip, a loop or not: it goes on as long as the voice does
        pos = fmod( pos, static_cast<double>( max( 1, c.m_frames ) ) );
        if ( pos < 0.0 ) pos += c.m_frames;
        const float jitter = ( unit01( hash2( r.m_seed, 0xA11CEu ) ) * 2.0f - 1.0f ) * r.m_spray * c.m_rate;
        double      at = pos + jitter;
        if ( !c.m_loop ) at = fmin( fmax( at, 0.0 ), static_cast<double>( max( 0, c.m_frames - 1 ) ) );
        float cohere = 1.0f;
        at = alignStart( r, c, audio, at, st.m_semis, r.m_length, fs, red, cohere );   // every thread
        if ( tid != 0 ) return;
        // the gain of the unit it reads at, not its anchor's: a scan from a quiet place into a loud one would
        // otherwise carry the quiet place's lift with it (12.11.2026: Scan River 14 dB too loud)
        float gain = st.m_gain;
        if ( c.m_units > 0 )
        {
            const int k = min( c.m_units - 1, max( 0, static_cast<int>( at / UnitHop ) ) );
            gain = __ldg( units + UnitWords * ( c.m_firstUnit + k ) + 3 ).w *
                   presTrim( __ldg( units + UnitWords * ( c.m_firstUnit + k ) + 5 ).z, st.m_semis, r.m_bright );
        }
        bear( grains[r.m_slot], r, c, at, st.m_semis, gain * cohere, gen, fs, units );
        choices[blockIdx.x] = { -1, st.m_clip, st.m_semis + r.m_cents * 0.01f, 0.0f };
        return;
    }

    // 2. Choose: score the units.
    __shared__ float tmpl[12];
    __shared__ float bestScore[SelectThreads];
    __shared__ int   bestUnit[SelectThreads];
    __shared__ float bestSemis[SelectThreads];
    __shared__ float rubs[12];   // pathCost's
    if ( tid < 12 ) tmpl[tid] = r.m_template[tid];
    __syncthreads();
    float tsum = 0.0f;
    for ( int k = 0; k < 12; ++k ) tsum += tmpl[k];
    const bool  harmonic = tsum > 0.0f && r.m_harmony > 0.0f;
    const int   S = harmonic ? min( 12, static_cast<int>( r.m_shift ) ) : 0;
    const bool  octave = ( r.m_flags & REQ_OCTAVE ) != 0;
    const float centsSemis = r.m_cents * 0.01f;
    // a request that asks for tone (Phase 7.2): a noisy unit no longer fits any chord by NoiseFit, a unit no single
    // note explains costs, and the dice are half as loud
    // (not the floor's: a palette without low tones -- Glass & Ice -- grounds itself on its noise; Dust Shard's bass
    // fell to -17 dB without it)
    const int   bus = r.m_bus & 0xff;   // its low byte (the layer stands above it, GrainGroupShift)
    const bool  tonalAsk = r.m_noise < TonalAsk && bus != 1;
    const float temperature = tonalAsk ? 0.5f * r.m_temperature : r.m_temperature;
    // foreign notes cost on the voices' buses only: an inharmonic palette's units read as several notes, and the
    // floor's ground, low-passed under its second harmonic, would ground itself on noise without low partials
    const float foreignCost = bus != 1 ? ForeignCost : 0.0f;
    // the units it may choose from (26.11.2026): the near events' colour, or the palette without it
    int lo = 0, hi = nUnits;
    if ( r.m_unitHi > r.m_unitLo )
    {
        lo = max( 0, r.m_unitLo );
        hi = min( nUnits, r.m_unitHi );
        if ( hi <= lo ) lo = 0, hi = nUnits;
    }
    int stride = 1, start = 0;
    if ( hi - lo > cap )
    {
        stride = ( hi - lo + cap - 1 ) / cap;
        start = static_cast<int>( hash2( r.m_seed, 0x5EA4C4u ) % static_cast<unsigned int>( stride ) );
    }
    float myScore = -1e30f, mySemis = 0.0f, myMove = 0.0f, myDraw = 0.0f;
    int   myUnit = -1;
    for ( int i = lo + start + tid * stride; i < hi; i += SelectThreads * stride )
    {
        const float4 a = __ldg( units + UnitWords * i ), b = __ldg( units + UnitWords * i + 1 ),
                     cc = __ldg( units + UnitWords * i + 2 ), d = __ldg( units + UnitWords * i + 3 );
        const int4   e = __ldg( reinterpret_cast<const int4 *>( units ) + UnitWords * i + 4 );
        if ( e.w & UNIT_SILENT ) continue;   // nothing to hear
        const float4 pu = __ldg( units + UnitWords * i + 5 );   // tune, pitch, presence
        const float  chroma[12] = { a.x, a.y, a.z, a.w, b.x, b.y, b.z, b.w, cc.x, cc.y, cc.z, cc.w };
        const float  bright = d.x, noise = d.y, onsetU = d.z;
        const float  tonal = 1.0f - noise;
        const float  salience = tonalAsk ? SalienceCost * ( 1.0f - pu.y ) : 0.0f;
        const float  timbre = r.m_focus * 4.0f * ( noise - r.m_noise ) * ( noise - r.m_noise ) +
                             r.m_onsetWeight * ( onsetU - r.m_onset ) * ( onsetU - r.m_onset );
        float        bestCost = 1e30f, bestT = 0.0f, bestMove = 0.0f;
        for ( int t = -S; t <= S; ++t )
        {
            float fit = 0.0f, foreign = 0.0f;
            if ( harmonic )
            {
#pragma unroll
                for ( int k = 0; k < 12; ++k )
                {
                    const float w = tmpl[( k + t + 24 ) % 12];
                    fit += chroma[k] * w;
                    if ( w < ForeignEdge ) foreign += chroma[k] * chroma[k];   // the chroma's squares are power shares
                }
            }
            int k = 0;
            if ( octave && e.z >= 0 )
                k = max(
                    -3, min( 1, __float2int_rn( ( r.m_centre - static_cast<float>( e.z + t ) ) * ( 1.0f / 12.0f ) ) ) );
            const float semis = static_cast<float>( t + 12 * k );
            const float brightAfter = bright + ( semis + centsSemis ) * ( 1.0f / ( 12.0f * OctavesOfBright ) );
            const float fitEff = tonalAsk ? tonal * fit : tonal * fit + ( 1.0f - tonal ) * NoiseFit;
            // brighter than asked costs three times what darker does (13.11.2026): a bowl moved two octaves up put all its
            // partials into the air (Cloud Bowl's stretches of -21 dB over 5.7 kHz, Robert Rich's median -36); and a
            // grain moves one octave up at most
            const float over = brightAfter - r.m_bright;
            const float brightCost = r.m_focus * 4.0f * over * over * ( over > 0.0f ? BrightOverCost : 1.0f );
            // foreign notes cost as far as the unit is tonal: a noise unit's peaks are not notes
            const float cost =
                ( harmonic ? r.m_harmony * ( 1.0f - fitEff + foreignCost * tonal * foreign + salience ) : 0.0f ) +
                brightCost + ShiftCost * fabsf( static_cast<float>( t ) ) +
                OctaveCost * fabsf( static_cast<float>( k ) );
            if ( cost < bestCost )
            {
                bestCost = cost;
                bestT = semis;
                bestMove = ShiftCost * fabsf( static_cast<float>( t ) ) + OctaveCost * fabsf( static_cast<float>( k ) );
            }
        }
        const float u = unit01( hash2( r.m_seed, static_cast<unsigned int>( i ) ) );
        const float draw = temperature * ( -__logf( -__logf( u ) ) );
        const float score = -( bestCost + timbre ) + draw;
        if ( score > myScore )
        {
            myScore = score;
            myUnit = i;
            mySemis = bestT;
            myMove = bestMove;
            myDraw = draw;
        }
    }
    if ( r.m_flags & REQ_PATH )
    {   // a strand (25.12.2026): the threads' winners -- 256 places all over the palette -- against each other by the
        // whole stretch each would read, with the dice they had
        if ( tid < 12 )
        {
            float rub = 0.0f;
            for ( int k = 0; k < 12 && tmpl[tid] < ForeignEdge; ++k )
            {
                const int up = ( k - tid + 12 ) % 12, apart = min( up, 12 - up );
                if ( tmpl[k] >= ForeignEdge )
                    rub = fmaxf( rub, apart == 1 ? 1.0f : apart == 6 ? 0.5f : apart == 2 ? 0.3f : 0.0f );
            }
            rubs[tid] = rub;
        }
        __syncthreads();
        if ( myUnit >= 0 )
            myScore = PathDice * myDraw - myMove -
                      pathCost( r, tmpl, rubs, units, clips, myUnit, mySemis, harmonic, tonalAsk, foreignCost );
    }
    bestScore[tid] = myScore;
    bestUnit[tid] = myUnit;
    bestSemis[tid] = mySemis;
    __syncthreads();
    for ( int half = SelectThreads / 2; half > 0; half >>= 1 )
    {
        if ( tid < half && bestScore[tid + half] > bestScore[tid] )
        {
            bestScore[tid] = bestScore[tid + half];
            bestUnit[tid] = bestUnit[tid + half];
            bestSemis[tid] = bestSemis[tid + half];
        }
        __syncthreads();
    }
    const int ui = bestUnit[0];   // every thread reads the winner: alignStart wants them all
    if ( ui < 0 )
    {
        if ( tid != 0 ) return;
        grains[r.m_slot].m_length = 0;
        choices[blockIdx.x] = { -1, -1, 0.0f, -1e30f };
        return;
    }
    const float4   d = units[UnitWords * ui + 3];
    const int4     e = reinterpret_cast<const int4 *>( units )[UnitWords * ui + 4];
    const float4   pu = units[UnitWords * ui + 5];
    const DevClip &c = clips[e.x];
    double         at = e.y;
    const float    jitter = ( unit01( hash2( r.m_seed, 0x5B4A7u ) ) * 2.0f - 1.0f ) * r.m_spray * c.m_rate;
    at += jitter;
    if ( !c.m_loop ) at = fmin( fmax( at, 0.0 ), static_cast<double>( max( 0, c.m_frames - 1 ) ) );
    // exact tuning (Phase 7.2): the unit's own distance from equal temperament comes off, so a unit 40 cents sharp
    // lands where its note is asked, not 40 cents beside it; the followers read on with it
    const float semis = bestSemis[0] - 0.01f * pu.x;
    float cohere = 1.0f;
    at = alignStart( r, c, audio, at, semis, r.m_length, fs, red, cohere );   // every thread
    if ( tid != 0 ) return;
    const float  gain = d.w * presTrim( pu.z, semis, r.m_bright );
    const double used = bear( grains[r.m_slot], r, c, at, semis, gain * cohere, gen, fs, units );
    // an anchor, or a strand's grain that chose (its first, or one whose strand had nothing to read on from)
    if ( haveStream && ( r.m_flags & ( REQ_ANCHOR | REQ_STRAND ) ) )
    {
        DevStream &st = streams[s];
        st.m_pos = ( r.m_flags & REQ_STRAND ) ? used : static_cast<double>( e.y );   // a strand scans from its start
        st.m_clip = e.x;
        st.m_gen = gen;
        st.m_semis = semis;
        st.m_gain = gain;
        st.m_last = used;
        st.m_lastRate = grainRate( r, c, semis, fs );
    }
    choices[blockIdx.x] = { ui, e.x, semis + r.m_cents * 0.01f, bestScore[0] };
}

/**
 * @brief Renders the live grains: a block per GrainsPerBlock slots, a thread per sample; writes the block's partial
 *        sums and moves its grains on by a block.
 * @param[in,out] grains     the slots
 * @param[in]     highWater  one past the highest slot in use
 * @param[in]     audio0     generation 0's audio, 16-bit stereo frames
 * @param[in]     audio1     generation 1's
 * @param[out]    partial    OutChannels x n per block
 * @param[in]     mix        the layers' mixer (18.12.2026): each layer's gain at the block's start and end (Mix only)
 * @tparam        Mix        false: every layer at one, the kernel as it always was; true: each grain scaled by its
 *                           layer's gain on the line across the block, a layer silent all through skipped
 */
template <bool Mix>
__global__ void renderKernel( DevGrain *__restrict__ grains, int highWater, const short2 *__restrict__ audio0,
                              const short2 *__restrict__ audio1, float *__restrict__ partial, LayerGains mix )
{
    __shared__ DevGrain sg[GrainsPerBlock];
    const int           n = blockDim.x;
    const int           i = threadIdx.x;
    const int           first = blockIdx.x * GrainsPerBlock;
    for ( int t = i; t < GrainsPerBlock; t += n )
    {
        const int slot = first + t;
        if ( slot < highWater )
            sg[t] = grains[slot];
        else
            sg[t].m_length = 0;
    }
    __syncthreads();
    float nl = 0.0f, nr = 0.0f, fl = 0.0f, fr = 0.0f, gl = 0.0f, gr = 0.0f, cl = 0.0f, cr = 0.0f;
    for ( int g = 0; g < GrainsPerBlock; ++g )
    {
        const DevGrain &G = sg[g];
        if ( G.m_length <= 0 ) continue;
        const int a = G.m_age + i;
        if ( a < 0 || a >= G.m_length ) continue;
        [[maybe_unused]] float gm = 1.0f;   // the mixer's gain on this grain's layer (Mix)
        if constexpr ( Mix )
        {
            const int   k = ( G.m_bus >> GrainGroupShift ) & ( GrainGroups - 1 );
            const float g0 = mix.m_from[k], g1 = mix.m_to[k];
            if ( g0 == 0.0f && g1 == 0.0f ) continue;
            gm = g0 + ( g1 - g0 ) * static_cast<float>( i + 1 ) / static_cast<float>( n );
        }
        const int bus = G.m_bus & 0xff;
        const float w = window( ( static_cast<float>( a ) + 0.5f ) / static_cast<float>( G.m_length ), G.m_shape, G.m_flat );
        const float p = G.m_frac + G.m_inc * static_cast<float>( i );
        const float pf = floorf( p );
        const float f = p - pf;
        int         idx = G.m_base + static_cast<int>( pf );
        int         idx1 = idx + 1;
        if ( G.m_loop )
        {
            const int span = G.m_hi - G.m_lo;
            idx = G.m_lo + ( ( ( idx - G.m_lo ) % span ) + span ) % span;
            idx1 = idx + 1 >= G.m_hi ? G.m_lo : idx + 1;
        }
        else if ( idx < G.m_lo || idx1 >= G.m_hi )
            continue;
        const short2 *au = G.m_gen ? audio1 : audio0;
        const short2  s0 = au[idx], s1 = au[idx1];
        float         l = ( static_cast<float>( s0.x ) + f * static_cast<float>( s1.x - s0.x ) ) * ( 1.0f / 32767.0f );
        float         r = ( static_cast<float>( s0.y ) + f * static_cast<float>( s1.y - s0.y ) ) * ( 1.0f / 32767.0f );
        const float   m = 0.5f * ( l + r ), sd = 0.5f * ( l - r ) * G.m_width;
        l = ( m + sd ) * w;
        r = ( m - sd ) * w;
        if constexpr ( Mix )
        {
            l *= gm;
            r *= gm;
        }
        if ( bus == 1 )
        {   // the floor: on its own bus, so that its level can be set by what the rest holds (FloorMatch)
            gl += G.m_gainL * l;
            gr += G.m_gainR * r;
            continue;
        }
        const float nearShare = 1.0f - G.m_far;
        if ( bus == 2 )
        {   // a near voice (Phase 7.3): its near share past the blur and the ensemble
            cl += nearShare * G.m_gainL * l;
            cr += nearShare * G.m_gainR * r;
        }
        else
        {
            nl += nearShare * G.m_gainL * l;
            nr += nearShare * G.m_gainR * r;
        }
        fl += G.m_far * G.m_gainL * l;
        fr += G.m_far * G.m_gainR * r;
    }
    float *out = partial + static_cast<size_t>( blockIdx.x ) * OutChannels * n;
    out[i] = nl;
    out[n + i] = nr;
    out[2 * n + i] = fl;
    out[3 * n + i] = fr;
    out[4 * n + i] = gl;
    out[5 * n + i] = gr;
    out[6 * n + i] = cl;
    out[7 * n + i] = cr;
    __syncthreads();
    for ( int t = i; t < GrainsPerBlock; t += n )
    {
        const int slot = first + t;
        if ( slot >= highWater || sg[t].m_length <= 0 ) continue;
        DevGrain   &G = grains[slot];
        const int   age = sg[t].m_age + n;
        const float p = sg[t].m_frac + sg[t].m_inc * static_cast<float>( n );
        const float pf = floorf( p );
        int         base = sg[t].m_base + static_cast<int>( pf );
        if ( sg[t].m_loop )
        {
            const int span = sg[t].m_hi - sg[t].m_lo;
            base = sg[t].m_lo + ( ( ( base - sg[t].m_lo ) % span ) + span ) % span;
        }
        G.m_base = base;
        G.m_frac = p - pf;
        G.m_age = age;
        if ( age >= sg[t].m_length ) G.m_length = 0;
    }
}

/**
 * @brief Sums the render blocks' partial sums into the output (a block per channel, a thread per sample).
 * @param[in]  partial  OutChannels x n per render block
 * @param[in]  blocks   how many render blocks
 * @param[out] out      OutChannels x n
 */
__global__ void sumKernel( const float *__restrict__ partial, int blocks, float *__restrict__ out )
{
    const int n = blockDim.x, ch = blockIdx.x, i = threadIdx.x;
    float     s = 0.0f;
    for ( int b = 0; b < blocks; ++b ) s += partial[( static_cast<size_t>( b ) * OutChannels + ch ) * n + i];
    out[ch * n + i] = s;
}

/**
 * @brief Whether a CUDA call succeeded; the reason goes into error when not.
 * @param[in]  e      the result
 * @param[in]  what   the call
 * @param[out] error  receives the reason (may be null)
 * @return true on success
 */
bool ok( cudaError_t e, const char *what, std::string *error )
{
    if ( e == cudaSuccess ) return true;
    if ( error ) *error = std::string( what ) + ": " + cudaGetErrorString( e );
    return false;
}
}   // namespace

/** @brief Everything on the device, and the pinned buffers that feed it. */
struct GrainEngine::Impl
{
    GrainConfig    m_cfg;                       ///< the layout
    cudaDeviceProp m_props{};                   ///< the card
    cudaStream_t   m_stream = nullptr;          ///< the blocks' stream (high priority)
    cudaStream_t   m_copy = nullptr;            ///< the corpus's stream (low priority)
    cudaEvent_t    m_evStart = nullptr;         ///< a block's start
    cudaEvent_t    m_evStop = nullptr;          ///< its end
    DevGrain      *m_grains = nullptr;          ///< the slots
    DevStream     *m_streams = nullptr;         ///< the voices' last grains
    GrainRequest  *m_dReq = nullptr;            ///< the requests on the device
    GrainChoice   *m_dChoice = nullptr;         ///< the choices on the device
    float         *m_partial = nullptr;         ///< the render blocks' partial sums
    float         *m_dOut = nullptr;            ///< the output on the device
    GrainRequest  *m_hReq = nullptr;            ///< pinned requests
    GrainChoice   *m_hChoice = nullptr;         ///< pinned choices
    float         *m_hOut = nullptr;            ///< pinned output
    unsigned char *m_staging = nullptr;         ///< pinned staging for the corpus
    short2        *m_audio[2] = {};             ///< the generations' audio
    float4        *m_units[2] = {};             ///< their units
    DevClip       *m_clips[2] = {};             ///< their clips
    int            m_nUnits[2] = {};            ///< units per generation
    size_t         m_maxUnits = 0;              ///< units a generation can hold
    int            m_lastCount = 0;             ///< requests of the last block
    float          m_gpuMs = 0.0f;              ///< the last block's time
    std::string    m_failure;                   ///< what CUDA said when a block failed
    bool           m_dead = false;              ///< and said again when asked once more

    /**
     * @brief Copies host memory to the device through the pinned staging buffer on the copy stream.
     * @param[out] dst    device memory
     * @param[in]  src    host memory
     * @param[in]  bytes  how much
     * @param[in]  stop   looked at before every piece (may be null)
     * @return the result; cudaErrorNotReady when it was told to stop
     */
    cudaError_t stage( void *dst, const void *src, size_t bytes, const std::atomic<bool> *stop )
    {
        for ( size_t done = 0; done < bytes; )
        {
            if ( stop != nullptr && stop->load() ) return cudaErrorNotReady;
            const size_t len = std::min( StagingBytes, bytes - done );
            std::memcpy( m_staging, static_cast<const unsigned char *>( src ) + done, len );
            cudaError_t e = cudaMemcpyAsync( static_cast<unsigned char *>( dst ) + done, m_staging, len,
                                             cudaMemcpyHostToDevice, m_copy );
            if ( e == cudaSuccess ) e = cudaStreamSynchronize( m_copy );
            if ( e != cudaSuccess ) return e;
            done += len;
        }
        return cudaSuccess;
    }

    /** @brief Frees everything. */
    void free()
    {
        if ( m_stream ) cudaStreamSynchronize( m_stream );
        if ( m_copy ) cudaStreamSynchronize( m_copy );
        for ( void *p : { static_cast<void *>( m_grains ), static_cast<void *>( m_streams ), static_cast<void *>( m_dReq ),
                          static_cast<void *>( m_dChoice ), static_cast<void *>( m_partial ), static_cast<void *>( m_dOut ),
                          static_cast<void *>( m_audio[0] ), static_cast<void *>( m_audio[1] ),
                          static_cast<void *>( m_units[0] ), static_cast<void *>( m_units[1] ),
                          static_cast<void *>( m_clips[0] ), static_cast<void *>( m_clips[1] ) } )
            if ( p ) cudaFree( p );
        for ( void *p : { static_cast<void *>( m_hReq ), static_cast<void *>( m_hChoice ), static_cast<void *>( m_hOut ),
                          static_cast<void *>( m_staging ) } )
            if ( p ) cudaFreeHost( p );
        if ( m_evStart ) cudaEventDestroy( m_evStart );
        if ( m_evStop ) cudaEventDestroy( m_evStop );
        if ( m_stream ) cudaStreamDestroy( m_stream );
        if ( m_copy ) cudaStreamDestroy( m_copy );
    }
};

GrainEngine::GrainEngine() = default;

GrainEngine::~GrainEngine()
{
    close();
}

bool GrainEngine::open( const GrainConfig &config, std::string *error )
{
    close();
    const int n = config.blockSize;
    if ( n < 32 || n > 256 || ( n & ( n - 1 ) ) != 0 )
    {
        if ( error ) *error = "blockSize must be a power of two, 32 .. 256";
        return false;
    }
    int count = 0;
    if ( !ok( cudaGetDeviceCount( &count ), "cudaGetDeviceCount", error ) ) return false;
    if ( count < 1 )
    {
        if ( error ) *error = "no CUDA device";
        return false;
    }
    cudaSetDeviceFlags( config.spinWait ? cudaDeviceScheduleSpin : cudaDeviceScheduleBlockingSync );
    cudaGetLastError();
    auto im = std::make_unique<Impl>();
    Impl &d = *im;
    d.m_cfg = config;
    d.m_cfg.maxGrains = ( std::max( config.maxGrains, GrainsPerBlock ) + GrainsPerBlock - 1 ) / GrainsPerBlock * GrainsPerBlock;
    d.m_maxUnits = config.corpusBytes / 4 / UnitHop + 4096;
    bool good = ok( cudaSetDevice( 0 ), "cudaSetDevice", error ) &&
                ok( cudaGetDeviceProperties( &d.m_props, 0 ), "cudaGetDeviceProperties", error );
    if ( cudaFuncAttributes attr{}; good && cudaFuncGetAttributes( &attr, renderKernel<false> ) != cudaSuccess )
    {
        cudaGetLastError();
        if ( error )
            *error = std::string( d.m_props.name ) + " (compute " + std::to_string( d.m_props.major ) + "." +
                     std::to_string( d.m_props.minor ) + ") is not among the cards this build is made for";
        return false;
    }
    int lo = 0, hi = 0;
    const size_t blocks = static_cast<size_t>( d.m_cfg.maxGrains / GrainsPerBlock );
    good = good && ok( cudaDeviceGetStreamPriorityRange( &lo, &hi ), "cudaDeviceGetStreamPriorityRange", error ) &&
           ok( cudaStreamCreateWithPriority( &d.m_stream, cudaStreamNonBlocking, hi ), "stream", error ) &&
           ok( cudaStreamCreateWithPriority( &d.m_copy, cudaStreamNonBlocking, lo ), "copy stream", error ) &&
           ok( cudaEventCreate( &d.m_evStart ), "event", error ) &&
           ok( cudaEventCreateWithFlags( &d.m_evStop, config.spinWait ? cudaEventDefault : cudaEventBlockingSync ),
               "event", error ) &&
           ok( cudaMalloc( &d.m_grains, sizeof( DevGrain ) * d.m_cfg.maxGrains ), "grains", error ) &&
           ok( cudaMemset( d.m_grains, 0, sizeof( DevGrain ) * d.m_cfg.maxGrains ), "grains", error ) &&
           ok( cudaMalloc( &d.m_streams, sizeof( DevStream ) * std::max( 1, config.maxStreams ) ), "streams", error ) &&
           ok( cudaMalloc( &d.m_dReq, sizeof( GrainRequest ) * config.maxRequests ), "requests", error ) &&
           ok( cudaMalloc( &d.m_dChoice, sizeof( GrainChoice ) * config.maxRequests ), "choices", error ) &&
           ok( cudaMalloc( &d.m_partial, sizeof( float ) * OutChannels * n * blocks ), "partial", error ) &&
           ok( cudaMalloc( &d.m_dOut, sizeof( float ) * OutChannels * n ), "out", error ) &&
           ok( cudaHostAlloc( &d.m_hReq, sizeof( GrainRequest ) * config.maxRequests, cudaHostAllocDefault ), "pinned", error ) &&
           ok( cudaHostAlloc( &d.m_hChoice, sizeof( GrainChoice ) * config.maxRequests, cudaHostAllocDefault ), "pinned", error ) &&
           ok( cudaHostAlloc( &d.m_hOut, sizeof( float ) * OutChannels * n, cudaHostAllocDefault ), "pinned", error ) &&
           ok( cudaHostAlloc( &d.m_staging, StagingBytes, cudaHostAllocDefault ), "pinned", error );
    for ( int g = 0; good && g < 2; ++g )
        good = ok( cudaMalloc( &d.m_audio[g], std::max<size_t>( config.corpusBytes, 4 ) ), "corpus audio", error ) &&
               ok( cudaMalloc( &d.m_units[g], sizeof( CorpusUnit ) * d.m_maxUnits ), "corpus units", error ) &&
               ok( cudaMalloc( &d.m_clips[g], sizeof( DevClip ) * MaxClipsPerGen ), "corpus clips", error );
    if ( !good )
    {
        d.free();
        return false;
    }
    m = std::move( im );
    clearGrains();
    return true;
}

void GrainEngine::close()
{
    if ( m ) m->free();
    m.reset();
}

bool GrainEngine::isOpen() const
{
    return m != nullptr;
}

const GrainConfig &GrainEngine::config() const
{
    static const GrainConfig none;
    return m ? m->m_cfg : none;
}

std::string GrainEngine::deviceName() const
{
    return m ? std::string( m->m_props.name ) : std::string();
}

bool GrainEngine::upload( const CorpusData &corpus, int gen, std::string *error, const std::atomic<bool> *stop )
{
    if ( !m || gen < 0 || gen > 1 ) return false;
    Impl &d = *m;
    const size_t bytes = corpus.m_audio.size() * sizeof( std::int16_t );
    if ( bytes > d.m_cfg.corpusBytes || corpus.m_units.size() > d.m_maxUnits || corpus.m_clips.size() > MaxClipsPerGen )
    {
        if ( error ) *error = "the corpus does not fit (" + std::to_string( bytes >> 20 ) + " MB)";
        return false;
    }
    std::vector<DevClip> clips( corpus.m_clips.size() );
    for ( size_t i = 0; i < clips.size(); ++i )
        clips[i] = { static_cast<int>( corpus.m_clips[i].m_offset ), static_cast<int>( corpus.m_clips[i].m_frames ),
                     static_cast<float>( corpus.m_clips[i].m_rate ), corpus.m_clips[i].m_loop ? 1 : 0,
                     corpus.m_clips[i].m_firstUnit, corpus.m_clips[i].m_units };
    d.m_nUnits[gen] = 0;   // nothing chooses from it while it changes
    const bool good =
        ok( d.stage( d.m_audio[gen], corpus.m_audio.data(), bytes, stop ), "upload audio", error ) &&
        ok( d.stage( d.m_units[gen], corpus.m_units.data(), corpus.m_units.size() * sizeof( CorpusUnit ), stop ),
            "upload units", error ) &&
        ok( d.stage( d.m_clips[gen], clips.data(), clips.size() * sizeof( DevClip ), stop ), "upload clips", error );
    if ( good ) d.m_nUnits[gen] = static_cast<int>( corpus.m_units.size() );
    return good;
}

int GrainEngine::units( int gen ) const
{
    return m && gen >= 0 && gen < 2 ? m->m_nUnits[gen] : 0;
}

bool GrainEngine::render( const GrainRequest *requests, int count, int highWater, float *out, const float *layerFrom,
                          const float *layerTo )
{
    const int n = m ? m->m_cfg.blockSize : 0;
    if ( !m )
    {
        return false;
    }
    Impl &d = *m;
    count = std::clamp( count, 0, d.m_cfg.maxRequests );
    highWater = std::clamp( highWater, 0, d.m_cfg.maxGrains );
    d.m_lastCount = count;
    cudaEventRecord( d.m_evStart, d.m_stream );
    if ( count > 0 )
    {
        std::memcpy( d.m_hReq, requests, sizeof( GrainRequest ) * count );
        cudaMemcpyAsync( d.m_dReq, d.m_hReq, sizeof( GrainRequest ) * count, cudaMemcpyHostToDevice, d.m_stream );
        for ( int phase = 0; phase < 2; ++phase )
            chooseKernel<<<count, SelectThreads, 0, d.m_stream>>>(
                d.m_dReq, d.m_units[0], d.m_units[1], d.m_nUnits[0], d.m_nUnits[1], d.m_clips[0], d.m_clips[1],
                d.m_grains, d.m_streams, d.m_cfg.maxStreams, d.m_dChoice, static_cast<float>( d.m_cfg.sampleRate ),
                std::clamp( BlockBudget / count, LeastCap, SearchCap ), phase, d.m_audio[0], d.m_audio[1] );
        cudaMemcpyAsync( d.m_hChoice, d.m_dChoice, sizeof( GrainChoice ) * count, cudaMemcpyDeviceToHost, d.m_stream );
    }
    const int blocks = ( highWater + GrainsPerBlock - 1 ) / GrainsPerBlock;
    if ( blocks > 0 )
    {
        LayerGains mix{};
        bool       mixing = false;   // the mixer at rest (every layer at one at both ends) runs the kernel as before
        for ( int k = 0; k < GrainGroups; ++k )
        {
            mix.m_from[k] = layerFrom != nullptr ? layerFrom[k] : 1.0f;
            mix.m_to[k] = layerTo != nullptr ? layerTo[k] : 1.0f;
            mixing = mixing || mix.m_from[k] != 1.0f || mix.m_to[k] != 1.0f;
        }
        if ( mixing )
            renderKernel<true>
                <<<blocks, n, 0, d.m_stream>>>( d.m_grains, highWater, d.m_audio[0], d.m_audio[1], d.m_partial, mix );
        else
            renderKernel<false>
                <<<blocks, n, 0, d.m_stream>>>( d.m_grains, highWater, d.m_audio[0], d.m_audio[1], d.m_partial, mix );
        sumKernel<<<OutChannels, n, 0, d.m_stream>>>( d.m_partial, blocks, d.m_dOut );
        cudaMemcpyAsync( d.m_hOut, d.m_dOut, sizeof( float ) * OutChannels * n, cudaMemcpyDeviceToHost, d.m_stream );
    }
    cudaEventRecord( d.m_evStop, d.m_stream );
    cudaError_t       e = cudaEventSynchronize( d.m_evStop );
    const cudaError_t before = cudaGetLastError();   // what an earlier call of the block ran into
    if ( e == cudaSuccess ) e = before;
    if ( e != cudaSuccess )
    {   // a driver reset or a lost card answers every further call with an error (25.12.2026); anything else passes
        d.m_failure = cudaGetErrorString( e );
        d.m_dead = cudaStreamSynchronize( d.m_stream ) != cudaSuccess;
        cudaGetLastError();
        return false;
    }
    cudaEventElapsedTime( &d.m_gpuMs, d.m_evStart, d.m_evStop );
    if ( blocks > 0 )
        std::memcpy( out, d.m_hOut, sizeof( float ) * OutChannels * n );
    else
        std::fill( out, out + OutChannels * n, 0.0f );
    return true;
}

const GrainChoice *GrainEngine::choices() const
{
    return m ? m->m_hChoice : nullptr;
}

std::string GrainEngine::failure() const
{
    return m ? m->m_failure : std::string();
}

bool GrainEngine::dead() const
{
    return m && m->m_dead;
}

void GrainEngine::clearGrains()
{
    if ( !m ) return;
    cudaStreamSynchronize( m->m_stream );
    cudaMemset( m->m_grains, 0, sizeof( DevGrain ) * m->m_cfg.maxGrains );
    std::vector<DevStream> none( static_cast<size_t>( std::max( 1, m->m_cfg.maxStreams ) ) );
    for ( auto &s : none ) s = { 0.0, -1, -1, 0.0f, 1.0f, 0.0, 0.0f };
    cudaMemcpy( m->m_streams, none.data(), sizeof( DevStream ) * none.size(), cudaMemcpyHostToDevice );
}

float GrainEngine::lastGpuMs() const
{
    return m ? m->m_gpuMs : 0.0f;
}

}   // namespace granular
