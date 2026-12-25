# Zodiacal: release notes

## 1.1.0 (not released yet)

**Your own recordings.** Choose a folder or files -- WAV, AIFF, FLAC, any rate -- with "My recordings ..." in the corner
of the map, or drop them on the panel, and they play in the palette's place: cut into excerpts, listened to and chosen
grain by grain on the sounding chord as the library's clips are. This works with no library at all. The project and your
presets remember the folder; it is only read, never written to. When it is gone the panel says so and the palette plays.

**Strands that keep to the chord.** A strand reads on in its recording for seconds, but it was chosen by the one place it
begins at; the recording could change its note on the way, die away or end. Now the whole stretch it will read is looked
at first. STRANDNUMBERS

**A part of the library is enough to play.** A palette draws from the clips that are on the disk. With the whole library
every preset draws the same clips as before.

**The panel says what is missing.** A palette whose recordings are not there was silently replaced by the one before,
under the old one's name. Now one line says what is missing and what plays instead, and how many recordings could not be
used.

**When the graphics card stops** -- a driver reset or update while playing -- the sound fades out in four seconds without a
click, and the panel says that Zodiacal has to be started again. Before, it fell silent for good without a word.

**Closing and changing the audio settings while a palette loads** is safe and quick. The card's memory could be freed
under a palette still on its way to it, closing could take up to twenty seconds, and an engine opened again could stay
silent, taking a palette for loaded that had gone to the old one.

## 1.0.1 (24.12.2026): a steadier bass, near figures clear of the chord

**The near figures keep clear of the chord.** They no longer begin a close second -- half a tone to two and a half --
beside a note the conductors hold, or one still dying away. Of 2,427 near notes in 32 presets 15 % did so before, now none
does. The wide frictions that belong to the chord stay.

**A steadier bass.** The floor under the music read its own low tones too quiet, by how much depended on the pitch, and
raised them accordingly: some keys had more bass than others. It now corrects its reading by the pitch it plays.
Within a piece the bass swings by about 5 dB instead of 7 (the middle of 24 presets), and it stands half a decibel lower.

Presets, journeys and settings stay as they are; many presets play a little quieter, about 1 dB on average. The sample
library is the same: nothing to download but this version.

## 1.0.0 (24.12.2026): the first release

**A granular synthesizer on the graphics card, playing Noctuary's sample library.** Every grain -- up to 262,144 at once --
is chosen by a search over 8,328 tonal clips and field recordings: the place in a recording whose pitch classes fit the
chord sounding, at the brightness and noisiness asked for, transposed as little as possible.

- **It plays by itself**: Noctuary's conductors, in just intonation, with near figures, a ground and a bed; they hear what
  still sounds, a dying note and the voice a note replaces, so that friction is rare. Or play it from the keyboard, with MPE.
- **12,288 presets** in 48 corners of the library, eight moods each, levelled as they play; a browser with favourites and
  "never again", a map from dark to bright and still to moving, and 235 journeys through them. Your own presets are files.
- **The sound**: strands of grains that follow a recording, a mosaic, frozen or stretched; resonance on the chord; drops;
  Noctuary's fifteen filters; two delays, a convolution room, a hall, tape and the balance of Robert Rich's masters.
- **Modulation** of nearly everything: LFOs, phrase envelopes, macros, chaotic and living systems, the real night outside.
- **A mixer** for its layers, with mute, solo and a peak meter, and the **family jam** with Noctuary and Empyrean on the network.

**It needs Noctuary's sample library** (free, about 100 GB) and an NVIDIA GeForce RTX card. There is no manual yet; the
README describes every part.
