/**
 * @file Clock.h
 * @brief The note divisions a rate may hang on (Noctuary's): their names, their lengths in beats, and in seconds.
 *
 * Zodiacal's clock itself is in the engine (Internal or the host's, plan I phase 3); a file of its own since 24.12.2026,
 * so that Noctuary's Near.h is built here as it is there.
 * @author Rene Weller
 */
#pragma once

namespace granular
{

constexpr int            NumSyncDivs = 19;           ///< entries of SyncDivNames and SyncBeats (Noctuary's)
extern const char *const SyncDivNames[NumSyncDivs];  ///< "Free", "64 bars", ... "1/32" (Modulation.cpp)
extern const double      SyncBeats[NumSyncDivs];     ///< beats a cycle of each takes, 0 for Free

/**
 * @brief Whether a Sync choice means "take the time from the tempo".
 * @param[in] div  a parameter's Sync value
 * @return true for every division but Free; false for Free and for anything out of range
 */
inline bool syncOn( int div )
{
    return div > 0 && div < NumSyncDivs;
}

/**
 * @brief Seconds of one division at a tempo; 0 for Free.
 * @param[in] div  a parameter's Sync value
 * @param[in] bpm  the tempo in quarter notes per minute; anything under 1 counts as 1
 * @return beats x 60 / bpm, or 0 when the division is Free
 */
inline double syncSeconds( int div, double bpm )
{
    return syncOn( div ) ? SyncBeats[div] * 60.0 / ( bpm > 1.0 ? bpm : 1.0 ) : 0.0;
}

}   // namespace granular
