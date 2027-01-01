<img src="Deploy/zodiacal.png" width="96" align="left" alt="Zodiacal" />

# Zodiacal

A granular synthesizer on the GPU, from the family of Noctuary and Empyrean. Its grains come from Noctuary's sample
library -- 8,328 tonal clips and field recordings -- and every single grain is chosen by a search over the whole
corpus: the place in a recording whose pitch classes fit the chord sounding, at the brightness and noisiness asked
for, transposed as little as possible. Up to 262,144 grains sound at once. It plays by itself, after Noctuary's
conductor, or from the keyboard.

**VST3 plugin and standalone application** for Windows (x64) with an **NVIDIA GeForce RTX** card (20 series or newer),
and a command-line renderer. Licence: AGPL-3.0. The zodiacal light is sunlight on the dust between the planets: a glow
made of grains.

<br clear="left" />

![The panel](docs/screenshots/Panel.png)

## Download

**[Zodiacal-1.3.0-Setup.exe](https://github.com/reneweller-coding/Zodiacal/releases/download/v1.3.0/Zodiacal-1.3.0-Setup.exe)**
installs the standalone, the VST3 and the renderer; there is a
**[portable zip](https://github.com/reneweller-coding/Zodiacal/releases/download/v1.3.0/Zodiacal-1.3.0-portable.zip)**
as well. The MSVC and the CUDA runtime are linked in; the card needs NVIDIA's driver.

**It needs Noctuary's sample library**, about 100 GB, free: every grain is cut from it, and without it Zodiacal stays
silent. Either let the setup of [Noctuary](https://github.com/reneweller-coding/Noctuary/releases/latest) fetch it (choose
the full library there: the starter library of 2 GB, its first choice, holds 270 of the 8,328 recordings), or download the archives of its
[library release](https://github.com/reneweller-coding/Noctuary/releases/tag/library-v5) and unpack them into
`C:\ProgramData\Noctuary`. Whoever has Noctuary with its library needs nothing more; a library in another folder or on
another drive is found as well when Noctuary's setup put it there or Noctuary's settings name it. A part of the library plays too:
a palette draws from the clips that are there, and the panel names one that has none. Your own recordings play with no
library at all.

The installer is not code-signed: Windows' SmartScreen may warn once ("More info", "Run anyway"). Developed and tested
on an RTX 5090 only; on a smaller card lower Density.

**Sound out:** the standalone starts at 48 kHz and, on Windows, through ASIO: Voicemeeter's output if it runs, else the ASIO
driver of the device Windows plays through, else Windows' own output. Options > Audio/MIDI Settings changes it for good.

## What it does

- **Palettes**: 24 corners of the library (Bowls & Bells, Choir & Chant, Water, Deep Space, ...), drawn by a seed.
- **Your own recordings** (**My recordings ...** in the corner of the map, or dropped on the panel): a folder or files --
  WAV, AIFF, FLAC, any rate, mono or stereo -- in the palette's place. They are cut into excerpts of 24 s, listened to
  and chosen grain by grain on the sounding chord as the library's clips are, for every voice, the near events with
  Near Colour on "Palette" among them. Clips says how many excerpts, Draw which: every file gives one before any gives
  a second. The project and your presets remember the folder; another preset brings its own palette again, unless
  "Keep them for every preset" is ticked. When the folder is gone the panel says so and the palette plays. Your folder
  is only read.
- **Selection**: Coherence between a mosaic (every grain from anywhere) and a scan (grains follow on in one
  recording, frozen or stretched); Harmony, Chord, Shift and Register for the fit; Brightness, Noise, Focus, Variety;
  Calm keeps the grains off the attacks in the recordings. A strand, which reads on for seconds, is chosen by the whole
  stretch it will read: a place whose recording soon changes its note, dies away or ends gives way to one that holds.
- **Motion**: a swarm that moves a voice's strands together.
- **Drops**: single grains heard as events, chosen for their attacks, on the chord.
- **Resonance**: the grains through band passes on the chord sounding -- noise sings the harmony and moves with it.
- **Modulation** (the family's): eight LFOs, six phrase envelopes, eight macros, wheel, pressure, a slow random and a
  draw per note, Lorenz, Roessler, a Kuramoto bank, a Lenia field, a reservoir (an echo state network the music
  drives), the beat of the lowest interval, Risset's pulse that slows for ever, the real night where you are, the
  conductor's cascade, the chord's change, the drops, and what the instrument hears of itself (loudness, brightness,
  distance, centroid, flux, roughness), into a matrix of thirty-two rows; every factory preset moves on slow sources
  of its own, its mix too.
- **Voice, filter, tuning, hands** (04.12.2026, as Noctuary's): Attack, Decay, Sustain, Release and Vel to Attack;
  Noctuary's fifteen filter models (the five circuit models among them) on the cloud's sum -- Cutoff, Resonance, Env
  Amount, Key Track, Drift, Drive, Morph; A4, Keys, Purity, Tide, Transpose and Portamento; MPE and the wheel on the
  played notes (bend, Press Level, Press Bright, Press Near, Slide Filter); the LFOs' phase, depth, sync and
  retrigger and the envelopes' depth and sync on a clock (its own tempo or the host's); **Morph** A - B between two
  slots, each the sound as it plays or a preset. Every one of them at its default plays as before.
- **Conductor**: Noctuary's ClusterBrain plays by itself, its clock measured from Robert Rich's arhythmic recordings
  (Tools/presets/rich_measure.py); or play it from the keyboard. Under thin passages a bed of long, calm grains on the
  chord; a leveler rides the recordings' swings; the highs are tamed to Rich's.
- **12,288 presets**: 48 corners of the library x 32 ways a cloud behaves x 8 moods (Deep, Far, Slow, Bright,
  Looping, Night, Wide), each levelled as played -- its loudest three seconds, with the conductor, at -16.8 LUFS.
  **Browse** in the header finds them by name, corner and mood; a star marks a favourite, the
  ring beside it "never again" -- the arrows and the journeys pass such a preset by, the map and the menu still reach
  it (both lists in %APPDATA%\Zodiacal\Zodiacal.frame).
- **Your presets** (18.12.2026, as in Empyrean): **Save** in the header writes the whole sound -- every parameter and
  the matrix, as Zodiacal's state XML -- into a file `<name>.zodiacal` (a file chooser in Documents\Zodiacal\Presets),
  loads one from anywhere, or opens the folder. The folder's presets come first in the presets' menu ("Your presets")
  and in the browser ("Yours"); one playing shows as "Yours: <name>". The listener's own knobs (the cast, Vary, Form,
  Pace, Spread, the clock, MPE, the morph) stay as a factory preset leaves them.
![The preset browser](docs/screenshots/Browser.png)

- **Mix** (18.12.2026, as in Noctuary): **Mix** in the header opens the layers' mixer -- Conductor, Brain 2, Played,
  Figures, Drops, Bed, Floor (ground, sub, Spread) and Sky, each with its own levels as faders where it has any, and
  Mute and Solo (Mute wins). They fade in a tenth of a second and are not part of the sound: no preset, project,
  undo or dice sees them; they outlast the editor. While a layer is held down, the leveler and the floor's match
  hold their levels. With nothing muted or soloed every sample is as before.
- **Map, routes, journeys** (after Empyrean): every preset a point from dark to bright and still to moving; a cursor
  that plays the blend of the presets round it, walks over the map, and 235 journeys -- presets in a row, each held for
  minutes and glided into the next, the grains moving over into the next corpus one by one.
- **Family jam** (after Noctuary and Empyrean): **Jam** in the header -- lead the other instruments of the family on
  the network, or follow one: a follower keeps its root on the leader's, and with "Hear leader" (on by default) its
  conductors weigh the notes the leader sounds too. Off by default; off, nothing changes.
- **Score cues for a visualiser** (Settings, off by default):
  [KaleidoscopeEnhanced](https://github.com/reneweller-coding/KaleidoscopeEnhanced) on the same computer is told the key,
  the scenes, every note and the mixer's eight layers, and its pictures answer them. The renderer's `--cues` writes the
  same into files.
- **Cast** (27.11.2026): up to three guest presets -- a journey's other steps, or the preset's neighbours on the map --
  lend their clips and grain shape to some of the conductors' notes: the first conductor's and the low register's to
  one sound, the second's and the high register's to another, recast with every piece the harmonic frame plays.
- **Who plays**: in the cloud every grain wears the colour of who plays it -- the conductor, brain 2, the figures, a
  key, the ground and the bed, the drops -- with a legend and a line counting the notes sounding.
- **Floor**: a ground voice of long, slow grains on the centre of the piece in the octave from C2, and a sine
  under it, set by Noctuary's FloorMatch to the bass and sub of Robert Rich's masters.
- **Space and mix** (Noctuary's whole chain): a near plane with the blur that wipes the grains' attacks into texture,
  an ensemble, two delays in series, the long loop, a small reverb and early reflections, a Haas band; a far plane
  whose lows stand dry, the rest into a convolution room on Noctuary's impulses and, diffused and saturated a little
  by the air, into a hall (four kinds, its tail cut dark) that turns, steps aside for the near plane, envelops and
  narrows; a feedback loop with tape through all of it; bass mono, width, the image and the tonal balance toward
  Robert Rich's masters, the patina, a soft clip and a true-peak limiter.

## The manual

**[Zodiacal-Manual.pdf](docs/manual/Zodiacal-Manual.pdf)** (and as a page,
[docs/manual/Zodiacal-Manual.html](docs/manual/Zodiacal-Manual.html)): what it is, the first sound, the library and the
card it needs, palettes and grains, the choice, space, the conductors, near events, journeys, the mixer, the family jam,
and every knob with what it does.

The same words are in the program. Point at a knob and the line along the bottom says what it does, how it stands and what
moves it; **F1** opens the help; **Ctrl+K** finds any knob, preset, journey or action ("cutoff 800" sets it); **Ctrl+Z**
and **Ctrl+Y** undo and redo knobs, presets and the matrix; a short tour shows the first steps.

## Zodiacal Journeys: a night in a file

**ZodiacalJourneys** renders journeys into WAV, FLAC, Ogg Vorbis or MP3, faster than real time and as the instrument plays
them: the 235 built in, and your own (text files `*.journey` in Documents\Zodiacal\Journeys: a preset, how long it
stays, how long the glide into it takes). A seed fixes a night, passes play it again, a cue sheet names the
steps. For scripts:

```
ZodiacalJourneys --list
ZodiacalJourneys --render "Whole Night: Voices" --format flac --seed 7 --out night.flac --cues night.cues.tsv
zodi_render --journey "Whole Night: Voices" --seed 7 --out night.wav
```

## Building

Requires an NVIDIA GeForce RTX card and Noctuary's library (found under ProgramData/Noctuary,
Documents/Noctuary, LocalAppData/Noctuary, the folder a `library.folder` in one of them names, or `ZODIACAL_LIBRARY`).

Build: `.\build.ps1 -Test` (Visual Studio 2026, CUDA 13.4). Offline: `bin\msvc\zodi_render --preset "Cloud Bowl"
--seconds 90 --out cloud.wav --measure`; `--recordings "D:/Field"` plays your own files, `--strands` prints what the
strands held over their lives. See docs/PLAN.md. The manual is made from the program's own words:
`python Tools\manual\make_shots.py <Zodiacal.exe>`, then `python Tools\manual\make_manual.py`. The release:
`Deploy\build_release.ps1`.

License: AGPL-3.0 (as the family).
