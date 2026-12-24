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

## Phase 3 (12.11.2026, 0.3.0): bass, the family's mix, calm

The user on the second listening examples: some are hectic (Rain River); Cloud Bowl still sounds chaotic, "mehr nach
Musique Concrete als nach Ambient"; the dense textures could move more; and above all, everywhere the same: no bass.
And whether Noctuary's and Empyrean's mixing and mastering were in -- foreground and background, a feedback channel,
the halls. They were not: one hall (whose send cut everything under 150 Hz, with 12 % of the far grains dry), an
echo, a DC blocker and the limiter. Measured on hoerprobe2 with the Balance's six bands: sub -26 .. -40 dB and bass
-12 .. -20 dB of the whole, against -11.2 and -5.2 at the first quartile of Ultimae's and Polymorph's masters.

- **The floor.** A ground voice: long grains (Ground Grains, 1.2 - 2.4 s, four overlapping) on the pitch class of the
  lowest voice playing, in the octave from C2, chosen tonal, dark and with little freedom, read on slowly, near and
  narrow, on a GPU bus of its own (OutChannels 6). It follows the lowest voice once it has stood four seconds, at once
  when its pitch class leaves the chord; the old one fades as the new one comes. A leveler holds it (up in 30 ms, down
  over 1.5 s: a struck bowl and its decay two octaves down differ by 20 dB, and FloorMatch, which follows over
  seconds, had carried a quiet stretch's lift into the next loud grain -- Cloud Bowl rose 12 dB for seconds); a low
  pass of 24 dB an octave at 1.6 times its fundamental keeps it in the bass (at 2.5 the bowls' partials filled the low
  mids, and FloorMatch, which cannot raise a band's share with a voice that holds less of it than the aim, left the
  ground silent). The octave move reaches three octaves down now (two left high clips an octave over the ground).
  Under it the sub, Noctuary's Foundation: a sine (Sub Tone: towards a triangle) an octave down, two where that would
  stand over 50 Hz (on the meters' 56 Hz edge a sub counts half as bass). Both set by FloorMatch (Floor 1, Noctuary's
  aims -5.2 and -11.2 dB) or at their own levels (Ground, Sub). FloorMatch's meters see a pure tone in the bass at about
  half its power, so a tonal floor stands a little over its aims: in the presets measured, -2.4 .. -3.7 dB of bass,
  inside the references' range (-5.2 .. -2.4).
- **The mix** (Noctuary's and Empyrean's modules, ImageMatch, BalanceMatch and FloorMatch copied from Noctuary's
  canonical files): the near plane with a small reverb (Near Reverb, Near Decay) and the early reflections of a room
  (Early); the echo from all the grains; the long loop (Loop, Time, Feedback, Tone, To Far -- the feedback channel,
  in three presets of ten); the far plane's lows dry beside the hall (Far Low Cut, Empyrean's of 11.11.2026), the rest
  diffused (Diffusion) into the hall, which steps aside for the near plane (Unmask); then bass mono and width, the image
  and the tonal balance toward Ultimae's and Polymorph's masters (Image 1, Balance 1), the floor in between, the master,
  the DC blocker and the ceiling. A new page "Mix" (Loop, Master); Near and Far on Space; Floor on Harmony.
- **Calm**: the search's onset term, unused by the voices until now, keeps their grains off the attacks in the
  recordings (strikes, clicks, plucks) -- 0.5 - 0.8 in the bank, 0.75 - 0.95 for the clouds, low for rain and pulses.
- **The bank**: the Cloud is a surface now (30 - 90 grains a second of 0.8 - 2 s, coherence 0.55 - 0.8, variety
  0.1 - 0.25, calm 0.75 - 0.95, few drops); Rain is showers (bursts 0.35 - 0.6, 4 - 10 drops a minute); Swarm and Burst
  slower. Every modulation depth up by a third; Dust, Haze, Choir, Swarm and Cloud get a brightness sweep within a
  minute (LFO 3), a near-far drift (Kuramoto) and a slow swell of the level (LFO 1 on Master, about 2 - 3 dB).
- Measured against hoerprobe2 (90 s after 20 s): Cloud Bowl's events 39.5 -> 29.4 a minute, its chroma entropy
  0.67 -> 0.38 (a clearer harmony), level sd 2.8 -> 5 dB; Haze Drone's level sd 0.8 -> 3.2 dB, brightness twice as
  moving; sub and bass of every preset measured now inside or at the edge of the references' range.

## Phase 4 (12.11.2026, 0.4.0): ten thousand presets, the map, the routes and the journeys

The user: "deutlich mehr Presets (ca 10000) und ebenso wie bei Empyrean eine Preset Map und die Reisen durch die
Presets".

- **The bank**: 40 groups (the sixteen of before, pairs of a tonal corner and a field, the field palettes on their own,
  Archives) x 32 archetypes (the sixteen of before and Ebb, Bloom, Shimmer, Murmur, Lattice, Veil, Cinder, Drift, Halo,
  Loom, Canticle, Sediment, Aurora, Monolith, Mist, Lull) x 8 moods (as it is, Deep, Far, Slow, Bright, Looping, Night,
  Wide; a word before the name) = 10,240 presets. The first 256 are the old bank value for value; a mood is drawn by
  dice of its own after the archetype. Presets.inc writes only what differs from the defaults (15 MB). The preset menu
  has a submenu per group and in it one per mood (the group written "Group/Mood").
- **Morph** (Morph.h, after Empyrean's): numbers in their own domains, choices at the middle, the corpus (palette,
  clips, draw) as one from the heavier side, the matrix as weighted rows (up to 64, MorphRows; the engine's matrix holds
  as many).
