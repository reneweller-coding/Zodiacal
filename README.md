# Zodiacal

A granular synthesizer on the GPU, from the family of Noctuary and Empyrean. Its grains come from Noctuary's sample
library -- 8,328 tonal clips and field recordings -- and every single grain is chosen by a search over the whole
corpus: the place in a recording whose pitch classes fit the chord sounding, at the brightness and noisiness asked
for, transposed as little as possible. Up to 262,144 grains sound at once.

- **Palettes**: 24 corners of the library (Bowls & Bells, Choir & Chant, Water, Deep Space, ...), drawn by a seed.
- **Selection**: Coherence between a mosaic (every grain from anywhere) and a scan (grains follow on in one
  recording, frozen or stretched); Harmony, Chord, Shift and Register for the fit; Brightness, Noise, Focus, Variety;
  Calm keeps the grains off the attacks in the recordings.
- **Motion**: a swarm that moves a voice's grains together, bursts (a Hawkes process), an even pulse.
- **Drops**: single grains heard as events, chosen for their attacks, on the chord.
- **Resonance**: the grains through band passes on the chord sounding -- noise sings the harmony and moves with it.
- **Modulation**: four LFOs, two phrase envelopes, four macros, wheel, pressure, a slow random, Lorenz, Roessler, a
  Kuramoto bank, the conductor's cascade, the chord's change and what the instrument hears of itself, into a matrix
  of sixteen rows; every factory preset moves on slow sources of its own.
- **Conductor**: Noctuary's ClusterBrain plays by itself; or play it from the keyboard.
- **10,240 presets**: 40 corners of the library x 32 ways a cloud behaves x 8 moods (Deep, Far, Slow, Bright,
  Looping, Night, Wide).
- **Map, routes, journeys** (after Empyrean): every preset a point from dark to bright and still to moving; a cursor
  that plays the blend of the presets round it, walks over the map, and 86 journeys -- presets in a row, each held for
  minutes and glided into the next, the grains moving over into the next corpus one by one.
- **Floor**: a ground voice of long, slow grains on the lowest voice's pitch class in the octave from C2, and a sine
  under it, set by Noctuary's FloorMatch to the bass and sub of Ultimae's and Polymorph's masters.
- **Space and mix** (Noctuary's and Empyrean's): a near plane with a small reverb, early reflections, an echo and the
  long loop; a far plane whose lows stand dry, the rest diffused into a colourless hall that steps aside for the near
  plane (Unmask); bass mono, width, the image and the tonal balance toward the same masters, a true-peak limiter.

Requires an NVIDIA GeForce RTX card and Noctuary's library (found under ProgramData/Noctuary,
Documents/Noctuary, LocalAppData/Noctuary or `ZODIACAL_LIBRARY`).

Build: `.\build.ps1 -Test` (Visual Studio 2026, CUDA 13.4). Offline: `bin\msvc\zodi_render --preset "Cloud Bowl"
--seconds 90 --out cloud.wav --measure`. See docs/PLAN.md.

License: AGPL-3.0 (as the family).
