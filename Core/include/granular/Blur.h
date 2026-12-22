/**
 * @file Blur.h
 * @brief The Blur (13.11.2026): Noctuary's Nebula on the near plane -- the grains' attacks wiped into texture, so one
 *        grain flows into the next -- and the Fourier transforms it runs on.
 *
 * Copied from Noctuary `Core/include/ambient/Cosmos.h` (Fft, RealFft, Nebula; 13.11.2026); namespace granular.
 * @author Rene Weller
 */
#pragma once
#include "Dsp.h"
#include <vector>

namespace granular
{

/**
 * @brief A complex radix-2 FFT of a fixed power-of-two size, in place, with its tables built once.
 *
 * Stateless after construction, so one instance may be shared by any number of callers and
 * threads. The forward transform turns by e^-i, the inverse by e^+i and divides by n, so the round
 * trip returns what went in. For a real signal use RealFft, which does the same for half the work.
 *
 * On x86-64 eight butterflies go at a time and two stages in one pass over the array (22.12.2026: it was a sixth of a
 * preset's render). The arithmetic of each butterfly and their order are the plain loop's, without fused operations,
 * so the result is the plain loop's to the bit.
 */
class Fft
{
public:
    /**
     * @brief Builds the twiddle and bit-reversal tables for a size.
     * @param[in] n  the transform length, a power of two (2048 by default)
     */
    explicit Fft( int n = 2048 );
    /**
     * @brief Transforms in place.
     * @param[in,out] re       n real parts, replaced by the spectrum's (or the signal's, on the way back)
     * @param[in,out] im       n imaginary parts, likewise
     * @param[in]     inverse  false for the forward transform, true for the inverse scaled by 1 / n
     */
    void transform( float *re, float *im, bool inverse ) const;
    /**
     * @brief The transform length.
     * @return  n as given to the constructor
     */
    int size() const { return m_n; }

private:
    int                m_n;     ///< the transform length
    std::vector<float> m_cos,   ///< cos(pi k / h) at h + k, k = 0 .. h - 1, for every half length h: one run a stage
        m_sin;                  ///< the sines, laid out the same way
    std::vector<int> m_swap;    ///< the bit reversal: the pairs (i, j) that change places, one after the other
};

/**
 * @brief The same spectrum for half the work, when the signal is real -- which in this instrument it
 *        always is (13.09.2026).
 *
 * VTune on the dearest preset of the library put Fft::transform at 2.16
 * seconds of processor against 0.32 for the next thing on the list, and every one of its callers
 * had just written a row of zeros into the imaginary half: the Nebula, the shifter, the Memory,
 * the spectral source. Going back the other way they all build a spectrum that is conjugate
 * symmetric on purpose, so that direction was paying twice as well.
 *
 * The method is the textbook one. N real samples are read as N/2 COMPLEX ones by taking them in
 * pairs, z[k] = x[2k] + i x[2k+1]; one complex transform of half the length then holds the even
 * and the odd samples' spectra folded together, and they come apart again with one rotation per
 * bin: X[k] = (Z[k] + conj(Z[M-k]))/2 - i (Z[k] - conj(Z[M-k]))/2 * e^(-2 pi i k / N). The
 * inverse undoes exactly that and hands the pairs back.
 *
 * `x` may be the same array as `re` -- every write lands on a bin that step has already read --
 * which is what lets a caller keep the one buffer it had.
 *
 * The inverse keeps a scratch half, so an instance is one thread's (Fft itself is stateless and
 * may be shared; this is not). It is there because the last step of the inverse interleaves two
 * half-length arrays into one, and that shuffle cannot be done in place by walking it either way:
 * writing the pair for index k lands on m + (2k - m), which is the imaginary part index 2k - m
 * still has to read. Measured the hard way -- the round trip came back 1, 5, 3, 7, 5, 7, 7, 8 for
 * 1 to 8, every odd sample taken from two places further on.
 */
class RealFft
{
public:
    /**
     * @brief Builds the half-length complex transform, the rotation table and the scratch half.
     * @param[in] n  the real transform length, a power of two (2048 by default)
     */
    explicit RealFft( int n = 2048 );
    /**
     * @brief The transform length.
     * @return  n as given to the constructor
     */
    int size() const { return m_n; }
    /**
     * @brief The forward transform of a real signal.
     *
     * x[0 .. n-1] real in; re/im[0 .. n/2] out. The bins above n/2 are filled with the conjugate
     * mirror as well, so a caller that walks the whole array reads what Fft would have left there.
     * @param[in]     x   n real samples; may be the same array as re
     * @param[in,out] re  n floats, receives the real parts of the spectrum
     * @param[in,out] im  n floats, receives the imaginary parts
     */
    void forward( const float *x, float *re, float *im ) const;
    /**
     * @brief The inverse transform back to a real signal, using the instance's own scratch half.
     *
     * re/im[0 .. n/2] in (whatever is above n/2 is ignored); x[0 .. n-1] real out. The scaling is
     * Fft's: the round trip returns what went in.
     * @param[in]     re  the real parts of the spectrum
     * @param[in]     im  the imaginary parts
     * @param[in,out] x   n floats, receives the signal; may be the same array as re
     */
    void inverse( const float *re, const float *im, float *x ) const { inverse( re, im, x, m_work.data() ); }
    /**
     * @brief The inverse transform with the scratch half supplied by the caller.
     *
     * The same with the scratch half handed in -- n/2 floats, which may be the `im` array itself,
     * since every write there lands on a bin the step has read. An instance shared between voices
     * (the spectral source keeps one per size for all of them) has to take this one: the other
     * writes into the instance, and a shared instance that writes is a race waiting for the day
     * somebody renders two voices at once.
     * @param[in]     re       the real parts of the spectrum
     * @param[in]     im       the imaginary parts
     * @param[in,out] x        n floats, receives the signal; may be the same array as re
     * @param[in,out] scratch  n/2 floats of working space; may be im itself
     */
    void inverse( const float *re, const float *im, float *x, float *scratch ) const;

private:
    int                m_n;              ///< the real transform length
    Fft                m_half;           ///< the complex transform of n/2 that does the work
    std::vector<float> m_tc,             ///< cos(2 pi k / n), k = 0 .. n/2
        m_ts;                            ///< e^(-2 pi i k / n), k = 0 .. n/2 -- its sine
    mutable std::vector<float> m_work;   ///< n/2, the inverse's imaginary half; sized in the constructor
};

/**
 * @brief Gives every bin of a magnitude spectrum a phase drawn at random: re + i im = mag e^(i phi).
 *
 * What the Nebula and the stretched clip make their continuum with. One draw a bin, in the bins' order.
 * @param[in]     mag    the magnitudes; may be the same array as re
 * @param[out]    re     receives the real parts
 * @param[out]    im     receives the imaginary parts
 * @param[in]     count  the bins
 * @param[in,out] rng    the generator the phases are drawn from
 */
void scatterPhases( const float *mag, float *re, float *im, int count, Rng &rng );

/**
 * @brief STFT magnitude smearing with random phases: a Paulstretch-like texture of the input.
 *
 * Every Hop samples a Hann frame of N is transformed; each bin's magnitude is smoothed over time
 * with a coefficient set by Smear, the phases are drawn fresh at random, and the frame is
 * resynthesised and overlap-added. At Smear 0 the magnitudes follow the input, at 1 the smoother's
 * time constant is minutes and the spectrum is frozen. Wet only, N samples late.
 */
class Nebula
{
public:
    static constexpr int N = 2048,   ///< the frame length and the latency in samples
        Hop = 512;                   ///< samples between frames: a quarter of the frame
    /**
     * @brief Allocates the two channels' buffers, builds the window and seeds the phase generators.
     * @param[in] sampleRate  the engine's rate (unused: the frame is fixed in samples)
     * @param[in] seed        seeds the two channels' phase generators
     */
    void prepare( double sampleRate, uint64_t seed );
    /**
     * @brief The smear, once a block.
     * @param[in] smear  0 = follows the input, 1 = frozen
     */
    void set( float smear );
    /**
     * @brief Wet output only (latency N samples).
     * @param[in]  inL   left input, n samples
     * @param[in]  inR   right input
     * @param[out] wetL  receives n samples of the left texture
     * @param[out] wetR  receives the right
     * @param[in]  n     samples in the block
     */
    void process( const float *inL, const float *inR, float *wetL, float *wetR, int n );

private:
    /** @brief One channel's rings, spectrum and smoothed magnitudes. */
    struct Channel
    {
        std::vector<float> m_in,   ///< the input ring, N samples
            m_out,                 ///< the overlap-add output ring, 2 N samples
            m_mag,                 ///< the smoothed magnitudes, N / 2 + 1 bins
            m_re,                  ///< the frame and then its spectrum's real parts, N
            m_im;                  ///< the spectrum's imaginary parts, N
        int m_inPos = 0,           ///< samples written into `in` so far
            m_outPos = 0;          ///< samples read out of `out` so far
        Rng m_rng;                 ///< the channel's own generator for the random phases
    };
    /**
     * @brief One frame of one channel: window, transform, smooth the magnitudes, random phases, back, overlap-add.
     * @param[in,out] c  the channel
     */
    void frame( Channel &c );
    Channel            m_ch[2];            ///< left and right
    RealFft            m_fft{ N };         ///< the real transform of N
    std::vector<float> m_window;           ///< the Hann window, N samples, used on the way in and out
    int                m_hopCounter = 0;   ///< samples since the last frame; a frame runs when it reaches Hop
    float              m_alpha = 1.0f;     ///< the magnitude smoother's coefficient, (1 - smear)^2 floored at 2e-4
};

/**
 * @brief The chord mask (Phase 7.2, 19.11.2026): the far plane and the hall's send held to the partials of the notes
 *        sounding, so a chord stays a chord however the grains were drawn.
 *
 * Every Hop samples a Hann frame of N is transformed; every bin's real and imaginary part are scaled by one gain (the
 * phases are kept), and the frame goes back and is overlap-added through the same window. The gain is 1 within about
 * 30 cents of a partial (a Gaussian, at least a bin wide: a partial's window spreads it over the bins beside it), the
 * floor between partials -- FloorDb times the amount -- and 1 over Top (the tamer's business). Partials closer together
 * than the mask is wide leave the stretch between them open rather than a comb of notches. The gains glide per bin, up
 * in Rise and down in Fall, so a chord change is a cross-fade. N samples late; at amount 0 the round trip gives back
 * what went in.
 */
class ChordMask
{
public:
    static constexpr int N = 4096,          ///< the frame length and the latency in samples
        Hop = 1024,                         ///< samples between frames: a quarter of the frame
        MaxPartials = 512;                  ///< partials it holds at most
    static constexpr float Top = 5000.0f,   ///< Hz over which it stands open
        Cents = 30.0f,                      ///< a partial's Gaussian, cents
        FloorDb = -18.0f,                   ///< the floor at amount 1
        Rise = 0.3f,                        ///< seconds a bin's gain takes to open
        Fall = 1.5f;                        ///< and to close
    /**
     * @brief Allocates the two channels' rings and the gains, builds the window; the mask stands open.
     * @param[in] sampleRate  the engine's rate (the bins' width)
     */
    void prepare( double sampleRate );
    /**
     * @brief How deep, once a block.
     * @param[in] amount  0 = open, 1 = FloorDb between the partials
     */
    void set( float amount );
    /**
     * @brief The partials of the notes sounding, once a block; the gains aim at them from the next frame on.
     * @param[in] hz     their frequencies, Hz, in any order (those over Top count for nothing)
     * @param[in] count  how many (MaxPartials at most are taken)
     */
    void setPartials( const float *hz, int count );
    /**
     * @brief Masks a block in place (latency N samples).
     * @param[in,out] L  left, n samples
     * @param[in,out] R  right
     * @param[in]     n  samples in the block
     */
    void process( float *L, float *R, int n );
    /**
     * @brief A bin's current gain, for the selftest.
     * @param[in] hz  the frequency
     * @return the gain of the bin nearest to it
     */
    float gainAt( float hz ) const;

private:
    /** @brief One channel's rings and spectrum. */
    struct Channel
    {
        std::vector<float> m_in,   ///< the input ring, N samples
            m_out,                 ///< the overlap-add output ring, 2 N samples
            m_re,                  ///< the frame and then its spectrum's real parts, N
            m_im;                  ///< the spectrum's imaginary parts, N
    };
    /** @brief The gains aimed at: the partials' Gaussians over the floor, the close ones joined. */
    void aim();
    /**
     * @brief One frame of one channel: window, transform, the gains, back, window, overlap-add.
     * @param[in,out] c  the channel
     */
    void frame( Channel &c );
    Channel            m_ch[2];              ///< left and right
    RealFft            m_fft{ N };           ///< the real transform of N
    std::vector<float> m_window;             ///< the Hann window, N samples, used on the way in and out
    std::vector<float> m_gain;               ///< the bins' gains, glided, N / 2 + 1
    std::vector<float> m_aim;                ///< what they glide to
    std::vector<float> m_shape;              ///< the partials' Gaussians, 0 .. 1, N / 2 + 1
    std::vector<float> m_hz;                 ///< the partials, sorted, MaxPartials
    std::vector<float> m_next;               ///< the partials as last told, sorted, MaxPartials
    int                m_count = 0;          ///< partials in m_hz
    int                m_nextCount = 0;      ///< partials in m_next
    int                m_inPos = 0;          ///< samples written into the input rings so far
    int                m_outPos = 0;         ///< samples read out of the output rings so far
    int                m_hopCounter = 0;     ///< samples since the last frame; a frame runs when it reaches Hop
    float              m_binHz = 10.0f;      ///< a bin's width
    float              m_floor = 1.0f;       ///< the gain between partials
    float              m_aimFloor = -1.0f;   ///< the floor the aims were made for
    float              m_up = 1.0f;          ///< a gain's glide per frame, opening
    float              m_down = 1.0f;        ///< and closing
    bool               m_dirty = true;       ///< the partials changed since the aims were made
};

}   // namespace granular
