/**
 * @file Corpus.h
 * @brief The corpus: clips of Noctuary's library decoded into one block of 16-bit stereo, and every 46 ms of them
 *        described as a unit -- what a grain read from there would sound like.
 *
 * A unit is the place a grain can start. Its description is what the GPU chooses by (Grains.cu): the twelve pitch
 * classes it holds (chroma), how bright it is (spectral centroid), how noisy (spectral flatness), whether something
 * begins there (spectral flux), the gain that brings it to the corpus's level, how far it stands from equal
 * temperament, how clearly one note stands in it and its share in the presence band. Units are analysed once per clip
 * and cached under %LOCALAPPDATA%/Zodiacal/Units, so a palette loads again in the time the decoding takes.
 *
 * The pitches (Phase 7.2, 19.11.2026) are read over PitchWindow frames centred on the unit by a harmonic sieve: the
 * spectrum's peaks, candidate fundamentals from the strongest of them and their halves and thirds, each scored by the
 * power of the peaks within SieveCents of its first twelve multiples; the best one, then up to two more on what it
 * left. The chroma holds those fundamentals (a tone's fifth harmonic is not a third) and the peaks no series explained
 * at half weight. Until then every FFT bin went to its nearest pitch class: under about 370 Hz a bin was wider than a
 * semitone, partials counted as notes, and a unit 40 cents off was moved by whole semitones and stayed 40 cents off.
 *
 * The audio is kept at the clip's own rate (44.1 kHz for the library); a grain's increment carries the ratio to the
 * engine's rate. Each clip is normalised to its peak before it is rounded to 16 bits, so the quiet field recordings
 * keep their resolution; the unit gains take the level back where the grains need it.
 * @author Rene Weller
 */
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace granular
{

constexpr int UnitHop = 2048;      ///< source frames between two units (46 ms at 44.1 kHz)
constexpr int UnitWindow = 4096;   ///< source frames a unit is analysed over
constexpr float UnitLevelDb = -20.0f;   ///< the RMS a grain is brought towards, dB
constexpr double ClipSeconds = 24.0;     ///< seconds of each clip a palette loads (an excerpt the draw places)
constexpr int    PitchWindow = 16384;    ///< source frames a unit's pitches are read over (370 ms at 44.1 kHz)

/** @brief A unit's flags. */
enum UnitFlagE : std::int32_t
{
    UNIT_LOOP = 1,     ///< its clip is a seamless loop (a field recording): reading past the end wraps
    UNIT_SILENT = 2,   ///< nothing to hear there (below -70 dB): never chosen, kept so that a clip's units stand
                       ///< every UnitHop frames and a place finds its unit by division
};

/**
 * @brief One place a grain can start, as the GPU reads it (96 bytes, six float4 on the device; 80 until 7.2).
 */
struct CorpusUnit
{
    float m_chroma[12];   ///< the pitch classes it holds, C first, unit length (all 0 for silence); the squares
                          ///< are power shares: its fundamentals, and the peaks no series explains at half weight
    float        m_bright;       ///< 0 dark (centroid 100 Hz) .. 1 bright (10 kHz), log axis
    float        m_noise;        ///< 0 tonal .. 1 noise (spectral flatness, log axis)
    float        m_onset;        ///< 0 steady .. 1 something begins here (spectral flux)
    float        m_gain;         ///< linear gain that brings a grain from here to the corpus's level
    std::int32_t m_clip;         ///< its clip in the corpus
    std::int32_t m_frame;        ///< its first frame in the clip
    std::int32_t m_midi;         ///< the note its clip was made at, -1 none; in a clip that has none of its own (the
                                 ///< player's recordings) the strongest note the sieve heard here
    std::int32_t m_flags;        ///< UnitFlagE
    float        m_tune;         ///< cents its pitches stand from equal temperament at 440 Hz (from its clip's note
    ///< when that is known, -100 .. 100), times how sure the sieve is; a grain takes it off
    float m_pitch;   ///< 0 .. 1: the share of its power one harmonic series explains (one note high; a
                     ///< chord, noise low)
    float m_pres;    ///< its share in 1.4-5.7 kHz, 0 (1e-4 and under) .. 1 (all of it), log axis
    float m_level;   ///< its RMS, dB: with m_gain what a grain from here sounds at (25.12.2026, a strand's path)
};
static_assert( sizeof( CorpusUnit ) == 96, "six float4 on the GPU" );

/** @brief One clip of the corpus. */
struct CorpusClip
{
    int          m_catalog = -1;   ///< its index in the catalogue, -1 for one made in memory (the tests)
    std::string  m_name;           ///< its file name, or a test's name
    int          m_category = -1;  ///< its category in the catalogue, -1 none
    int          m_midi = -1;      ///< the note it was made at, -1 none
    double       m_rate = 44100.0; ///< its sample rate
    std::int64_t m_offset = 0;     ///< its first frame in the corpus's audio
    std::int64_t m_frames = 0;     ///< its length in frames
    bool         m_loop = false;   ///< a seamless loop
    float        m_loudDb = -20.0f;  ///< its RMS after the peak normalisation, dB
    int          m_firstUnit = 0;  ///< its first unit in the corpus
    int          m_units = 0;      ///< how many units it has
};

/** @brief A corpus as the CPU holds it, ready to be uploaded. */
struct CorpusData
{
    std::vector<std::int16_t> m_audio;     ///< every clip, interleaved stereo, one after the other
    std::vector<CorpusClip>   m_clips;     ///< the clips
    std::vector<CorpusUnit>   m_units;     ///< the units of all clips
    std::vector<float>        m_unitDb;    ///< each unit's RMS, dB (for the panel)
    std::string               m_key;       ///< what it was made from ("palette 3, 48 clips, draw 7")
    int                       m_failed = 0;   ///< clips that could not be read

    /** @return the audio's length in seconds, at the clips' rates */
    double seconds() const;
    /** @return the frames of audio */
    std::int64_t frames() const { return static_cast<std::int64_t>( m_audio.size() / 2 ); }
};

/** @brief How far a load has come, for the panel (written by the loader, read anywhere). */
struct CorpusProgress
{
    std::atomic<int>  m_done{ 0 };        ///< clips read
    std::atomic<int>  m_total{ 0 };       ///< clips to read
    std::atomic<bool> m_cancel{ false };  ///< set to stop the load early
};

/**
 * @brief Adds a clip from float audio: normalises it, rounds it to 16 bits and analyses its units.
 * @param[in,out] corpus    the corpus it joins
 * @param[in]     L         left channel, frames samples
 * @param[in]     R         right channel (may equal L)
 * @param[in]     frames    its length
 * @param[in]     rate      its sample rate
 * @param[in]     midi      the note it was made at, -1 none
 * @param[in]     loop      a seamless loop
 * @param[in]     name      its name
 * @param[in]     catalog   its catalogue index, -1 none
 * @param[in]     category  its category, -1 none
 * @return true when it had sound enough to give units
 */
bool addClip( CorpusData &corpus, const float *L, const float *R, std::int64_t frames, double rate, int midi, bool loop,
              const std::string &name, int catalog, int category );

/**
 * @brief Loads clips of the catalogue from the library into a corpus, several at once, with the units from the cache
 *        where it has them.
 * @param[in]     clips     indices into the catalogue (paletteClips)
 * @param[in]     library   the library's folder (findLibrary)
 * @param[in]     key       what the corpus is called (CorpusData::m_key)
 * @param[in,out] progress  how far it has come (may be null)
 * @param[in]     threads   how many clips are decoded at once
 * @param[in]     seed      where the excerpts lie (the palette's draw)
 * @param[in]     clipSeconds  seconds of each clip, an excerpt; 0 the whole clip
 * @return the corpus; clips that could not be read are counted in m_failed
 */
CorpusData loadCorpus( const std::vector<int> &clips, const std::string &library, const std::string &key,
                       CorpusProgress *progress, int threads, std::uint32_t seed = 0, double clipSeconds = ClipSeconds );

/**
 * @brief Makes a corpus of the player's own recordings (Recordings.h; 25.12.2026): excerpts of the files, cut,
 *        analysed and cached as the library's clips are.
 *
 * Every file gives an excerpt before any gives a second one, then the longer ones go on, each excerpt from another part
 * of its file; the seed draws which files, when there are more than excerpts, and where the excerpts lie. Files that
 * cannot be read, that are silent or shorter than a unit are counted in m_failed, and the next takes their place.
 * Nothing is ever written beside them.
 * @param[in]     files     the files (recordingFiles), UTF-8
 * @param[in]     excerpts  how many excerpts at most
 * @param[in]     seed      the draw
 * @param[in]     key       what the corpus is called
 * @param[in,out] progress  how far it has come (may be null)
 * @param[in]     threads   how many are read at once
 * @param[in]     clipSeconds  an excerpt's length, seconds
 * @return the corpus, no unit in it when nothing could be read
 */
CorpusData loadRecordings( const std::vector<std::string> &files, int excerpts, std::uint32_t seed, const std::string &key,
                           CorpusProgress *progress, int threads, double clipSeconds = ClipSeconds );

/**
 * @brief Analyses mono audio into units (no normalisation; the caller's level is the unit's).
 * @param[in]  mono    the audio
 * @param[in]  frames  its length
 * @param[in]  rate    its sample rate
 * @param[in]  loop    a seamless loop (the last units wrap)
 * @param[in]  prior   the note a single-note clip was made at, -1 none: when the sieve's strongest fundamental is
 *                     within a semitone of its pitch class (any octave), that class is taken and the tuning read
 *                     against it
 * @param[out] units   receives the units (m_clip and m_flags left for the caller; m_midi the strongest note heard)
 * @param[out] unitDb  receives each unit's RMS, dB
 * @param[in]  cancel  looked at before every unit (may be null): once true it ends there, the units incomplete
 */
void analyseUnits( const float *mono, std::int64_t frames, double rate, bool loop, int prior,
                   std::vector<CorpusUnit> &units, std::vector<float> &unitDb,
                   const std::atomic<bool> *cancel = nullptr );

}   // namespace granular
