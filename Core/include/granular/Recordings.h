/**
 * @file Recordings.h
 * @brief The player's own recordings as files (25.12.2026): which of them a folder holds, and reading a stretch of one.
 *
 * WAV (PCM 8 to 32 bit, float 32 and 64; RF64 and BW64 too), AIFF and AIFF-C (uncompressed or float) and FLAC, at any
 * rate, of any number of channels (the first two are read). A file is only ever opened for reading, a stretch at a
 * time, so an hour's recording costs no more than the excerpt taken from it. Every path is UTF-8.
 *
 * Corpus.h's loadRecordings() makes a palette of them; the loader thread calls it, never the audio thread.
 * @author Rene Weller
 */
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace granular
{

constexpr int    RecordingFilesMost = 20000;     ///< entries of the folders looked at, at most
constexpr int    RecordingDepth = 6;             ///< folders within folders looked into
constexpr double RecordingRateMost = 50000.0;    ///< a faster file is taken down by a whole number under this rate, Hz

/** @brief What a sound file holds. */
struct RecordingInfo
{
    int          m_channels = 0;   ///< its channels
    double       m_rate = 0.0;     ///< its sample rate, Hz
    std::int64_t m_frames = 0;     ///< its length in frames
};

/**
 * @brief The sound files among files and folders, by their extension.
 * @param[in] paths   files, or folders (their files and their folders' files), UTF-8
 * @param[in] cancel  ends the search early (may be null)
 * @return the files that exist, in the order of their paths, each once
 */
std::vector<std::string> recordingFiles( const std::vector<std::string> &paths, const std::atomic<bool> *cancel = nullptr );
/**
 * @brief Why there is nothing to read among files and folders, in a few words for the panel.
 * @param[in] paths  what was asked for, UTF-8
 * @return ""Field" is not there" / "no sound file in "Field"": the first of them, its last name only
 */
std::string recordingsMissing( const std::vector<std::string> &paths );
/**
 * @brief Reads a sound file's head.
 * @param[in]  file  the file, UTF-8
 * @param[out] out   receives what it holds
 * @return false when it is missing, broken or of a kind this does not read
 */
bool recordingInfo( const std::string &file, RecordingInfo &out );
/**
 * @brief Reads a stretch of a sound file; one faster than RecordingRateMost is taken down (a windowed-sinc low pass, then
 *        every second, third ... frame), for the analysis' windows are frames and a rate of 96 kHz would halve them.
 * @param[in]  file    the file, UTF-8
 * @param[in]  from    the first frame, at the file's rate
 * @param[in]  frames  how many, at the file's rate (fewer when the file ends)
 * @param[out] L       receives the left channel
 * @param[out] R       receives the right one (the left again for a mono file)
 * @param[out] rate    receives the rate of what was read, Hz
 * @return false when nothing could be read
 */
bool readRecording( const std::string &file, std::int64_t from, std::int64_t frames, std::vector<float> &L,
                    std::vector<float> &R, double &rate );

}   // namespace granular