- **The glide** (Engine::beginGlide): the host calls it and then sets the new sound; the engine moves from the last
  block's sound to the parameters as set, the old matrix fading out as the new fades in. A new corpus fades in grain by
  grain over what is left of the glide (at least 1.5 s): every request names its generation (GrainRequest::m_gen, the
  choose kernel reads both), a birth chooses the new one with the fade's share, a follower stays in its anchor's corpus
  while that is still played. Static renders are bit for bit what they were.
- **The map** (PresetMap.h, Tools/presets/make_map.py): every preset a point, across dark to bright (the centroid),
  up still to moving (the change of the spectrum over a quarter of a second, a second and three), half rank and half
  value, a light repulsion (k-d tree). Until the bank is measured the axes are guessed from the parameters. A cursor
  plays the Gaussian blend of the six presets round it (MapBlender), its width the radius in the spacing there.
- **Routes** (Route.h, from Empyrean): fifteen walks over the map by preset name (Dawn, Dusk, Round the Map, the
  shores, Stillness, Restless, Spiral In, and a tour of every mood); travel, hold and radius per point; a pace.
- **Journeys** (Journey.h, from Empyrean; Tools/presets/make_journeys.py): for every group a Journey (twelve faces of
  it, chained by nearest neighbours, 6 - 12 min each, glides of 1 - 2.5) and a Night (the twelve stillest of its Night
  and Slow moods, 10 - 18 min, glides of 2 - 4), and six whole nights across families of groups: 86 journeys.
- **The panel**: a Map page (the points coloured by mood, wheel zoom, right drag, the cursor, the six round it, the
  route; play the map, radius, glide, the routes, their pace) and a Journeys page (the list with their lengths, the
  steps, play and stop); both take the picture's place, their tabs above them. The processor walks routes, blends and
  journeys ten times a second on the message thread (a blend at most four times a second) and saves the map's settings.
- **Measuring the bank**: zodi_render --measure-bank writes per preset [loudest 3 s LUFS, centroid, moving, share under
  141 Hz, under 56 Hz], the ceiling off (a limited peak would read quieter than the level scales), both channels'
  power (the first night's measure took the mono sum and read the mono bass double: Cloud Bowl 78 % under 141 Hz against
  51 %). work/bank10k/run.py: three renderers at below-normal priority and GPU class, resumable, GPU_PAUSE.txt honoured.
  About 15 s a preset each: some 14 hours for the bank. Then make_presets.py --levels, make_map.py, make_journeys.py.
- pluginval: a switch the host had set to 0.9 kept that value through a state (JUCE stores it raw; the state's "on"
  made no change); setStateInformation now tells the host every value again, on its parameter's grid.

## Phase 5 (13.11.2026, 0.5.0): Robert Rich's masters, Noctuary's whole chain, the family's modulation

The user on hoerprobe3: not Polymorph and Ultimae as the references but Robert Rich's recordings, organic ambient;
many of Empyrean's and Noctuary's effects still missing, the delays and the mixing and mastering units -- the renders
"zerfranst und wenig organisch". Then: are all of their modulations in? They were not.

- **The aims**: Balance and Image to Robert Rich's 228 recordings (Family/tools/mix_audit.py --balance-ranges /
  --image-ranges robertrich): warm and dark, the low middle the loudest band (-3.7 dB of the whole), bass -7.5, sub
  -13.1, air -36; wide in every band. FloorMatch aims at -10.6 / -16 dB (its meters read a tonal floor at half its
  power, so it ends round his medians). Cloud Bowl: bass -4.4 -> -7.7 dB, low middle -4.9 -> -3.1.
- **Noctuary's chain** (Engine::mixDown): the feedback loop's return (Noctuary's, with tape), the Blur (the Nebula on
  the near plane: the grains' attacks wiped into texture), the ensemble, two delays in series (Noctuary's StereoDelay:
  left and right times, cross, damping, duck; their echoes on the near plane and partly into the far -- the old echo
  heard all the grains and stood beside everything), the long loop, the near reverb, the early reflections; the far
  plane's lows dry; the Room (Noctuary's partitioned convolution on fourteen of his impulses: chambers, halls,
  cathedrals, caverns, plates, a bunker, the Aula Carolina; its own pre-delay, tail cut, to-far and unmask); the air's
  saturation ahead of the hall (four times the rate); the hall's mode, pre-delay and tail cut (it stood at 9 kHz,
  Noctuary's presets at 2.9); rotate, unmask, Envelop, comodulation, Mid Low Cut, far width; the Haas band; the floor
  under its own ceiling; the Patina; the soft clip before the limiter (with the ceiling only, so a measure reads the
  level as played).
- **The bank** draws them as often and as far as Noctuary's 14,336 presets use them (their quartiles): the ensemble and
  the delay always, the room in half, the blur in 45 % (75 % of the dense clouds), Rotate 45 %, Envelop and Width 30 %,
  the second delay 30 %, feedback 20 %, patina 25 %. The moods take their share: Deep a cave or a cathedral, Far a
  later hall and a narrower background, Slow the blur, Bright an open tail, Looping the second delay and the tape loop,
  Night the patina and a dark tail, Wide Haas, Envelop and Rotate.
- Texture against Robert Rich's 77 measured recordings (Family/tools/texture.py): Cloud Bowl's events a minute 29.5 ->
  17 (his median 12.8), its loudness range 13.2 -> 7.9 LU (his 4.5 .. 7.4); Rain River 4.6 LU and every band inside.
