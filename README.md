# Zodiacal

A granular synthesizer on the GPU, from the family of Noctuary and Empyrean. Its grains come from Noctuary's sample
library -- 8,328 tonal clips and field recordings -- and every single grain is chosen by a search over the whole
corpus: the place in a recording whose pitch classes fit the chord sounding, at the brightness and noisiness asked
for, transposed as little as possible. Up to 262,144 grains sound at once.

- **Palettes**: 24 corners of the library (Bowls & Bells, Choir & Chant, Water, Deep Space, ...), drawn by a seed.
- **Selection**: Coherence between a mosaic (every grain from anywhere) and a scan (grains follow on in one
  recording, frozen or stretched); Harmony, Chord, Shift and Register for the fit; Brightness, Noise, Focus, Variety.
- **Motion**: a swarm that moves a voice's grains together, bursts (a Hawkes process), an even pulse.
- **Drops**: single grains heard as events, chosen for their attacks, on the chord.
- **Resonance**: the grains through band passes on the chord sounding -- noise sings the harmony and moves with it.
- **Modulation**: four LFOs, two phrase envelopes, four macros, wheel, pressure, a slow random, Lorenz, Roessler, a
  Kuramoto bank, the conductor's cascade, the chord's change and what the instrument hears of itself, into a matrix
  of sixteen rows; every factory preset moves on slow sources of its own.
- **Conductor**: Noctuary's ClusterBrain plays by itself; or play it from the keyboard.
- **Space**: the far grains into a colourless feedback-delay hall, an echo, a true-peak limiter.

Requires an NVIDIA GeForce RTX card and Noctuary's library (found under ProgramData/Noctuary,
Documents/Noctuary, LocalAppData/Noctuary or `ZODIACAL_LIBRARY`).

Build: `.\build.ps1 -Test` (Visual Studio 2026, CUDA 13.4). Offline: `bin\msvc\zodi_render --preset "Cloud Bowl"
--seconds 90 --out cloud.wav --measure`. See docs/PLAN.md.

License: AGPL-3.0 (as the family).
