# Zodiacal -- plan

The family's granular synthesizer (12.11.2026). Working name GranularSynth (namespace `granular`), product name
Zodiacal: the zodiacal light is sunlight scattered by the dust grains of the solar system -- a faint cone of light
made of countless grains, which is what this instrument is.

## The idea

Empyrean showed that the number of partials stops mattering early (2,000 and 20,000 were hard to tell apart) and that
independent random motion averages out into a static sound. A granular synth with hundreds of thousands of grains
would hit the same wall: above a few thousand overlapping grains a second, independent grains fuse into a stationary
texture. So the count is available (262,144 slots, 100,000 grains a second per voice), but it is not the point.

What granular synthesis adds over additive, and what Zodiacal is built on:

1. **Recordings as the source.** Noctuary's library: 5,748 tonal clips (49 categories, each made at a known note)
   and 2,938 field recordings (36 categories), 8,328 of them usable (Tools/corpus/make_catalog.py takes Noctuary's
   own catalogue, its exclusions included). Formants, noise, small attacks -- what additive resynthesis loses.
2. **Choosing, not playing, is where the GPU counts.** Every grain is chosen by a search over the whole corpus: every
   unit (a place to start a grain, every 46 ms of every clip) scored at every transposition the preset allows --
   chroma against the harmony, brightness after the transposition, noisiness, onset -- and drawn from the softmax
   (Gumbel noise of a temperature, the Variety knob). Corpus-based concatenative synthesis (Schwarz's CataRT) in
   real time over 100,000+ units per grain.
3. **Events, not only density.** Empyrean's texture measurement (11.11.2026) found 1.5 audible events a minute
   against the references' 25. The Drops are single long grains chosen for their onsets, on the chord: events.
4. **Correlation.** The Swarm moves all grains of a voice together (place, brightness, pitch, density; half of it
   shared by all voices), and narrows their individual scatter as it grows, so a cloud moves as one body. Bursts are a
   Hawkes process (grains that call grains); Pulse makes the births even.

## Signal flow

```
conductor (ClusterBrain) / MIDI --> voices (envelope, swarm, birth process)
                                        |  requests: template, register, brightness, noise, onset, temperature,
                                        v            length, window, pan, distance
corpus (16-bit stereo, 2 generations) --> GPU: choose (one block per request) --> slots (262,144)
                                                                                    |
                                          render (64 grains per block, a thread per sample) --> near L/R, far L/R
far + hall send --> Reverb (Noctuary's, colourless) ; near + far dry --> StereoDelay ; master --> TruePeakLimiter
```

## Phase 1 (12.11.2026, 0.1.0)

- Core: Catalog (palettes: 24 named sets of categories, drawn by seed), Corpus (dr_flac, peak-normalised 16-bit,
  unit analysis with a 4096-point FFT every 2048 frames: chroma 50 Hz - 5 kHz, centroid, flatness, relative flux;
  cached in %LOCALAPPDATA%/Zodiacal/Units), Grains.cu (choose, render, sum), Engine (render-ahead worker as in
  Empyrean, loader thread, voices, conductor, drops, hall, echo, limiter), Loudness (BS.1770).
- 57 parameters, 256 factory presets (16 groups x 16 archetypes, Tools/presets/make_presets.py).
- zodi_render (WAV, loudness, --measure-bank), granular_selftest, the plugin (VST3 + standalone) on Frame.h:
  header, the grain picture (corpus map with the chosen units lighting up, the cloud by place and pitch), five pages,
  keyboard.

Measured on the RTX 5090 (12.11.2026, night; the GPU borrowed from Empyrean's bank re-measure through
GPU_PAUSE.txt):

- 262,144 slots summed in 0.11 ms a block; the Haze archetype (187,000 births a second, 38,000 grains alive) at
  0.29 ms a block; a preset of 56 clips loads and renders 45 s in 2.8 s.
- The choice: E wanted, the E clip as it is; C# wanted, the E clip three semitones down beats the A clip four up.
- Fixed on the way: followers raced their voice's anchor across GPU blocks (same seed, other samples) -- now one
  anchor per voice and block (REQ_ANCHOR) and the followers in a second launch; DC offsets of some recordings (a
  20 Hz blocker at load and 5 Hz on the output); grains read past a clip's end broke off (now kept inside it);
  the noise axis spans four decades of flatness (three put every tonal unit at 0).
- A palette loads a 24 s excerpt of each clip (ClipSeconds), placed by the draw; a whole-clip load took 10-15 s.
- The bank levelled to -16.8 LUFS loudest 3 s as played (work/levels/levels.json: before -26.7 .. -9.9, median
  -21.9). Listening examples: work/renders/hoerprobe1 (ten presets, 90 s after a 20 s warm-up).

## Phase 2 (12.11.2026, 0.2.0): modulation and resonance

The user on the first listening examples: the atonal sources sound like noise -- moving, tonal noise would be welcome,
but it is mostly static; the mosaic sounds like noise rather than ambient; the tonal palettes sound better than the
field recordings; and above all "noch sehr, sehr wenig Modulationen, weswegen alle Aufnahmen sehr statisch klingen".

- Modulation (Modulation.h, after Empyrean's and Noctuary's): four LFOs (Sine, Triangle, Saw Up/Down, Square,
  Random, Steps), two phrase envelopes on the family's shapes, four macros, wheel, pressure, velocity, a slow random,
  Lorenz, Roessler, a Kuramoto bank, the conductor's cascade and root age, Chord (a change, fading), Note, Grains,
  and what the instrument hears (Loudness, Heard Brightness); a matrix of sixteen rows with via. The panel: a
  Modulators page, a Matrix page with a light per row, and live rings on every knob the matrix moves.
- Resonance: three harmonics of every voice's note as band passes (Q 10 .. 400 by Ring) on the four grain buses,
  power-matched and crossfaded in: noise sings the chord and moves with it.
- The bank: every preset 13 - 16 rows -- brightness and density always, four to six more of noise, length,
  coherence, scan, spray, swarm, width, distance, detune, shape, chord, variety, octaves, hall send, echo,
  resonance, ring, on slow sources (LFOs at 0.004 - 0.12 Hz, the attractors over 60 - 300 s); the drops rise after
  every chord change; macros 1 - 4 on density, brightness, resonance and coherence, the wheel on spray. Field
  recordings read on in their recording (coherence 0.7 - 0.95, scan 0.5 - 1x) and go through the resonators
  (0.35 - 0.75); the Mosaic is a slow collage (14 - 35 grains a second of 0.35 - 0.8 s, variety 0.15 - 0.35).
- Fixed: a follower kept its anchor's unit gain while it read on; from a quiet place into a loud one the lift went
  along (Scan River -5.3 LUFS at Coherence 0.91 against -19.1 at 0). Now it takes the gain of the unit it reads at;
  silent units stay in the list (UNIT_SILENT, never chosen) so that a place finds its unit by division
  (-19.9 against -19.7).

## Open

- Listening (the user): the archetypes, the palettes, the Drops, the Haze at 100,000 grains a second.
- The bank's levels as played (zodi_render --measure-bank, then make_presets.py --levels).
- Next phases to discuss: modulation (the family's matrix), user presets and the browser (Frame's PresetBrowser),
  own recordings as a corpus (a folder of WAV/FLAC), descriptor targets drawn from a picture or a recording (Find by
  sound), morph between presets, the family jam, Quest, the manual, a release.
- Clips are loaded whole; a large palette is trimmed to the card's budget (768 MB per generation). Excerpts per clip
  would give more variety per megabyte.
