/**
 * @file Sky.h
 * @brief Four sounds of space on the CPU (02.12.2026), added to the near and far planes before the effects: Saturn's
 *        radio chirping, the Perseus cluster's groan, a star's light curve, the interstellar plasma's hum.
 *
 * Rene, after Empyrean's four (a pulsar, meteors, the primordial sound, ring particles): "Mach das bitte auch noch fuer
 * die anderen beiden Ambient-Synths" -- and then "Wir brauchen nicht unbedingt ueberall dieselben Quellentypen,
 * Abwechslung ist Trumpf". So Zodiacal's are its own: what spacecraft and telescopes heard and NASA made audible --
 * Cassini's Saturn kilometric radiation, the pressure waves round the Perseus cluster's black hole, Kepler's light
 * curves, Voyager's interstellar plasma. On their own dice, so none of them moves the grains' or the conductors'.
 * @author Rene Weller
 */
#pragma once

#include "granular/Dsp.h"

#include <array>
#include <cstdint>
#include <functional>

namespace granular
{

/** @brief The four sounds' knobs, as the engine reads them once a block. */
struct SkyParams
{
    float m_saturn = 0.0f;          ///< 0 .. 1: Saturn's radio, its level
    float m_saturnRate = 8.0f;      ///< /s: chirps in a storm
    float m_saturnBand = 0.0f;      ///< oct: the band against C6
    float m_saturnStorms = 0.5f;    ///< 0 .. 1: how much it comes in storms (0: steady)
    float m_perseus = 0.0f;         ///< 0 .. 1: the Perseus groan, its level
    float m_perseusSwell = 24.0f;   ///< s: between its pressure waves
    float m_perseusBend = 0.4f;     ///< 0 .. 1: how far its voices bend
    float m_kepler = 0.0f;          ///< 0 .. 1: a star's light curve, its level
    float m_keplerTransit = 40.0f;  ///< s: between its planet's transits
    float m_keplerDepth = 0.5f;     ///< 0 .. 1: how deep a transit dips
    float m_keplerFlares = 1.0f;    ///< /min: flares
    float m_plasma = 0.0f;          ///< 0 .. 1: the interstellar plasma's hum, its level
    float m_plasmaWidth = 0.3f;     ///< 0 .. 1: its band's width
    float m_plasmaEvents = 0.5f;    ///< /min: shocks arriving
};

/** @brief The four sounds of space (see the file comment). */
class Sky
{
public:
    /**
     * @brief Sets the rate and the dice and forgets everything sounding.
     * @param[in] sampleRate  the engine's rate
     * @param[in] seed        the engine's seed (the sounds' dice are their own stream of it)
     */
    void prepare( double sampleRate, std::uint64_t seed );
    /**
     * @brief Adds a block of the four sounds.
     * @param[in]     p          the knobs
     * @param[in]     freqOf     a MIDI note's frequency in the tuning
     * @param[in]     chord      the notes the conductors sound (a pitch class of them is a note of the chord)
     * @param[in]     chordCount how many
     * @param[in]     rootPc     the scale's root, a pitch class
     * @param[in]     level      a voice's level: what the sounds' own levels are against
     * @param[in,out] nl         the near plane, left
     * @param[in,out] nr         the near plane, right
     * @param[in,out] fl         the far plane, left
     * @param[in,out] fr         the far plane, right
     * @param[in]     n          samples
     */
    void render( const SkyParams &p, const std::function<double( int )> &freqOf, const int *chord, int chordCount,
                 int rootPc, float level, float *nl, float *nr, float *fl, float *fr, int n );

private:
    /**
     * @brief A note of the chord near a register: one of its pitch classes (the root's where none sounds), drawn on
     *        the sounds' dice, in the octave nearest `around`.
     * @param[in] around  the register, MIDI
     * @return the note
     */
    int chordNoteNear( double around );
    void saturn( const SkyParams &sp, float k0, float *L, float *R, int n );    ///< Saturn's radio (Sky.cpp)
    void perseus( const SkyParams &sp, float k0, float *L, float *R, float *FL, float *FR, int n );   ///< the groan
    void kepler( const SkyParams &sp, float k0, float *L, float *R, int n );    ///< the light curve
    void plasma( const SkyParams &sp, float k0, float *FL, float *FR, int n ); ///< the plasma's hum

    /** @brief One of Saturn's chirps: an arc from a note of the chord. */
    struct Chirp
    {
        bool   m_on = false;    ///< sounding
        double m_t = 0.0;       ///< s into it
        double m_len = 0.2;     ///< s it lasts
        double m_f0 = 1000.0;   ///< Hz where it starts
        double m_bend = 0.1;    ///< oct it moves at its turn (up or down)
        double m_arch = 0.5;    ///< where it turns back, 0 .. 1 (1: it never does)
        double m_phase = 0.0;   ///< 0 .. 1
        float  m_amp = 0.0f;    ///< its loudness
        float  m_pan = 0.0f;    ///< -1 .. 1
    };

    double                m_fs = DefaultSampleRate;        ///< the rate
    Rng                   m_rng;                 ///< the sounds' own dice
    const std::function<double( int )> *m_freqOf = nullptr;   ///< the tuning, during render()
    const int            *m_chord = nullptr;     ///< the chord, during render()
    int                   m_chordCount = 0;      ///< its notes
    int                   m_rootPc = 0;          ///< the root, during render()
    std::array<Chirp, 24> m_chirps{};            ///< Saturn's chirps sounding
    double                m_chirpWait = 0.0;     ///< s until the next
    float                 m_storm = 0.0f;        ///< the storms' slow walk
    double                m_groanPh[3] = {};     ///< the groan's three voices' phases, 0 .. 1
    float                 m_groanBend[3] = {};   ///< their bends' slow walks
    float                 m_groanLp[2][2] = {};  ///< its low pass, two poles, per ear
    double                m_swellClock = 0.0;    ///< 0 .. 1 through a pressure wave
    double                m_starPh[3] = {};      ///< the star's tone's phases (its note, the fifth, the octave)
    int                   m_starNote = -1;       ///< the star's note (chosen anew after each transit)
    double                m_transitClock = 0.0;  ///< s since the last transit began
    float                 m_flare = 0.0f;        ///< a flare's brightening, decaying
    double                m_flareWait = 30.0;    ///< s until the next flare
    float                 m_granule = 0.0f;      ///< the granulation's flicker (a fast walk)
    double                m_plasmaPh = 0.0;      ///< the plasma tone's phase
    float                 m_plasmaZ[2][2] = {};  ///< its band's resonator, per ear
    int                   m_plasmaNote = -1;     ///< its note
    double                m_eventWait = 60.0;    ///< s until the next shock
    double                m_eventT = -1.0;       ///< s into a shock's event (-1: none)
    float                 m_plasmaWalk = 0.0f;   ///< its width's slow breath
};

}   // namespace granular
