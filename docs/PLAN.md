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

## Open

- Listening (the user): the archetypes, the palettes, the Drops, the Haze at 100,000 grains a second.
- The bank's levels as played (zodi_render --measure-bank, then make_presets.py --levels).
- Next phases to discuss: modulation (the family's matrix), user presets and the browser (Frame's PresetBrowser),
  own recordings as a corpus (a folder of WAV/FLAC), descriptor targets drawn from a picture or a recording (Find by
  sound), morph between presets, the family jam, Quest, the manual, a release.
- Clips are loaded whole; a large palette is trimmed to the card's budget (768 MB per generation). Excerpts per clip
  would give more variety per megabyte.