- **Modulation** (Modulation.h): eight LFOs, six envelopes, eight macros; Random per Note; Lenia (Noctuary's field
  read at four places); the reservoir (Empyrean's echo state network, 256 neurons on the CPU, driven by what is heard
  and played); the Beat of the two lowest voices; Risset's pulse that slows for ever; the real Night where the
  instrument is (Empyrean's Sun.h, the time zone's city); Voice Env, the Drop's flash; and heard: Distance (the far
  plane's share), Centroid and Flux (a 1024-point transform of the output), Roughness (Sethares over the voices'
  harmonics). Thirty-two rows; the bank's matrices draw seven to eleven moving targets from the whole pool, the mix's
  knobs among them (blur, room, the hall's tail, envelop, the ensemble's depth), and macros 5 - 8 on blur, room, delay
  and feedback. The Matrix page takes the picture's place; the LFOs and the other sources have pages of their own.
- Not taken: Empyrean's Merger (its own gravitational-wave sound) and Lightning (its thunder; the Drop's flash stands
  in for it); Noctuary's Section and Layer (its score), the breakpoint editor of its envelopes, MPE slide.

## Phase 6 (13.11.2026, 0.6.0): the bed, the leveler, the tamed highs, a conductor measured from Rich's recordings

The user on hoerprobe4's report (two presets swinging 16 LU, a bed through the pauses?): "Yes, add a bed"; then: tame
the exaggerated highs, catch the outliers; bring the conductor into Rich's range -- from my own measurements of his
corpus rather than Noctuary's researched ranges, the weight on his arhythmic recordings.

- **What the outliers were** (zodi_render --trace: the voices sounding and the level every 3 s): Pulse Harp thinned to
  a single plucked voice for over a minute (-53 dB; holds of 30 - 120 s against events every 30 s cannot keep five
  notes); Cloud Bowl never went quiet -- its voices stood full while the recordings swung from strike to decay
  (-38 .. -16 dB). And the airy stretches (-7.8 dB of the whole over 5.7 kHz in a quiet one): the Noise target choosing
  breathy places, and grains moved up two octaves, every partial of a bowl in the air.
- **The bed** (Engine::updateBed): up to three voices of long, calm grains on the chord's strongest pitch classes in the
  octave from G3, far and wide, as loud as the voices leave room for (Bed x (1 - their envelopes / 2.5)); over 6 s in,
  10 s out. Bed and Bed Grains on the Harmony page.
- **The leveler**: the grains' level (near and far, before the space) ridden toward its own minute and a half, the
  deviation over two seconds pressed by 1 + 4 x Leveler to one, at most 10 dB; silence is not lifted.
- **Tame Highs**: presence and air measured on both channels (a wide mix's air stands in its side), two first-order
  shelves at 2 and 6 kHz take what stands over Robert Rich's medians (+2.2 / +2.5 dB), up to 8 dB each, a dB a second.
  In the choose kernel brighter than asked costs three times darker, and a grain moves one octave up at most.
- **The conductor's knobs**: holds, the chords' exchange (lead, tension, root move), its character (smooth, harmonic,
  key, even, spacing, cascade, surprise, homeostat, deja vu, figure, spread, bias) and voicing (layers, bass hold, top
  soft, thirds, seventh) as parameters -- a Conductor page; the rate up to 300 s.
- **Rich measured** (Tools/presets/rich_measure.py, his 285 recordings on the NAS, up to three stretches of eight
  minutes each; statistics only, work/refs/rich_conductor/): rhythm (the onset envelope's autocorrelation 0.25 - 2 s)
  parts the albums cleanly -- Below Zero, Somnium, Trances - Drones, Inner Landscapes, Illumination, Tactile Ground,
  Echo Of Small Things, Vestiges, Nest, Atlas Dei ... 0.02 - 0.14; Gaudi, Propagation, Medicine Box, Bestiary, Numena +
  Geometry 0.28 - 0.50. The 162 arhythmic ones (rhythm <= 0.15, 1,630 minutes): the harmony stands 3.2 / 3.9 / 5.9 s
  (the lag at which the chroma's deviations lose half their correlation), 7.5 / 11.4 / 15.1 moves a minute, 5 / 7 / 8
  notes sounding, the lowest note 29 / 31 / 35, the highest 79 / 87 / 91 (quartiles); among notes sounding together
  thirds 36 %, minor sevenths 20 %, fifths 22 % of the pairs. Single holds cannot be followed in a dense drone (the
  measure's own floor, 4 - 11 s, whatever the music does); the harmony's standing time is the conductor's clock.
- **Against them** (eight presets, eight minutes each, the same measure): the conductor drawn from Noctuary's researched
  ranges for Rich (events every 40 - 180 s, holds of minutes) left the harmony standing 13 s and moving three times a
  minute -- far slower than his recordings. A faster conductor alone did not help while seven or eight notes overlapped;
  three notes, events every 12 s and holds of 20 - 60 s brought the harmony to 3 s (Choir Psalm, Scan Bow) and 15
  moves a minute (texture.py: his lower quartile), the loudness range to 4.8 - 6.9 LU. More drops did not count as
  events (their window fades in), a smaller Chord share lowered the moves. The bank: 3 - 5 notes, events every 8 - 20 s
  (Free) and 12 - 30 s (Chords), holds 1.5 - 7 times the gap (also after an archetype or a mood slowed it).
- The leveler's window first stood at 90 s from the start, so a fade-in's quiet seconds ducked the next three minutes
  by up to 10 dB (Choir Psalm 13 LU); it now grows with what has been heard.
- hoerprobe5 (work/renders/hoerprobe5, the fifteen, levelled to -16.8 LUFS): no air over Rich's upper quartile any more
  (Cloud Bowl -27 -> -31.7 dB), bass and presence inside his range in all fifteen, eleven of them at a loudness range
  of 6.9 LU or less (the bowls still the most dynamic: Cloud Bowl 11.4).

## Phase 7.0 (18.11.2026): the yardstick and the ear test (docs/PLAN_SOUND.md)

The user on 0.6.0: still far too little bass, too bright, hardly harmonic, no epic width and depth -- although Phase 6
had every band inside Rich's quartiles. The plan for Phase 7 is docs/PLAN_SOUND.md (written by Fable 5.2, carried out
by Opus 5.5, one phase per session). Phase 7.0 changes no engine code:

- Tools/audit/sound_audit.py: Rich's calm recordings (rhythm <= 0.15, 159 on the NAS) measured in three stretches each
  -- the shares per 3 s block, the bass's fill, pitch sharpness and the energy on the strongest pitch classes, the
  presence's grit and ticks, width and correlation per band, mix_audit's image per octave, LRA, outliers -- into
  Tools/audit/refs/rich_calm.json (statistics only); --set measures a folder of renders against the plan's targets
  (pass or fail, the worst three), --report and --compare, --tables the engine's tables.
- Tools/audit/audit_set.json (hoerprobe5's fifteen by name and nine drawn, one per mood) and render_set.py (cold start,
  five minutes, three at once, the GPU flag). The baseline 0.6.0 is work/audit/base_0.6.0.
- What the baseline says against the 159: the bass share is at his median (-8.1 against -8.6) -- the presence is 4.5 dB
  over his median, the sub 6 dB over, the lows mono (correlation 0.57 against 0.16), no foreground (coherence 0.04
  against 0.17), pitches blurred (sharpness 0.19 against 0.28), the presence ticking 203 times a minute (163); as
  played from a cold start the harmony stands 7.7 s and moves 2.2 times a minute (his 3.9 / 11.4); and the bank is
  unlevelled since 0.4.0 (the 24 between -21 and -31 LUFS).
- The targets of PLAN_SOUND.md section 3 recentred on the 159 (they came from a sample of 24).
- The ear test (Tools/audit/ear_test.py, work/renders/vorhoertest): Choir Psalm, Haze Drone, Scan Bow and Cloud Bowl as
  they are (A), matched to Rich's calm median (B), B with wide lows (C), B with the bass at his upper quartile (D),
  beside five one-minute excerpts of his; all at -16.8 LUFS. The user's verdict decides the bass row and whether the
  width of C is right, before Phase 7.1.
- The user's verdict (18.11.2026): **D**. The bass row now aims at his upper quartile (-7.0 .. -5.4), the low row and
  presence over low moved with it; C's width was not answered, the width rows stay at his median.

## Phase 7.1 (19.11.2026): bass and highs (docs/PLAN_SOUND.md 5.1)

The user chose D in the ear test: the bass at Rich's upper quartile. As played from a cold start the audit set now
holds its bass at -6.3 dB of the whole (0.6.0: -8.1, his median -8.6), the presence at -24.2 (-19.0; his -23.6), the
sub at -19.9 (-15.1; his -21.2); the loudness range 9.4 LU (7.8). What changed:

- The ground in two ways (Engine.cpp, the floor): its fundamental as before, its harmonics two to four beside it in
  their own band with the fifth harmonic notched, at most -3 dB under the fundamental; its leveler reads the bass band
  and lifts slowly (6 s). The sub an octave under the ground, never two; SubShare 0.3; the floor's aims -7.8 / -24.
- FloorMatch (Balance.cpp): the bass first, the sub then; the voices averaged over 20 s. BalanceMatch: a corridor
  around his calm curve (the bass his upper quartile, presence and air his first quartile .. median, the sub under
  -14), and the air may be raised 12 dB from -70.
- The tamer a dynamic shelf: aims his calm medians + 2 dB, 10 dB at most, quick to rise and cut, slow to give back; the
  air shelf gives back what the presence shelf took.
- Presence at the source: a voice's brightness falls 0.08 an octave over C4, no octave up over C5, brighter-than-asked
  weighs 5 times (3), the bank's Brightness 0.05-0.09 lower and Focus at least 0.5 (Presets.inc regenerated: every
  preset changed, as the user allowed for Phase 7). The drops 3 dB lower and capped in brightness.
- Tools: Tools/audit/probe.py (the cause probes), Tools/audit/listen_set.py (hoerprobe6), sound_audit.py's air row,
  zodi_render --trace-every with the floor's and the ground's levels. Selftest: the ground's harmonics.
- Open from it: the air (-47.1, under his first quartile -- ask whether hoerprobe6 is dull at the top), grit and ticks
  (no lever in 7.1, to 7.2), the lows mono and narrower (0.72, to 7.3), Far Frozen Cello's drop (13 LU).

## Phase 7.2, session one (19.11.2026): tuned units, the kernel, the swarm (docs/PLAN_SOUND.md 5.2)

The user on hoerprobe6: "Passt, weiter mit 7.2". As played from a cold start the audit set's pitches now stand
clearer: `pitch_sharp` 0.236 (7.1: 0.188, Rich 0.28, the target 0.25 not yet), `pitch_top5` 0.68 (0.59; his 0.65),
presence grit 0.26 (0.28); bass and presence as in 7.1. What changed:

- Units, second layout (Corpus.h/.cpp, 96 bytes, six float4): a harmonic sieve over 16384 frames gives the chroma from
  the fundamentals (up to three; a tone's fifth harmonic is no longer a third), `m_tune` (cents from 440 Hz equal
  temperament, from the clip's note for single-note clips), `m_pitch` (one series' share), `m_pres`. Cache version 7.
- The kernel (Grains.cu): a grain takes its unit's tuning off; foreign notes cost (1.5 times their power share); a
  voice asking for tone gets no NoiseFit, pays for power no single note explains and draws at half the temperature;
  a presence trim of 3 dB at most. The floor's ground keeps the old rules (Dust Shard's bass).
- The swarm's pitch walk 40 -> 8 cents, mostly shared by all voices; ground and bed walk with them.
- Tools: probe.py's `mod=` variant; `catalogHarmony()`. Selftest: the sieve (four cases), exact tuning on the GPU, the
  single note over the chord.
- Open from it: `pitch_sharp` 0.236 (the chord mask, session two), ticks 212 (no lever yet), Choir Psalm 3-4 LU
  quieter without its swells (the new chroma's anchors; the long four's loudness range 9.4 -> 7.4 LU), the harmony
  rows (0.9 moves a minute).

## Phase 7.2, session two (19.11.2026): the chord mask, the bed's voicing, tonal palettes (docs/PLAN_SOUND.md 5.2)

The user on hoerprobe7: "Ja, weiter mit Sitzung zwei". As played from a cold start the audit set's pitches stand a
little sharper again (`pitch_sharp` 0.247, session one 0.236, Rich 0.28; the target 0.25 not quite), fewer ticks (205,
212), and the long renders swell again (loudness range 8.25 LU, 7.4). What changed:

- The chord mask (Blur.h/.cpp, `ChordMask`): STFT of 4096, hop 1024, the magnitudes scaled per bin, the phases kept; 1
  within about 30 cents of the first twelve partials of every note sounding (voices, bed, ground, a drop), the floor
  -18 dB times `chord_mask` ("Tune", Tuning box, default 0.5) between them, open over 5 kHz and with no note; the
  gains up in 0.3 s, down in 1.5 s. On the far plane after Far Low Cut and on the near grains' send to the hall; its
  85 ms come off the room's and the hall's pre-delays. The bank: 0.5-0.8, a field palette or Dust 0.15-0.35.
- The bed from C3, the chord's third, fifth and seventh before the root; the bank's chord share times 0.35 (0.35 at
  most), its octaves 0.4 at most (Presets.inc regenerated: every preset changed).
- Palettes: a tonal palette draws 60 % tonal textures at least (Deep Space, Ritual, Everything moved).
- The audit: the interval rows (thirds, fifths, minor sevenths of the pairs sounding; Rich's from his conductor rows).
  Selftest: the mask (open round trip, 17 dB between partials, open with no note), the palettes' share.
- Open from it: the intervals and the harmony rows are the conductor's -- its chords hold fifths 0.40 and thirds 0.25
  themselves (Rich's audio 0.22 / 0.36), 0.9 moves a minute (his 11); `pitch_sharp` 0.247; ticks 205 (165); presence
  over low 3 presets beyond its limit.

## Phase 7.3, session one (19.11.2026): wide lows and planes (docs/PLAN_SOUND.md 5.3)

The user, asked whether a conductor step comes first: "erst mal 7.3" (Noctuary's and Empyrean's conductors are being
built still). As played from a cold start the lows now surround -- their correlation 0.74 -> 0.16 (Rich 0.16), side
under mid -8.3 -> -1.4 dB, no preset over the limit (19 before) -- and the presence is as wide as Rich's (-1.37 dB),
the top as 7.2 left it (presence -24.1), `pitch_sharp` 0.26. What changed:

- Wide lows: Bass Mono 50 Hz (bank 40-60), Envelop's bell from 125 Hz, the hall's send cut 70 Hz; the ground in two
  halves at +-0.9 (their own grains), the sub a 70-degree quadrature pair.
- Planes: `planes` "Depth" (Distance box, default 0.6; bank 0.5-0.75 tonal, 0.1-0.3 field, Dust, noisy); a voice near,
  middle or far from its note's start; a near voice a point, louder, its grains with Depth's chance on a clear GPU bus
  (channels 6/7) past blur and ensemble; voices further apart; Far Width 1.05-1.3, hall pre-delay 40-90 ms; the image
  corridor around Rich's medians; the side's 3 kHz bell +2 dB. The resonators run on the clear bus too. An older
  state keeps Depth and the chord mask at 0.
- Tools: probe.py `exe=` and `lra`; listen_set.py `--long`; `granular_selftest <part>`.
- Open from it: the mids' coherence (0.05, Rich 0.17) is a structure -- level pans in a diffuse field against his
  time differences; the conductor's many voices take most of it. Ticks 222 (205; the near grains unblurred).

## Phase 7.3, session two (19.11.2026): the slow form (docs/PLAN_SOUND.md 5.3)

The user on hoerprobe8: "Passt, Sitzung zwei". The long renders now breathe -- one swell every 90 to 240 seconds,
their loudness range 8.9 -> 10.05 LU (Rich 11.3), the balance and the image as session one left them. What changed:

- The leveler as a class of its own (Leveler.h, `GrainLeveler`): five minutes' window, a knee of 3 dB -- the form
  passes, strikes are still caught (selftest: a 4 dB swell keeps 4.0 dB, a strike of 15 dB loses 7.8).
- The bank: Env 6 a Swell over 90 - 240 s in every preset, rows on the master (+3 .. +6 dB), the hall's send and lightly
  the brightness; not the density (it tipped the balance at the crests and added no range).
- The floor's ceiling against the master as set, not as modulated (the swell had lowered it at every crest).
- Open from it: the bank's levels (7.4: the swell plays the set 1-3.5 LU louder), the mids' coherence, ticks 222.

## Phase 7.5, session one (20.11.2026): the conductor as Noctuary's and Empyrean's (docs/PLAN_SOUND.md 5.5)

The user, 19.11.2026: "Bitte schau dir erst mal die Dirigenten von Empyrean und Noctuary an. Die sollten wir auch
unbedingt so hier übernehmen!" -- before 7.4, whose measure waits ("Später"). What changed:

- ClusterBrain.h brought up to Noctuary c2ca493 by a three-way merge: Root Every, the two conductors hear each other,
  the veto against a semitone, major seventh or tritone to the other's notes, a conductor hears its own notes.
- Root Every (Chords box) and Brain 2 (on, interval, notes, rate; own box): Empyrean's second conductor, Free, holds
  twice, its register the first one's plus the interval from C3 up, on the far plane; `Engine::auditConductor`.
- The bank: Root Every 40 - 120 s, Thirds 0.4 - 0.7, Brain 2 in 2,561 tonal presets.
- Selftest `Conductors`: 0.0 % rubbing across the two in three hours, none inside one at Consonance 0.95.
- The audit: balance, width and range as 7.3 left them; the harmony rows unmoved (0.5 moves a minute) -- the figures'.

## Phase 7.5, session two (20.11.2026): Empyrean's figures as the near tones (docs/PLAN_SOUND.md 5.5)

After hoerprobe10 ("Passt, Sitzung zwei"):

- Eleven knobs on a "Figures" page; up to four motifs on loops of unequal length, each note fitted against both
  conductors' sounding notes, played by eight figure voices on GPU streams of their own, near, short tonal grains, a
  struck note beginning on an onset of the recordings; their level the chord's voices together times Level, +6 dB.
- The bank: figures in 3,152 presets -- lines of bells where the palette is struck, single sung notes where it sings,
  none over a field or where the conductor is off.
- Selftest `Figures`: an hour, 6,784 figure notes, none rubbing against either conductor.
- The audit: balance, width and range as before; Cloud Bowl's bells 9.9 LU over its 30 s (limit 9); the harmony
  rows hardly moved (0.5 -> 0.7 moves a minute).
- hoerprobe11: "Passt" (20.11.2026) -- Phase 7.5 closed.

## The siblings' changes of 19./20.11.2026 carried over (20.11.2026, evening)

The user asked to carry the sensible changes of Noctuary and Empyrean of the last two days over to Zodiacal. Measured
without the card: `granular_brain_audit` (Tools/render/brain_audit.cpp, Empyrean's additiv_brain_audit; Engine::
seedConductors seeds the conductors as prepare() does) and Tools/audit/music_audit.py (Empyrean's measures on this
bank; `--compare`). The fixed set: 400 presets drawn with random.Random(2011) from the 10,240 (every one has its
conductor on), an hour each, stepped by one GPU block, seed 0x5EED; parameters as set, the matrix not moving them.

| | b3a671e | conductor (353d783) | arrival 15 (9c47196) | figures (ab1bf14) |
|---|---:|---:|---:|---:|
| conductor onsets | 89,105 | 89,493 | 89,288 | 89,288 |
| doubling (the other's pitch) | 8,127 | 0 | 0 | 0 |
| self unison | 1,421 | 0 | 0 | 0 |
| restrike within 30 s | 42,737 | 36,933 | 36,384 | 36,384 |
| let go before its attack | 476 | 562 | 0 | 0 |
| own / cross rub | 0.00 / 0.00 % | 0.00 / 0.00 % | 0.00 / 0.00 % | 0.00 / 0.00 % |
| figure onsets | 83,119 | 83,119 | 83,119 | 85,954 |
| figure on a pitch still sounding | 17,081 | 16,109 | 15,824 | 0 |
| figure held under twice its attack | 2,565 | 2,565 | 2,565 | 0 |

- **The conductor from the family's source** (353d783): Tools/family/ClusterBrain.h.in and sync_brain.py (Noctuary
  f652f6e, as mirrored in G:\Tools\VRAudio\Family\core), the copy generated with `--product granular` (1275 lines in,
  193 out; the source needed no change, Follow Light and untilNext() are in it); ctest `brain_in_sync`. It brings the
  rest by pitch, no conductor on the other's pitch, A4, the arrival repairs (off until the engine sets them), the
  tension log and the jam's hearAlso() / yieldToHeard() / soundingHz() (inert without a call).
- **Arrival repairs** (6ae8446, 9c47196): Zodiacal had the fault -- 562 of 87,980 notes (0.64 %) let go before their
  attack, most in the Breathing presets -- so the engine sets BrainParams::m_arrive (Engine::setArriveMask, default
  15 as Noctuary since the user's decision of this evening) and the attack (a conductor's voice rises linearly over
  Attack, velocity does not change it). 0 is the program without them, row for row; `--arrive N` in zodi_render and
  the audit. Selftest `Arrival` (no card): 372 -> 0 short notes under a 6 s attack.
- **Empyrean's figure corrections** (ab1bf14; d9c2fc3, f3cea79, and the 19.11. drawFigureNote they build on): no
  figure note on a pitch a figure holds or that is not yet 22 dB down (22/60 of Figure Release here: Zodiacal's
  release falls 60 dB, Empyrean's 43), moved to the nearest free chord fit or left out (6,884 / 402); the pace twice
  Figure Attack at the least, a note held twice its attack (801 of the 3,152 presets with figures play them slower,
  median x1.38). The figures' onsets rose 3.4 % (Empyrean: -1.7 %): where the old fall-back sank onto one chord tone
  the figures now play lines. Selftest `FigureNotes` (no card): 3,933 notes, 0 / 0.
- **Not carried that evening:** the jam (E3) -- Zodiacal had the role in Frame's settings but no Jam.h/Jam.cpp
  transport (carried on 21.11., below).
- **The pitch rest after release** (21.11.2026, the user: "JA bitte"; Empyrean cd1bad8): Zodiacal set no Retrigger, so
  41 % of the conductors' onsets struck a pitch the same conductor had let go less than 30 s before.
  Engine::readBrainParams now gives each conductor Empyrean's `pitchRest()` (nine tenths of its rate, 30 s at the
  least unless that is more than four of its decisions, 120 s at the most). Audit, same 400 presets, both stepped by
  one GPU block (work/ueb/s3.json -> s4b.json): restrike 36,384 -> 0, onsets 89,288 -> 88,968 (-0.36 %), silence
  3,818 -> 3,795 s over the 400 hours, rub 0.00 % / 0.00 %, figures 85,954 -> 85,768 (moved 6,884 -> 7,771, left
  out 402 -> 588), still none on a sounding pitch or short. (The commit d69f0ce gives -0.7 % and 4,253 s: that "after"
  was stepped by eight blocks, the "before" by one -- not comparable; the restrikes are 0 either way.) Selftest
  `PitchRest` (no card): 268 of 462 onsets on the code before, 0 of 470 after.

## The rest of the siblings' changes (21.11.2026, night)

The user: "Bitte baue die Optimierungen von Empyrean und Noctuary auch in Zodiacal ein." Done without agents (the
user, 20.11. late: none until he says otherwise), one commit each:

- **The music audit as a ctest** (df24d25, Empyrean e0efcc7): `music_audit.py --check/--update/--jobs`, golden
  Tests/golden/music_audit.json (200 presets, an hour each, one block a step); ctest `music_audit` (slow, two
  processes) 230 s. It bites: without the pitch rest restrike 0 -> 18,494, FAIL.
- **Never again and a preset browser** (3704337, Empyrean ffdf8a8): "Browse" in the header opens Frame's
  PresetBrowser (search, the corners as sections, the moods as groups, star, recent), with a ring beside the star;
  the arrows (stepPreset) and every journey (JourneyPlayer::setSkip) pass a marked preset by. Frame.h/.cpp changed
  here only -- the seven generators with the same Frame are untouched. Selftest `NeverAgain` red without the rule.
- **Who plays** (3dcb721, Empyrean 31126a5): GrainDot::m_source, the cloud's grains in the colour of who plays them,
  a legend, a line counting the notes; Empyrean's ticker not carried.
- **The family jam** (Noctuary f652f6e, Empyrean dfe2f43/b566d4d): Jam.h, Jam.cpp, JamNotes.h as the siblings',
  Settings::jamHear (on by default), "Jam" in the header (Off, Lead, Follow, Hear leader); the engine follows the
  leader's root, hears its notes (hearAlso for both conductors) and, leading, publishes what both conductors sound.
  The leader's section energy is not used (Zodiacal has none). Off it renders byte for byte as before (Cinder Thread,
  90 s, ef9af23f...). Selftest `Jam` on the card: a leader publishes 4 notes and none before it leads; a follower's
  root moves to the leader's pitch class; against three heard notes two minutes rub 73.0 s deaf, 0.0 s hearing.
  pluginval green (22 s). Not tried: two running instruments on the network.
- **Not carried:** the night director (D3) -- it needs the bank measured as played, the fourteen GPU hours of 7.4
  the user put off ("Später"); the night guard (C3) -- Zodiacal has no near layer; the journeys reordered by measured
  transitions (D2/D2b) -- Zodiacal's brain audit has no pairs mode yet.
- Tests at each commit: granular_selftest on the card (all parts), ctest doccheck and brain_in_sync; pluginval at the
  end (23.7 s, passed). The listening page (both versions, same seeds, six presets and a control that renders
  bit-identical): G:\Tools\VRAudio\plan_tools_2026-11-20\listen_zodiacal\page.

## Phase 7.4 (21.11.2026, 0.7.0): the bank as played (docs/PLAN_SOUND.md 5.4)

The user: "Bitte einmal Zodiacal vermessen, aber möglichst schnell." **Every preset may have changed** (the user,
18.11.2026: "Natürlich dürfen sich in 7.4 alle Presets ändern!"): its Master is new, and the grains' gains changed
with the fix below.

- **Faster** (a190d3e): `zodi_render --measure-bank --jobs N`, N engines in one process (processes of their own take
  the card by turns); work/bank10k/run.py drives chunks of 256 with 12 engines, holds the card through
  G:/Tools/Games/gpu_card.py and stops on GPU_PAUSE.txt (a rerun resumes). Some five hours instead of fourteen.
- **The measure found bursts** -- 111 presets over -8 LUFS loudest 3 s, peaks up to +19.6 dBFS: a grain took its first
  unit's lift (up to +24 dB for a quiet unit) and read on into a bell's stroke. **Fix** (Grains.cu `bear`,
  `SpanLiftSlack`): the loudest unit a grain reads may take no more than 6 dB over its own lift. The bank measured
  again with it: loudest 3 s median -18.2 LUFS, 5-95 % -23.5 .. -11.6, the loudest -4.8 (Far Mist Root, a swell of
  6-10 s); 35 presets over -8 (the bursty bank: 111, the loudest +3.0). Against the bursty bank 3,137 presets moved
  more than 0.5 dB, 755 more than 3 (698 quieter -- the bursts --, 57 louder: of four checked three swell over 6-10 s,
  one rises at the window's end).
- **Levels, map, journeys** from work/bank10k/bank.json: `make_presets.py --levels` (each Master -12.0 .. +12.0 dB, one
  at the limit), `make_map.py` (10,240 points, 15 routes), `make_journeys.py` (86).
- **The Master is a volume** (Engine.cpp): the instrument hears its loudness as before the Master as set. Heard after
  it, a preset levelled 7 dB down heard itself 7 dB quieter, so its Loudness routes and the reservoir (fed by Loudness,
  clamped at -70 dB) played another piece than the one measured at 0 dB. At 0 dB nothing changes (the bank's measure
  stands); 8 of the 64 below moved. Selftest `HeardBeforeMaster`: the Loudness source the same at Master 0 and -12.
- **The levels as played** (Tools/audit/level_spread.py, 64 presets drawn with the seed 74, each as the bank measured
  it but with its own Master and the ceiling on): loudest 3 s minus -16.8 median -0.1 LU, 61 within +-1.5; outside
  Wide Burst Plasma +1.8, Wide Burst Chronicle +2.2, Deep Icicle -2.5 (before the Master fix: Far Dust Rod -3.6, now
  -1.2; Deep Icicle -2.5 was +1.4). These are presets whose loudest moment moves with any small change: Far Air Frost,
  Master +0.27 dB, plays 1.2 LU over.
- **One performance each**: with other dice the same preset's loudest three seconds swing by several dB -- Lattice
  Ledger -16.8 (the bank's dice) against -16.1 / -20.2 / -20.5, Wide Burst Plasma -15.0 against -26.8 / -26.9 /
  -17.5. The measure's 45 s after 20 s catch a swell of the slow form (7.3) or not. The level is right for the
  performance measured; levelling by several performances or longer stretches is open (GPU hours -- ASK).
- The set's audit (work/audit/p74, against p75c):
  most rows within a few tenths. The bursts' fix shows in the presence: its ticks 238.7 -> 213.9 a minute (beyond
  the limit 15 -> 11 of 24), its grit beyond the limit 7 -> 3, and the outliers 5.15 -> 4.80 LU with none beyond 9
  (Cloud Bowl's bells, 9.9 LU over their 30 s in 7.5, gone). Two rows slip a tenth past their corridor: presence over
  low -21.11 (-21 .. -17.5) and the presence's side -1.60 (-1.5 .. 1.5). Missed as before: low 60-250 (-2.31), air
  (-48.85), coherence (0.05), the harmony (stands 9.5 s, 0.8 moves a minute), fifths (0.38).
- Listening: hoerprobe12 (work/renders/hoerprobe12) -- twenty presets of the moods not heard before, from a cold start,
  three minutes each, **at the bank's own levels** (not levelled one by one).

## The layers' mixer and the player's presets (18.12.2026)

- **Mix** (as in Noctuary a384714/1296098): Mute and Solo for eight layers (granular::LayerE) -- the conductor, Brain 2,
  the played keys, the figures and near events, the drops, the bed (grains: each request carries its layer in bits
  8 .. 11 of m_bus, Engine::pushRequest; the GPU's render kernel scales a grain by its layer's gain on the line across
  the block, renderKernel<true>, only while a layer is off one -- at rest renderKernel<false>, the kernel as before),
  the floor (ground, sub and Spread together, after the floor's ceiling in mixDown) and the sky (rendered alone and
  laid in while it fades). Engine::setLayerMix(mute, solo), read once per GPU block, 0.1 s linear. The processor owns
  the masks; not a parameter. While a layer of grains is held down the leveler holds its gain and FloorMatch its
  levels (setHold). The cloud's split by who began a note cost nothing on this path, so the conductors and the keys
  are three strips. Checked: zodi_render "Cloud Bowl" 20 s, old and new exe the same file (sha256 b1b2204b67c8a0ab);
  selftest LayerMix (set and let go before a note: the same samples; the fade's line; Mute; Solo; Mute over Solo).
- **The Master in the mixer** (24.12.2026, as in Noctuary, after a patch by Barry at Maximum Movement Theatre): the last
  strip, the Master's fader and a stereo peak meter (ZodiacalProcessor::takePeaks). No Pan: a layer's grains each stand
  in a place of their own. Its picture: ZODIACAL_SHOT=<file.png>;0;mixer.
- **Your presets** (as in Empyrean): files `<name>.zodiacal` -- the state's XML (every parameter, "mod", "preset") --
  in Documents/Zodiacal/Presets; Save / Save as (file chooser) / Load a file / the folder under **Save** in the header;
  listed first in the menu ("Your presets") and the browser ("Yours"). Loading sets what a factory preset sets
  (keptByPresets stay), no guests. Not in the journeys or the map.

## Open

- **The sound plan, Phase 7 (docs/PLAN_SOUND.md, 18.11.2026):** the user on 0.6.0 -- still far too little bass, too
  bright, hardly harmonic, no epic width and depth. 7.0-7.3 done (7.3: wide lows, planes, the slow form); 7.5, the
  conductors (the user, 19.11.2026: "Die sollten wir auch unbedingt so hier übernehmen!"), done in two sessions
  (Noctuary's ClusterBrain rounds and Brain 2; Empyrean's figures as the near tones; docs/PLAN_SOUND.md 5.5);
  hoerprobe11 passed (20.11.2026): 7.5 is closed. 7.4 done (21.11.2026, 0.7.0): the bank measured as played,
  levelled, the map and the journeys from it; hoerprobe12 waits for the user. Open from it: the levels are one
  performance each (other dice swing a preset's loudest 3 s by several dB) -- whether to level by several (ASK).
- **The siblings' changes of 20./21.11.2026** (sections above): the user to listen (listen_zodiacal). Open from
  them: a live jam with two running instruments; the night director and the journeys by measured transitions (the
  bank is measured now, 7.4). Cinder Thread's 3.7 LU after the port are levelled with the bank (7.4).
- Listening (the user): hoerprobe6 - 11 passed (19./20.11.2026; hoerprobe11, the figures: "Passt"); hoerprobe7b (the
  chord mask) not answered.
- Listening (the user): hoerprobe5 (work/renders/hoerprobe5, the 15 of hoerprobe3, levelled to -16.8 LUFS).
- Rich's measured conductor carried to Noctuary's Sleep Concert pack and Empyrean's Sleep Concert group (the user asked).
- pluginval (13.11.2026): one segfault ten seconds in, in the first run right after another session's GPU job had
  ended; thirteen runs since, all clean. Watch for it.
- Listening (the user): the archetypes, the palettes, the Drops, the Haze at 100,000 grains a second.
- Next phases to discuss: own recordings as a corpus (a folder of WAV/FLAC), descriptor targets drawn from a picture or a recording (Find by
  sound), morph between presets, the family jam, Quest, the manual, a release.
- Clips are loaded whole; a large palette is trimmed to the card's budget (768 MB per generation). Excerpts per clip
  would give more variety per megabyte.
