# Zodiacal -- the sound plan (Phase 7): bass, highs, harmony, width and depth

Written 18.11.2026 (Fable 5.2) after measuring; to be carried out by Opus 5.5, one phase per session.
State of the code it refers to: commit cbc50f3 (0.6.0). Line numbers are that commit's.

The user, on 0.6.0 (presets and conductor): "noch immer extrem bassarm und höhenreich und leider wenig harmonisch.
Auch die epische Breite und Tiefe fehlt meiner Meinung nach im Mix."

Phase 6 had closed with "bass, presence and air inside Rich's range in all fifteen". Both are true: the yardstick was
wrong, not the ear. Section 1 says what the yardstick missed, section 2 what the code does that causes it, section 3
the targets, section 5 the phases.

## 0. How to use this plan

- One phase per session, in the order given. A phase ends with: its numbers (section 3) measured, the tests once,
  a local commit, a listening set, a section "Phase 7.x" appended to docs/PLAN.md (what was done, before/after
  numbers, what did not work) -- and then **stop for the user's verdict**. Do not start the next phase unasked.
- Every phase begins with a **cause probe**: a few short renders of one preset with single stages switched off
  (`zodi_render --preset N --set key=value`), measured with the audit, so the work goes where the numbers say the
  cause is. The causes named in section 2 are read from the code; the probe confirms or re-ranks them.
- Where the plan says **ASK**, the decision is the user's; do not pick for him.
- Decided by the user on 18.11.2026 (section 7): the bass aims at **Rich's upper quartile** (his first answer was the
  median; after the ear test he chose D); the five anchors proposed in 5.0 stand; in 7.4 **all** presets may change, the first 256 included.
- If a step turns out wrong or impossible, say so in the phase's PLAN.md section and take the smallest step that
  still moves the phase's numbers. Do not widen the scope.

## 1. What was measured (18.11.2026)

Tools (18.11.2026; both merged into `Tools/audit/sound_audit.py` in Phase 7.0): the family's mix_audit.py
measures against Rich's stored rows, and new measures read from his recordings on the NAS. Raw numbers:
`work/audit/baseline_0.6.0/` (not in git). Zodiacal = the fifteen files of work/renders/hoerprobe5.
"Rich" = his **arhythmic** recordings (rhythm <= 0.15 in work/refs/rich_conductor, the ones the user means):
142 of the 228 rows of Family/tools/refs/robertrich.json for the long-term measures, 24 recordings (three minutes
each) for the new ones. Empyrean and Noctuary = their Sleep Concert presets (work/renders/empyrean/base, 4 files;
work/renders/noctuary/final, 8 files).

Shares are dB of the whole, medians over 3 s blocks unless said otherwise. For Rich: lower quartile / median / upper.

| measure                                   | Zodiacal 0.6.0 | Rich, arhythmic        | Empyrean | Noctuary |
|-------------------------------------------|---------------:|------------------------|---------:|---------:|
| bass 56-141 Hz (`bass_med`)               |           -8.6 | -9.4 / -7.4 / -4.2     |     -6.7 |     -2.1 |
| low 60-250 Hz (`low60_250_med`)           |           -4.5 | -5.8 / -3.9 / -2.7     |     -5.3 |     -1.9 |
| sub under 56 Hz (`sub_med`)               |          -15.2 | -33.2 / -25.5 / -13.1  |    -13.9 |    -12.2 |
| presence 1.4-5.7 kHz (`pres_med`)         |          -18.5 | -29.0 / -23.1 / -18.5  |    -17.3 |    -21.7 |
| presence, loud tenth (`pres_p90`)         |          -14.6 | -23.8 / -17.3 / -12.3  |    -14.4 |    -17.7 |
| presence over low (`pres_over_low_med`)   |          -15.5 | -24.6 / -18.9 / -12.2  |    -12.1 |    -19.8 |
| pitch sharpness (`pitch_sharp`)           |          0.168 | 0.201 / 0.249 / 0.386  |    0.587 |    0.201 |
| energy in 5 pitch classes (`pitch_top5`)  |          0.524 | 0.480 / 0.587 / 0.764  |    0.955 |    0.544 |
| presence grit (`grit_pres`)               |          0.269 | 0.212 / 0.246 / 0.271  |    0.106 |    0.196 |
| presence ticks a minute (`ticks_pres`)    |            191 | 107 / 150 / 209        |       81 |      132 |
| correlation 56-250 Hz (`corr_low`)        |           0.57 | -0.31 / 0.04 / 0.31    |     0.69 |     0.94 |
| side over mid 56-250 Hz (`width_low`)     |           -5.6 | -2.7 / -0.4 / +2.8     |     -7.4 |    -15.0 |
| side over mid 1.4-5.7 kHz (`width_pres`)  |           -2.0 | -2.3 / -0.5 / +2.4     |     -3.1 |     -1.7 |
| loudness range LRA, LU (mix_audit)        |            5.5 | 8.0 / 11.3 / 13.6      |        - |        - |
| coherence 250 Hz-8 kHz `coh_mid`          |           0.05 | 0.09 / 0.18 / 0.31     |        - |        - |
| correlation under 120 Hz (mix_audit)      |           0.89 | -0.08 / 0.19 / 0.47    |        - |        - |

What the measures are (sound_audit.py's docstring has them all): `pitch_sharp` -- the spectrum 220-3520 Hz folded to one octave at 10 cents;
of a pitch class's +-50 cents, the share in its centre 10 cents, mean of the five strongest (a clean, in-tune tone is
high; detune, chorus, noise are low). `pitch_top5` -- the share of that energy in the five strongest 30-cent classes
(noise: 0.125). `grit_pres` -- the presence band's envelope modulation at 20-150 Hz over its mean. `ticks_pres` --
times a minute the presence envelope jumps to twice its one-second median.

Read together:

1. **Tilt.** Bass over presence is 9.9 dB in Zodiacal and 15.7 dB in Rich's median: **six dB brighter**. Presence
   alone is 4.6 dB over his median: Zodiacal's median is his upper quartile, half the presets are brighter than
   three quarters of his recordings. The air (over 5.7 kHz) is *not* the problem any more (-44 against -39).
2. **The sub eats the bass.** Zodiacal holds a constant sub at -15 dB (Rich's median -25.5), most of it at 25-40 Hz
   (third octaves 25/31/39 Hz: +6 / +6 / +8 dB over Rich) where few systems play and the ear is 20 dB less
   sensitive. The audible bass is 1.2 dB under his median and far under the upper half of his recordings (-4.2) --
   and 2 dB under Empyrean, 6.5 dB under Noctuary, which the user's ear knows.
3. **The bass is one bare tone.** The ground voice is low-passed at 1.6 times its fundamental
   (Engine.cpp:55 `GroundCorner`): a sine at 65-123 Hz with no harmonics. Third octaves over the fifteen files show
   a comb: the root's octaves +4 to +6 dB (157 / 315 / 630 / 1260 Hz), the bands between them -1 to -3 dB
   (198-250, 400-500 Hz). The warm body between 130 and 500 Hz is hollow.
4. **The balance swings.** Within one file the presence share moves between -30 and -11 dB (Mosaic Chime,
   Cloud Bowl), the bass between -6.6 and -21.5 dB. A long-term average hides both; the ear hears the worst half
   minute.
5. **Pitches do not stand.** `pitch_sharp` 0.168: Zodiacal's *upper* quartile (0.191) is under Rich's *lower*
   (0.201), a third of Empyrean's. Less of the energy sits on the chord (`pitch_top5` 0.52 against 0.59; Rich's clear
   recordings 0.72-0.80).
6. **The highs are rough.** A quarter more ticks than Rich, 2.4 times Empyrean's; grit 0.27 against 0.25 / 0.11.
   Empyrean has as much presence as Zodiacal and nobody calls it bright: there the presence is sine partials, here it
   is grain edges.
7. **The lows are mono, everything else is a wash.** Rich's lows are as wide as his highs (side = mid, correlation
   around 0); Zodiacal's are folded to mono (correlation 0.57-0.89, the 63 Hz octave 11 dB narrower than his).
   Above 250 Hz the opposite: coherence 0.05 -- nothing can be placed anywhere, there is no foreground in front of
   the field (Rich 0.18). Width without anything standing in it is not depth.
8. **Nothing swells.** LRA 5.5 LU against 11.3. The leveler (Phase 6, up to 5:1) flattens the slow form together
   with the outliers it was built for.

### Why "inside Rich's range" was wrong

- The range was the quartiles of **all 228** recordings, sequencer pieces included. The arhythmic ones are 2.6 dB
  darker in the presence and 3.4 dB in the air.
- "Inside q1..q3 **per band**" lets the bass sit at the bottom edge and the presence at the top edge at once. The
  floor's bass aim (-10.6, Engine.cpp:319) *is* his lower quartile; the tamer's aims (-16.5 / -33.5, Engine.cpp:43-44)
  are his median **plus** 2.2 / 2.5 dB -- against the arhythmic median they are +4.8 / +5.9 dB.
- Long-term shares say nothing about time (4), tuning (5), roughness (6), image (7) or form (8).
- hoerprobe5 was fifteen hand-picked presets of the first 256, each levelled by file. The bank as the user plays it
  has 10,240 presets whose gains predate the chain (measured on 0.6.0 so far: 2,578 presets, loudest 3 s between
  -29.3 and -19.0 LUFS for the middle 90 %). A preset played 6 dB too quiet sounds thin whatever its shares.

## 2. What in the code causes it (read 18.11.2026, to be confirmed by each phase's cause probe)

Bass and highs
- `Core/src/Engine.cpp:43-45` tamer aims and its 8 dB limit; `:2240-2242` its shelves (6 s follower, 1 dB/s: a
  bright burst is over before it is tamed).
- `:47-55` ground: octave from C2 (`GroundLow` 36), corner 1.6 f0, sub under 50 Hz at `SubShare` 0.45; `:319`
  `m_floorMatch.setAims( -10.6f, -16.0f )`.
- `:307-312` ImageLo/Hi and BalanceLo/Hi from all of Rich; BalanceMatch moves a band 4 dB at most
  (`Core/src/Balance.cpp:29-30`).
- `Core/src/Grains.cu:283-290`: a grain's brightness is its unit's centroid moved by the transposition; nothing
  knows how much of a unit lies in the presence band. `Engine.cpp:1212-1215`: octave draws put grains an octave up
  whatever the voice's register.

Harmony
- `Core/src/Corpus.cpp:410-463` (`analyseUnits`): chroma = every FFT bin of a 4096 window (10.8 Hz) added to its
  **nearest** pitch class. Under about 370 Hz a bin is wider than a semitone; partials count as notes (a tone's
  third harmonic is "a fifth", its fifth "a major third"); how far a unit stands from the tempered pitch is not
  measured, so a unit 40 cents off is transposed by whole semitones and stays 40 cents off.
- `Grains.cu:285`: `fitEff = tonal * fit + (1 - tonal) * NoiseFit` -- a noisy unit gets a fixed fit and passes into
  any chord. `:291-293`: nothing costs for notes a unit holds **outside** the chord (a pad that is itself a chord
  brings its own). `:301` with `Engine.cpp:1226`: the Gumbel temperature (0.005 + 0.25 variety^2) is of the size of
  the whole fit difference between a good and a mediocre unit.
- `Engine.cpp:1192` `makeTemplate( note, CHORD )`: a voice's grains may land on any pitch class of the chord.
  `:1230`: every grain gets a Gaussian detune, plus `centsOff` from the modulation.
- The catalogue knows more than the engine uses: 5,452 of the 8,328 clips are tonal textures made at a known note
  (`CatalogClip::m_midi`), each with a harmonicity (`m_harm`) and a harmony class (`m_harmony`); the kernel uses the
  note only to pick the octave.
- After the grains: ensemble, blur (random phases), tape wow in the feedback loop -- each smears pitch a little.

Width and depth
- `Core/src/Params.cpp:224` Bass Mono defaults to 120 Hz; `Engine.cpp:2203` removes the side below it;
  `:239` the hall's send is cut below 150 Hz (no low end in the hall at all); ground and sub are centred mono voices.
- `Engine.cpp:1239`: every **grain** draws its own far share (Distance +- 0.15), `:1232-1234` its own pan
  (Width times a random number). No voice stands near or far, left or right: every voice is everywhere.
- The leveler (Phase 6) works on the whole programme with a window that grows to 90 s; a swell of two minutes is
  inside its reach.

## 3. Targets

Measured on the **audit set** (5.0: 24 presets as played from a cold start, five minutes each) by
`Tools/audit/sound_audit.py --set`, time-resolved, against Rich's 159 calm recordings measured the same way
(`Tools/audit/refs/rich_calm.json`). A target is a corridor around his **median** -- not his quartile range -- and the
set's median *and* its worst preset both count. Recentred on the 159 in Phase 7.0 (the first numbers came from a
sample of 24); "0.6.0" is the baseline set (work/audit/base_0.6.0), Rich's quartiles beside it.

| measure              | 0.6.0  | Rich q1 / med / q3    | target (set median) | no preset beyond |
|----------------------|-------:|-----------------------|---------------------|------------------|
| `bass_med`           |  -8.1  | -12.1 / -8.6 / -6.2   | -7.0 .. -5.4 (D)    | under -8.6       |
| `low60_250_med`      |  -4.7  | -6.5 / -4.7 / -2.7    | -4.2 .. -2.8        | under -5.5       |
| `sub_med`            | -15.1  | -28.1 / -21.2 / -12.7 | -24 .. -18.5        | over -16         |
| `pres_med`           | -19.0  | -27.5 / -23.6 / -19.4 | -25 .. -22          | over -19         |
| `pres_p90`           | -14.8  | -21.3 / -16.8 / -12.6 | -18.5 .. -15.5      | over -13.5       |
| `pres_over_low_med`  | -13.6  | -23.3 / -18.2 / -12.5 | -21 .. -17.5        | over -15.5       |
| `air_med` (7.1)      | -46.8  | -45.6 / -39.9 / -34.6 | -45.5 .. -38.5      | under -52        |
| `pitch_sharp`        |  0.19  | 0.23 / 0.28 / 0.36    | >= 0.25             | under 0.20 *     |
| `pitch_top5`         |  0.59  | 0.54 / 0.65 / 0.74    | >= 0.60             | under 0.48 *     |
| `grit_pres`          |  0.27  | 0.22 / 0.26 / 0.32    | <= 0.26             | over 0.32        |
| `ticks_pres`         |   203  | 116 / 163 / 216       | <= 165              | over 216         |
| `corr_low`           |  0.57  | -0.13 / 0.16 / 0.41   | -0.1 .. 0.3         | over 0.5         |
| `width_low`          |  -5.6  | -3.8 / -1.4 / 1.2     | -3 .. +1            | under -5         |
| `width_pres`         |  -1.8  | -3.0 / -0.3 / 1.9     | -1.5 .. +1.5        | under -3         |
| `coh_mid`            |  0.04  | 0.10 / 0.17 / 0.31    | 0.12 .. 0.28        | under 0.08       |
| mono fold-down loss  |  -2.0  | -3.6 / -2.6 / -1.6    | >= -3.5 dB          | under -4.5       |
| LRA (10 min render)  |   7.8  | 7.9 / 10.4 / 13.0     | 8 .. 13             | under 6.5        |
| `jump_max` (outliers)|   4.3  | 4.8 / 6.4 / 7.9       | <= 7                | over 9           |
| harmony stands, s    |   7.7  | 3.2 / 3.9 / 6.0       | 3 .. 6              |                  |
| harmony moves/min    |   2.2  | 7.4 / 11.4 / 15.1     | 7 .. 15             |                  |

\* presets whose palette is a field palette, or whose archetype is Dust, are exempt from the two pitch rows (marked
"noise" in Tools/audit/audit_set.json: 8 of the 24).

**The bass (the user, 18.11.2026): his upper quartile -- variant D of the ear test.** He first chose the median; over
all 159 calm recordings that is -8.6 dB, and the 0.6.0 set already stands at -8.1, so the ear test added D (B with the
bass at his upper quartile) and he chose D. The bass row is a corridor around -6.2 that holds D's -5.6 .. -5.7; the low
row and presence over low moved with it (D measured -2.8 .. -4.6 and -16.3 .. -20.5). The rows around it still carry
most of the gain:
what he heard as missing bass came from the presence 4.5 dB over his median (bass over presence
5 dB short), a sub at -15 dB (his median -21) of energy at 25-40 Hz that counts as bass in no ear, lows folded to mono
(correlation 0.57 against 0.16), a ground that is one bare sine -- and a bank played between -21 and -31 LUFS, unlevelled
(the levels wait for 7.4), where quiet presets lose their bass first. C's width was not answered with D: the width
rows stay at his median, and hoerprobe6 asks again. If hoerprobe6 still sounds thin with all rows met, **ASK** -- do
not raise the bass past this row on your own. The user on hoerprobe6 (19.11.2026): "Passt, weiter mit 7.2" -- the bass
and the top as they are; nothing said on the width, so its rows stay at his median for 7.3.

Kept from Phase 6, must not get worse: the outliers (`jump_max`, a 3 s window over the median of its 30 s; Rich's own
median is 6.4 LU, so the corridor is his, the limit catches the worst: 0.6.0 had 10.4 in Far Frozen Cello); the
harmony stands 3-6 s, 7-15 moves a minute (rich_measure.py). As played from a cold start the 0.6.0 bank fails both
harmony rows (7.7 s, 2.2 moves) -- Phase 6 had measured two presets after a warm-up. Part of it is the pitch rows:
rich_measure.py finds notes by a harmonic sieve, and blurred pitches give it fewer notes to move. Re-measure after 7.2
before touching the conductor.

The numbers are the tripwire, the user's ear is the verdict (memory: averages do not make music). Each phase's
listening set carries Rich excerpts beside the renders for that reason.

## 4. Working rules for the implementing session

- No agents, subagents or workflows. Work directly.
- **GPU:** one job at a time across all sessions. Before any CUDA run read `G:/Tools/Games/GPU_BELEGT.txt` and
  `GPU_PAUSE.txt`; if another session's flag stands, wait or do CPU work. Write your own flag while you run, remove
  only your own. Long jobs: BelowNormal priority, 3 workers at most (work/bank10k/run.py shows how, GPU class
  included). Keep GPU tests short.
- Tests once per phase, before its commit: `.\build.ps1 msvc -Test` (granular_selftest), pluginval several runs
  (docs/PLAN.md, Phase 4 and 6: new parameters must be neutral in setState), the style of docs/STYLE.md
  (Doxygen template, clang-format at 120 columns -- format only the lines you touch).
- Commit locally, German commit messages like the log's. Never push. Never mention installing: the user installs.
- Patch scripts go through the Write tool, not heredocs; assert every replacement count before writing.
- Do not change Noctuary, Empyrean or Family/tools; new reference files and tools live in this repository
  (`Tools/audit/`). Recordings are never copied into a repository: statistics only. Listening excerpts of Rich's
  recordings stay in `work/` (ignored by git) and are never published.
- The bank measure (work/bank10k) is **held by the user**; `work/bank10k/bank.json` is a partial merge (2,578 of
  10,240, measured on 0.6.0). Do not run it and do not feed it to `make_presets.py --levels` before Phase 7.4.
- A new unit layout invalidates `%LOCALAPPDATA%/Zodiacal/Units`: bump the cache's version, never delete the folder
  by hand with a recursive remove.

## 5. The phases

### 5.0 Phase 7.0 -- the yardstick, and the ear before the code (one session, mostly CPU)

Goal: one command that says pass or fail per target, and the user's answer to "how much bass, how wide" before any
C++ changes.

1. **`Tools/audit/sound_audit.py`** from the two scripts in `Tools/audit/` (they work; merge and tidy them).
   Done 18.11.2026: all arhythmic recordings found on the NAS (161, the spoken introduction left out) instead of the
   142 that mix_audit had rows for.
   - `--refs`: measure all 142 arhythmic recordings on the NAS
     (`<the albums' folder>`, rows per recording, resumable, BelowNormal, about
     an hour and a half) into `Tools/audit/refs/rich_calm.json` -- statistics only. Three stretches of three minutes
     per recording instead of one. Add: the share of the strongest pitch class against the next four (`pc_top1`),
     and mix_audit's image measures per octave (width, coherence, spread) for the same 142 rows.
   - `--set <folder>`: measure a folder of renders, print section 3's table with pass / fail per row and the three
     worst presets per row, write `<folder>/audit.json`. `--compare a b` prints two runs side by side.
   - It also prints, from the 142 rows, the tables the engine needs: BalanceLo/Hi, ImageLo/Hi (quartiles *and*
     medians), the floor's and the tamer's aims.
2. **The audit set** (`Tools/audit/audit_set.json`): the fifteen of hoerprobe5 **by name** (Cloud Bowl, Mosaic
   Chime, Dust Shard, Choir Psalm, Scan Bow, Haze Drone, Pulse Harp, Scan River, Rain River, Breathing Night, Dust
   Hull, Breathing Engine, Frozen Ritual, Haze Crackle, Mosaic Archive -- hoerprobe5's file numbers are the old
   bank's, the 0.4.0 bank puts them elsewhere) plus nine drawn with a fixed seed from the rest, one per mood at
   least. Mark the noise archetypes. `Tools/audit/render_set.py`: every preset **as played from a cold start**
   (the first minute counts: that is what stepping through presets sounds like), five minutes, the preset's own
   gain, three workers, the GPU flag. Render and measure 0.6.0 once: that is the baseline every phase compares to.
   One ten-minute render of four presets for the LRA row.
3. **The ear test** (offline, Python, no engine change) on four of the fifteen (Choir Psalm, Haze Drone, Scan Bow,
   Cloud Bowl), each levelled to -16.8 LUFS, into `work/renders/vorhoertest/`:
   - A: as it is.
   - B: third octaves matched to arhythmic Rich's median (smoothed, at most +-8 dB, minimum-phase FIR), the sub
     under 40 Hz taken down 8 dB.
   - C: B with wide lows: below 300 Hz the side raised to the mid's level by decorrelating the channels (an
     all-pass pair or a Hilbert pair, not a delay), the presence band's side +1.5 dB.
   The bass level is decided (Rich's median, which is B), so there are no louder-bass variants; the test is the
   cheap check that the targets sound right to him before any C++ is written for them.
   Beside them five one-minute excerpts of Rich at the same loudness as anchors (the user agreed, 18.11.2026):
   Nest "Memories Of Wandering, Part 1"; Inner Landscapes "Part 4"; Humidity "Lost Caverns Of Caryatis";
   Perpetual "Part 2"; Below Zero "Star Maker".
   **ASK** the user: does B have enough bass and a dark enough top, is C's width right. If he says so, move the
   rows of section 3 and write the new numbers there.
4. No engine change, so no tests; commit the tools and the updated targets.

**Done 18.11.2026** (the tools are as described above; what differs or was found):
- `--refs`: 161 calm recordings on the NAS, 159 measured (two under two minutes), 54 minutes at three jobs. The
  tables for 7.1 and 7.3 (`sound_audit.py --tables`; bands under 56, 56-141, 141-449, 449-1425, 1425-5700, over 5700):
  - BalanceMatch, his quartiles: Lo { -26.0, -10.5, -4.4, -10.8, -25.1, -43.0 }, Hi { -8.8, -5.6, -2.2, -4.9, -16.2,
    -32.3 }, medians { -17.3, -7.9, -3.3, -7.1, -20.9, -38.0 }; the plan's corridor (bass and low mids median -1 ..
    +1.5, presence and air q1 .. median): Lo { -26.0, -8.9, -4.3, -10.8, -25.1, -43.0 }, Hi { -8.8, -6.4, -1.8, -4.9,
    -20.9, -38.0 }.
  - ImageMatch (63/125, 250, 500/1000, 2000/4000, 8000/16000 Hz): Lo { -4.1, -4.0, -3.9, -3.3, -2.4 }, Hi { 0.8, 1.3,
    1.5, 1.7, 1.4 }, medians { -1.8, -1.0, -0.8, -0.6, -0.3 } -- wider than the old table (-7.4 .. -0.4 for the lows).
  - Floor (3 s blocks): bass 56-141 q1 -12.1, median -8.6, q3 -6.2; sub q1 -28.1, median -21.2, q3 -12.7.
  - Tamer: presence median -23.6, air -39.9 -> aims (median + 1 dB) -22.6 and -38.9 (they stand at -16.5 / -33.5).
- The audit set renders in 15 minutes (three at once), the audit measures it in about three. The bank as played is
  **not levelled**: Presets.inc carries no Master since 0.4.0 (make_presets.py ran without --levels; the bank
  measure is held), so the 24 play between -21.0 and -30.7 LUFS -- quiet presets lose their bass to the ear first.
- The ear test is `Tools/audit/ear_test.py`, into work/renders/vorhoertest: A as it is, B Rich's calm median, C B
  with wide lows, and **D** B with the bass at his upper quartile (added because the median turned out to be where
  Zodiacal's bass share already is). The EQ needed up to 12 dB (+-8 left Choir Psalm's and Scan Bow's presence 4 dB
  over his); all files at -16.8 LUFS, a 10 ms limiter on the few peaks over -1 dBFS. Measured after it: B's presence
  -21.5 .. -22.7 (his -23.6), sub about -20 (his -21.2), bass -7.3 .. -7.7 (his -8.6); C's lows at a correlation of
  0.2 and -2 dB side over mid (his 0.16 / -1.4); D's bass -5.6.
- **The user's verdict (18.11.2026): D** -- the bass at his upper quartile. Section 3's bass row became
  -7.0 .. -5.4 (no preset under his median), the low row -4.2 .. -2.8 and presence over low -21 .. -17.5, where D
  measured; the BalanceMatch corridor's bass entry becomes his q3 -1 .. +0.5, Lo -6.6, Hi -5.1. C's width was not
  answered: the width rows stay at his median, hoerprobe6 asks again.

### 5.1 Phase 7.1 -- bass and highs (one session)

Goal: the rows `bass_med` to `ticks_pres` of section 3, at the source first, the master only finishing.

Cause probe (Choir Psalm and Scan Bow, two minutes each): floor aims raised by 3 dB; `tame=1` against `tame=0`;
drops off; `calm=1`; octaves 0; the bank's `bright` minus 0.1. Note which moves `pres_med`, `ticks_pres`.

1. **Tables from the calm references** (`sound_audit.py --tables`), with the ear test's offsets: BalanceLo/Hi become a corridor around the
   target curve -- **bass his upper quartile -1 .. +0.5 dB** (the user's D: Lo -6.6, Hi -5.1), low mids median
   -1 .. +1.5 dB, **presence and air q1 .. median** (nothing brighter than
   his median passes untrimmed). `Engine.cpp:307-312`.
2. **The bass that is heard.**
   - The ground keeps harmonics two to four: `GroundCorner` 1.6 -> about 4.3, a steeper slope above it (24 dB an
     octave), so 2 f0, 3 f0 (the fifth) and 4 f0 fill 130-500 Hz; not the fifth harmonic (a major third: wrong over
     a minor chord). The leveler of the ground (`GroundRms`) then needs its level set again.
   - The sub: `SubShare` and the floor's sub aim down until `sub_med` is at -22 or below; what it frees goes to the
     bass aim. A sub under 32 Hz is not played: it doubles the ground instead.
   - The floor's bass aim set so that `bass_med` lands in its row of section 3, around his upper quartile (-6.2;
     the ear test's D measured -5.6) (remember: FloorMatch's meters read a
     pure tone at half its power -- docs/PLAN.md Phase 3 -- with harmonics this changes; measure, do not compute).
   - Check the hollow: third octaves 198-250 and 400-500 Hz of the set's median within 3 dB of Rich's median.
3. **Presence at the source.**
   - A voice's brightness target falls with its register: `r.m_bright` minus about 0.08 per octave over C4
     (`Engine.cpp:1220`); the +12 octave draw only for voices under C5.
   - `BrightOverCost` 3 -> 5 (`Grains.cu:23`); the bank's `bright` draws 0.08-0.12 lower, `focus` not under 0.5.
   - If 7.2 has not been done yet, stop here for the source; the per-unit presence share comes with the new unit
     layout (5.2 step 1) and its gain trim then.
4. **The tamer as a dynamic shelf.** Aims: the arhythmic median + 1 dB (-22.6 / -38.9 from the 159; check them in
   its own stereo measure, a 6 s follower against the audit's 3 s blocks); limit 8 -> 10 dB; the follower rises in 1.5 s and falls in 8 s; the cut moves
   4 dB/s down, 1 dB/s back. `pres_p90` is its row.
5. **Grit.** The cause probe decides between: longer attacks for grains whose brightness after transposition is over
   about 0.55 (15 ms at least); more overlap on voices over C5; `calm` higher in the tonal archetypes; the drops
   3 dB lower and capped in brightness. Rows `grit_pres`, `ticks_pres`.
6. Selftest: with a harmonic test corpus, a ground on D shows power at 147 and 220 Hz within 12 dB of its fundamental and nothing at 367 Hz
   above -30 dB; the tamer's existing test at the new aims. Audit the set, compare with the baseline.
7. Listening set `work/renders/hoerprobe6` (the fifteen, levelled to -16.8 LUFS, the anchors beside them). Commit.
   **Stop.**

**Done 19.11.2026** (what differs from the steps above or was found; the set `work/audit/p71`, against
`work/audit/base_0.6.0`):
- **Cause probe** (`Tools/audit/probe.py`: presets rendered with single stages changed, measured like the audit;
  work/audit/probe71*): only Brightness moved the presence at the source (0.1 lower: -0.9 / -2.7 dB); the tamer at its
  old aims took 1.2-1.5 dB; Calm, the drops and the octaves moved neither presence nor grit. The floor's aims +3 dB
  had no knob to probe and were set in step 2. Single renders diverge chaotically from run to run: ticks scatter by
  +-20 a minute, an outlier by +-4 LU in one preset -- read the set, not one preset.
- **Step 1** as written, but the sub's upper edge -14 instead of his upper quartile (field recordings' rumble stood
  5-10 dB over his calm median) and the air's lower edge -40 instead of -43 (see below).
- **Step 2 differs** -- four things the plan did not foresee:
  - *One low pass at 4.5 f0* made a ground of units that hold little fundamental (Choir Psalm's voices) all harmonics:
    low middle, no bass, and FloorMatch, which can only fill the bass band with it, kept it silent (-40 .. -60 dB;
    Choir Psalm's first minute: bass -15.7). The ground now goes two ways: its fundamental as before (low pass at
    1.6 f0, its own leveler) and its harmonics in a band 1.6-4.5 f0, the fifth harmonic notched (Q 3), at the
    fundamental's gain but never over -3 dB of it. Selftest: 2 f0 -5.9, 3 f0 -10.0, 5 f0 -48.7 dB.
  - *FloorMatch's closed form* held the bass down by the sub: a ground at 65-123 Hz reads 7-12 % of its power in the
    sub meter, over a sub aim of -24 dB by itself. The bass is solved first, the sub then (Gauss-Seidel, two rounds;
    Balance.h).
  - *The sub* plays an octave under the ground (32.7-61.7 Hz), never two -- not in unison with the ground: the units
    are not tuned before 7.2, and a sine beside a grain some cents off beats. SubShare 0.45 -> 0.3; the floor's aims
    bass -7.8, sub -24 (by the set).
  - *Jumps at chord changes*: over a ten-second decay the ground's leveler lifted it 20 dB and FloorMatch 12 dB more;
    the next full grain came in 10-14 dB over its half minute (Scan Bow, Breathing Night). The leveler reads the
    fundamental's bass band (FloorMatch's meter) instead of its power and lifts over 6 s (1.5); FloorMatch averages
    the voices over 20 s (4). Scan Bow's outlier 9.0 -> 4.1 LU.
  - The hollow: third octaves at 198, 250, 397 and 500 Hz stand -0.6, -2.5, -3.1 and -2.5 dB from his median -- at the
    edge; 79 and 157 Hz stand +4.8 and +6.3 over it (the ground's fundamental and octave; the band rows pass).
- **Step 3** as written; the bank's Brightness 0.05-0.09 lower (0.08-0.12 left the set 1 dB darker than his median).
- **Step 4**: aims his median + 2 dB, not + 1: the tamer measures before the floor, which adds about a dB; + 1 left
  the presence at -25. And the air shelf gives back what the presence shelf took from the air, under its aim.
- **The air** -- a row added in 7.1 (section 3), since it fell unseen: darker units and the lower voices'
  transposition took it from -46.8 to -53.7 dB, 14 under his calm median, while the ear test the user chose (D) had
  it at -39.3. BalanceMatch may now raise the air by 12 dB (4 before) from -70 dB of the whole (-50) and its lower
  edge is -40: the set's air -47.1, 1.5 dB under his first quartile -- asked with hoerprobe6 whether the top sounds
  dull; the user (19.11.2026): "Passt, weiter mit 7.2". The air stays as it is.
- **Step 5**: the drops 3 dB lower, their brightness falling with the register as a voice's, capped at 0.55 and held
  to (Focus 0.6) -- one drop in Far Frozen Cello still rises 13 LU over its half minute (it did 10.4 in 0.6.0;
  without drops 4.5). **Grit and ticks did not move**: none of Calm, the drops, the octaves, Brightness, Noise,
  Patina, Blur and Ensemble, or Detune changed them consistently (probe71f); the densest overlap (Slow Cloud Keys,
  78 grains) ticks most. They are the texture's envelope statistics, not single clicks: handed to 7.2 (tuned units,
  no NoiseFit for tonal requests, the chord mask), measured again there.
- **Results** (0.6.0 -> 7.1, Rich's median): bass -8.1 -> -6.3 (-8.6; target -7 .. -5.4), low 60-250 -4.7 -> -3.0,
  sub -15.1 -> -19.9 (-21.2), presence -19.0 -> -24.2 (-23.6), its loud tenth -14.8 -> -17.8, presence over low
  -13.6 -> -20.3 (-18.2), air -46.8 -> -47.1 (-39.9), grit 0.27 -> 0.28, ticks 203 -> 214, LRA 7.8 -> 9.4 (10.4),
  outliers 4.3 -> 6.6 (6.4; 5 of 24 over 9). Worse, for 7.3: the lows' correlation 0.57 -> 0.72 and their width
  -5.6 -> -7.9 dB -- the louder ground is near and narrow and Bass Mono folds it. Unchanged, for 7.2: pitch and harmony.
- Listening set `work/renders/hoerprobe6` (`Tools/audit/listen_set.py`: the fifteen from the set's renders, cold
  start, the first three minutes, each at -16.8 LUFS; Rich's five anchors beside them).

### 5.2 Phase 7.2 -- harmony (two sessions: units and kernel; then mask, voicing, bank)

Goal: `pitch_sharp` >= 0.25 and `pitch_top5` >= 0.60 over the set, the tonal archetypes >= 0.30 / 0.72 -- and the
user hearing chords. Empyrean's 0.59 / 0.95 is the family's far end, not the goal: grains may breathe.

Cause probe (Choir Psalm, Haze Drone, Breathing Night -- 0.60/0.16, 0.67/0.24, 0.30/0.12): each alone, then all:
`detune=0`; the modulation off (`--mod ""`); `ens_mix=0`; `blur=0`; feedback and patina off; `variety=0`;
`harmony=1`; `chord=0`; a palette of single-note textures only. Rank them. If one of the cheap ones (detune,
modulated cents, ensemble) carries most of the loss, fix that first and re-measure before building anything.

1. **Units, second layout** (`Core/include/granular/Corpus.h`, `Core/src/Corpus.cpp`, `Core/src/Grains.cu`):
   `CorpusUnit` 80 -> 96 bytes (six float4; the kernels read `units + 5 * i`, the static_assert, the upload, the
   cache's version). New fields:
   - `m_tune`, cents (-50 .. 50): how far its pitches stand from equal temperament at 440 Hz;
   - `m_pitch`, 0 .. 1: how much of its power one harmonic series explains (one note: high; a chord, noise: low);
   - `m_pres`, 0 .. 1: its share in 1.4-5.7 kHz (log axis like `m_noise`);
   - one spare.
   Analysis: a longer window for pitch (16384 frames centred on the unit, Hann), peaks by parabolic interpolation
   between 60 Hz and 5 kHz; a harmonic sieve (candidates from the eight strongest peaks and their halves and thirds;
   a candidate's score = the power of the peaks within 25 cents of its multiples up to the twelfth, over all peak
   power) gives the fundamentals; the **chroma is built from the fundamentals** the sieve explains (up to three,
   by score) plus the unexplained peaks at half weight -- not from bins; `m_tune` is the weighted circular mean of
   the series' deviation from the tempered grid. For a clip made at a known note the note is the prior: if the
   sieve's best fundamental is within a semitone of it (any octave), take the note's pitch class as the chroma's
   first entry.
   Selftest: a harmonic tone at A3 + 30 cents gives `m_tune` 30 +- 4 and `m_pitch` > 0.85; a three-note chord
   `m_pitch` < 0.6 and three chroma entries; noise `m_pitch` < 0.2; a low tone at 82 Hz lands on E.
2. **The kernel** (`Grains.cu:240-301`, `bear` at `:136-140`):
   - exact tuning: the grain's rate takes `semis + cents - m_pitch * m_tune`;
   - foreign notes cost: `harmony * ForeignCost * sum of chroma[k]^2 where the turned template is under 0.05`,
     `ForeignCost` about 1.5;
   - a voice that asks for tone (`r.m_noise` < 0.35) gets no `NoiseFit`: `fitEff = tonal * fit`, plus
     `harmony * SalienceCost * (1 - m_pitch)`, `SalienceCost` about 0.5; the texture voices (noise asked) keep
     today's rule;
   - for those tonal requests the temperature is halved;
   - the presence trim: a grain's gain falls by up to 6 dB as its unit's `m_pres` (moved by the transposition) exceeds
     what its voice's brightness allows (finishes 5.1 step 3).
   Selftest: with a corpus of one in-tune and one 40-cent-sharp tone, both sound in tune (two partials less than
   5 cents apart in the render); a chord clip is not chosen for a single-note voice when a single note is there.
3. **Less smear after the grains** -- only what the cause probe showed: the bank's `detune` (cents) and the depths
   of modulation rows on pitch, the ensemble's depth, the feedback's tape wow, each lowered for the tonal archetypes
   until the row moves.
4. **The chord mask** (new, `Core/include/granular/Blur.h` / `Core/src/Blur.cpp` beside Nebula, its RealFft):
   on the **far plane and the sends to room and hall** (not the near plane: its latency of one frame is a
   pre-delay there and would be a lag under the fingers here). Frame 4096, hop 1024, magnitudes only, phases kept.
   Per bin a gain between `floor` and 1: 1 within about 30 cents (Gaussian) of a partial of any sounding note --
   voices, bed, ground, in the conductor's own tuning, partials while they are under 5 kHz and further apart than
   the mask is wide -- and `floor` = -18 dB times the parameter between them; over 5 kHz the mask is open (the
   tamer's business). The gains glide per bin (up in 0.3 s, down in 1.5 s), so a chord change is a cross-fade.
   Parameter `chord_mask` ("Tune", Harmony page), 0 .. 1, default 0.5; neutral in setState (pluginval). The bank:
   0.5-0.8 for the tonal archetypes, 0.15-0.35 for the noise archetypes (their weather stays weather, tinted).
   Selftest: noise through the mask at 1 on a chord shows 12 dB between a partial's bin and the middle between two.
   This is the step that makes harmony certain however a palette is drawn; steps 1-2 make it sound like the
   instrument rather than like a filter. Do both.
5. **Voicing** (`Engine.cpp` around `:1186-1240`, `updateBed`; the conductor's own rules stay):
   - the near voices (5.3) play their own note: the bank's `chord` share at most 0.35; the far voices may spread
     over the chord as now;
   - the bed carries the chord's other notes first (third, fifth, seventh before the root), from C3 (`BedLow` 55 ->
     48), so 130-500 Hz holds more than the root's octaves; `pc_top1` (5.0) near Rich's;
   - octave doubling: `octaves` at most 0.4 in the bank.
   Check with rich_measure.py on the set: thirds 0.30-0.42, fifths 0.18-0.28, minor sevenths 0.12-0.25 of the
   pairs sounding (Rich: 0.36 / 0.22 / 0.20), the harmony standing 3-6 s as before.
6. **Palettes** (`Core/src/Catalog.cpp`, paletteClips; `Tools/presets/make_presets.py`): in a tonal archetype at
   least 60 % of a palette's clips are tonal textures with `m_harm` >= 0.5; field recordings feed the texture voices
   and the drops.
7. Audit, selftest, pluginval. `work/renders/hoerprobe7`. Commit after session one (steps 1-3) and after session
   two. **Stop** after each.

**Session one done 19.11.2026** (steps 1-3; the set `work/audit/p72` against 7.1's `work/audit/p71`):
- **Cause probe** (work/audit/probe72*, 120 s from a cold start; Choir Psalm / Haze Drone / Breathing Night at
  0.14 / 0.24 / 0.12): detune 0, the modulation off, ensemble 0, blur 0, feedback and patina off, variety 0,
  harmony 1, chord 0 each moved `pitch_sharp` -0.02 .. +0.07, all of them together +0.06 / +0.05 / +0.01. Not in the
  list and the largest single one: **the swarm's pitch walk** (40 cents times Swarm, each voice its own walk: two
  voices on one note some 13 cents apart at the bank's median Swarm) +0.07 / +0.07 / -0.01. The grains dry (every
  stage after them off) +0.05 / -0.07 / -0.01; the grain's window (length 1.6 s, plateau 0.8, spray 0, coherence 1)
  at most +0.05 each. The renders are reproducible now (a second base render equal to the first). Not probed: a palette
  of single-note textures -- there is none; of the catalogue's 5,452 tonal clips 3,920 are single notes, 938 chords and
  594 melodic scales (its harmony class says which). The library's tuning (120 tonal clips, the sieve in Python):
  median 2.8 cents from 440 Hz, upper quartile 7.8, 18 % over 10 cents, 8 % over 20.
- **Step 1** as written, and: a candidate with no fundamental of its own (no peak at it of 1 % of its series'
  strongest) scores half -- else C3 explains C4, E4 and G4's partials and a chord reads as one note; peaks from 30 Hz
  (a low E2's fundamental lies under 60); the clip's note is a prior for single-note clips only (`catalogHarmony()`):
  a chord's or a scale's root is not its units' note; `m_tune` is stored times how sure the sieve is (its explained
  share from 0.25 to 0.6), the kernel takes it off as it is; `m_pres` on four decades like `m_noise`. Cache version 7.
  Selftest: A3 + 30 cents -> tune 30.2, pitch 1.00; C major -> three notes, pitch 0.41; noise -> pitch 0.00; 82 Hz -> E.
- **Step 2** as written, and: the floor's ground keeps NoiseFit and pays no foreign notes -- with either, Dust Shard's
  bass fell from -6.3 to -17 dB (Glass & Ice: its inharmonic units read as several notes, its ice and snow have no
  lows); the presence trim starts at the library's upper tenth for the voice's brightness (`m_pres` 0.18 + 1.55 *
  brightness; 150 clips, 16,858 units) and takes 3 dB at most -- 6 dB from the upper quartile took the loud tenth's
  presence under the corridor and did not move the ticks. Selftest: D4 + 40 cents lands within 3 cents of D4 (0.0),
  a single-note voice takes the single note over a chord that holds it.
- **Step 3**: only what the probe showed -- the swarm's pitch walk 40 -> 8 cents at Swarm 1, 30 % of it each voice's
  own, the rest the walk all voices share; ground and bed take the whole walk (their 0.3 / 0.5 of it moved them
  against the voices). After steps 1-2 the swarm was the main smear left (Swarm 0 then: +0.14 on both). The bank's
  detune, the modulation depths, ensemble and wow stay: after the swarm, detune 0 and ensemble 0 moved -0.03 .. +0.02.
- **Results** (7.1 -> session one, Rich's median): `pitch_sharp` 0.188 -> 0.236 (0.28; target >= 0.25 **not yet**;
  presets under 0.20: 10 -> 3 of 16), `pitch_top5` 0.59 -> 0.68 (0.65), grit 0.28 -> 0.26 (0.26), ticks 214 -> 212
  (163; 11 of 24 over 216), bass -6.3 -> -6.3 (under his median 4 -> 1 of 24), low 60-250 -3.0 -> -2.5, sub -19.9 ->
  -23.4, presence -24.2 -> -23.8, its loud tenth -17.8 -> -18.2, presence over low -20.3 -> -21.4 (0.4 dark of the
  corridor), air -47.1 -> -47.9, outliers 6.6 -> 6.0, the set's median loudness -25.1 LUFS as before.
- **Worse**: the loudness range of the long four 9.4 -> 7.4 LU (6.95 / 8.0 / 7.4 in this session's three runs; the
  limit 6.5 holds) -- mostly Choir Psalm (11.9 -> 7.9), 3-4 LU quieter and without its swells. Diagnostic builds with
  the new costs, the tuning and the trim off left it 3.0 LU quieter: the new chroma alone chooses other anchors, and
  the swells were single clips' crescendos its followers read along. The harmony rows (the audio's own moves) fell
  further, 2.9 -> 0.9 moves a minute, 7.8 -> 9.4 s standing -- re-measure them after session two, as section 3 says.
- Session two: the chord mask (4), voicing (5), palettes (6), then the pitch rows and the harmony rows again; ticks
  and grit with the mask. Listening set `work/renders/hoerprobe7` (the fifteen from `work/audit/p72`, -16.8 LUFS,
  Rich's anchors beside them).

**Session two done 19.11.2026** (steps 4-6; the set `work/audit/p72s2` against session one's `work/audit/p72`; the
user on hoerprobe7: "Ja, weiter mit Sitzung zwei"):
- **Step 4** as written (`ChordMask` in Blur.h/.cpp; `chord_mask` "Tune" in the Tuning box, default 0.5; the bank
  0.5-0.8, 0.15-0.35 for a field palette or Dust), and: a note's first **twelve** partials under 5 kHz, not all of
  them -- simulated on a five-note chord with its bed (C2 G2 E3 C4, E3 G3 B3), all partials left the mask 94-100 %
  open over 1.4 kHz and 84 % at 450-1400 Hz (their gaps narrower than the mask), twelve 36 % and 69 %; a partial's
  Gaussian at least a bin wide (11.7 Hz: under 670 Hz 30 cents are less than a bin, and a partial's window spreads it
  over the bins beside it); two partials closer than 1.5 times their widths open between them; with no note sounding
  the mask stands open. The far plane is masked after Far Low Cut -- its lows stay undelayed beside it (late, they
  would comb against the same grains' near share) -- and the near grains' send to the hall on its own; the frame
  (85 ms at 48 kHz) is taken off the room's and the hall's pre-delays (a pre-delay under it gives 85 ms). The notes:
  voices, bed, ground and a drop while it sounds, in the conductor's tuning and the swarm's shared walk. Selftest:
  open, the round trip is the input N samples late (-136 dB); at 1 on C major, noise between G4 and C5 stands 17 dB
  under noise on C4, measured after the gains settled (over the first seconds they still glide down, 1.5 s); with no
  note the mask stands open.
- **Step 5**: the bed from C3 (`BedLow` 48) takes the chord's third, then fifth, then seventh, the root last -- the
  root being the ground's pitch class; the bank's `chord` scaled into 0 .. 0.35 (times 0.35, so the archetypes keep
  their order; there are no near voices before 7.3, so the cap holds for all voices until then), `octaves` at most
  0.4 (697 presets). The floor's selftest runs without the bed: the bed's C3 lies under 141 Hz.
- **Step 6**: a tonal palette (any but the eight field palettes) draws at least 60 % tonal textures (harmonicity
  >= 0.5): the tonal clips not drawn yet take the places of the last other clips. It moves Deep Space (about 0.43
  before), Ritual (0.57) and Everything (0.57); the rest were at 0.73-1.00. Selftest: Deep Space 0.60, Ritual 0.60,
  Water 0.23 (untouched).
- **Results** (session one -> two, Rich's median): `pitch_sharp` 0.236 -> 0.247 (0.28; target >= 0.25 **not quite**;
  presets under 0.20: 3 -> 1 of 16, Haze Turbine 0.197), `pitch_top5` 0.68 -> 0.70, grit 0.26 -> 0.25 (passes),
  ticks 212 -> 205 (8 of 24 over 216, 11 before), the long four's loudness range 7.4 -> 8.25 LU (**in the corridor**
  again), bass -6.3 -> -6.3, sub -23.4 -> -22.4, presence -23.8 -> -24.1, its loud tenth -18.2 -> -17.8, presence
  over low -21.4 as before (3 presets beyond the limit, 0 before), air -47.9 -> -48.0, the set's median loudness
  -25.1 -> -25.45 LUFS (the mask takes 0.3-0.9 LU).
- **Probe** (work/audit/probe72s2, 120 s; Cloud Bowl, Scan Bow, Haze Turbine): the mask off against the bank's
  -0.01 / -0.04 / -0.03 `pitch_sharp`, at 1 +0.00 / +0.02 / +0.00 more, everything far (`distance=1`) +0.01 / -0.00 /
  +0.06. The mask's range is used; what Rich's 0.28 still lacks is not in the far plane.
- **The intervals** (5.2 step 5's check; new audit rows from rich_measure.py, Rich's from his conductor rows: thirds
  0.36, fifths 0.22, minor sevenths 0.20): thirds 0.28 -> 0.29 (0.30-0.42 **no**), fifths 0.39 -> 0.40 (0.18-0.28
  **no**), sevenths 0.16 -> 0.17 (yes). The voicing did not move them because **the conductor's chords are where the
  fifths come from**: its voices alone (zodi_render --trace-every 1, 30-180 s, the sixteen tonal presets, envelopes
  over 0.3) hold thirds 0.25, fifths 0.40, sevenths 0.04 -- the grains and the bed add thirds and sevenths to that.
  The harmony rows, re-measured as section 3 asked: 10.3 s standing (3-6), 0.9 moves a minute (7-15). Both are the
  conductor's; this plan keeps its rules in 7.2 -- asked whether a conductor step comes before 7.3: Noctuary's and
  Empyrean's (a second conductor, figures as near tones, the conductors hearing each other) are being built still, so
  **7.3 first** (the user, 19.11.2026); the conductor phase after them.
- Listening set `work/renders/hoerprobe7b` (the fifteen from `work/audit/p72s2`, -16.8 LUFS, Rich's anchors beside
  them).

### 5.3 Phase 7.3 -- width, depth and the slow form (one to two sessions)

Goal: rows `corr_low` to LRA. The picture to build: one or two voices that *stand somewhere* close, a field far
behind them, lows that surround, and a level that breathes over minutes.

Cause probe (Haze Drone, Choir Psalm): `bass_mono=40`; the hall's send cut at 70 Hz; `width=0.2` on all voices;
`leveler=0`; measure `corr_low`, `coh_mid`, LRA (ten minutes for the last).

1. **Wide lows.**
   - Bass Mono's default 120 -> 50 Hz (`Params.cpp:224`), the bank 40-60. The far plane's low split
     (`Engine.cpp:2103`) must not follow it down: give it its own 125 Hz.
   - The ground as two streams, left and right, with their own unit choices (different seeds), panned about
     +-0.6; the floor measures both channels' power already.
   - The sub as a quadrature pair (left the sine, right about 70 degrees behind): correlation near 0.3, 1.7 dB lost
     in mono.
   - The hall's send cut 150 -> 70 Hz (`Engine.cpp:239`); if the tail then booms (third octaves 80-160 Hz over
     Rich's upper quartile), raise the hall's own low cut (`setSpace`'s third argument, `:2074`) before touching the
     send. The mono row guards all of this.
2. **Planes instead of a mist.**
   - A voice gets its plane when its note begins: near, middle or far. Its grains take the voice's distance
     (`Engine.cpp:1239`: the per-grain +-0.15 becomes +-0.04) and, for a near voice, the voice's pan (the per-grain
     pan spread times 0.15). New parameter `planes` ("Depth", Space page), 0 .. 1, default 0.6: at 0 today's
     behaviour, at 1 near = Distance - 0.35, far = Distance + 0.35. The conductor's lead voice (Auto Lead) is near;
     with four or more voices a second one; the bed and at least two voices are far. Neutral in setState.
   - Near stays clear: no blur, ensemble or diffuser on the near plane (check `mixDown`, `Engine.cpp:1810-2110`,
     which buses each stage takes); early reflections and the near reverb place it; about 2 dB over the far plane.
   - Far is far: the hall's pre-delay 40-90 ms and its tail cut (already 3.5 kHz) in the bank, the far plane 4 dB
     under the near, wide (Far Width up to 1.3).
   - ImageLo/Hi from the calm references (`--tables`), as a corridor around his medians; the side's air shelf
     (`m_midSide.set`'s second argument, `:2203`) from 0 to about +2 dB if `width_pres` asks for it.
   Rows: `coh_mid` 0.12-0.28 with the spread not under 0.33 (audit.json holds both per octave).
3. **The slow form.**
   - The leveler keeps catching outliers and lets the form through: its long window 90 -> 300 s, its default 0.6 ->
     about 0.35; the short branch (2 s) as it is. The outlier row of section 3 must still pass.
   - The bank writes form rows into every preset's matrix: one phrase envelope (a period of 90-240 s, a rise of
     30-60 s) on the master (+3 .. +6 dB), the hall's send, the density and, lightly, the brightness -- one swell,
     together; today's `lfo1>master` rows of 0.06-0.09 stay as the small breath. If the envelopes cannot be that
     long, lengthen their range (Params) rather than adding a source.
   Row: LRA 8-13 LU on the ten-minute renders.
4. Audit, selftest (a near voice's grains within +-0.1 of its pan; correlation of a ground alone under 0.5; the
   leveler passes a 4 dB swell of 120 s with less than 1 dB of loss), pluginval. `work/renders/hoerprobe8`, with
   one ten-minute piece. Commit. **Stop.**

**Session one done 19.11.2026** (steps 1 and 2; the set `work/audit/p73` against 7.2's `work/audit/p72s2`; the
user: "erst mal 7.3", the conductor phase after Noctuary's and Empyrean's conductors settle):
- **Cause probe** (work/audit/probe73a/b; Haze Drone, Choir Psalm, 300 s, the 7.2 build): `bass_mono=40` took the
  lows' correlation -0.30 / -0.12 and widened them +3.4 / +2.5 dB -- the lever; the hall's send cut at 70 Hz -0.04 /
  -0.02 and +0.5 dB; `width=0.2` nothing. Ten minutes, `leveler=0`: the loudness range +0.8 / -0.2 LU (session two).
- **Step 1** as written: Bass Mono 50 Hz (the bank 40-60), Envelop's bell from its own 125 Hz, the hall's send cut
  150 -> 70 Hz; the ground in two halves (`m_groundR`, its own grains and walk, the same note, each at half the
  power) and the sub a quadrature pair (70 degrees). The halves at +-0.7 failed the selftest (0.60): an equal-power
  pan at 0.7 leaks cos(0.35 pi) = 0.45 into the other side by itself, so **+-0.9**, the jitter +-0.1 (0.27-0.38).
  The boom check: third octaves 80-160 Hz as in 7.2 (79 Hz -2.7 -> -2.8, 99 Hz -5.9 -> -6.8, 157 Hz +0.4 -> +0.7 of
  the whole) -- the peaks over Rich's upper quartile at 79 and 157 Hz were there before (the ground's notes), so the
  hall's own low cut stays.
- **Step 2**: a voice's plane when its note begins (`Voice::m_plane`; by hand near; the conductor's first near, two
  from four voices on, then two far, then the middle); `planes` "Depth" (Distance box), default 0.6: near
  Distance - 0.35 x Depth and 2 dB x Depth louder, far the reverse, a grain's distance about its voice's 0.15 -> 0.04.
  A near voice is a point (its grains' pan spread and its clips' own stereo times 1 - 0.85 x Depth) and its grains go,
  with Depth's chance, to a third GPU bus (`m_bus` 2, out channels 6/7) past the blur and the ensemble -- the early
  reflections and the near reverb place it, the hall's send leaves it out. The voices stand further apart (0.6 + 0.3 x
  Depth of the side). Far Width 1.05-1.3 in the bank where no mood set it, the hall's pre-delay 40-90 ms. ImageLo/Hi
  as a corridor around Rich's calm medians (+-1.5 dB). The side's 3 kHz bell +2 dB (width_pres asked for it).
- **What the planes did wrong first** (and how it was found): with every near grain clear, a noise preset's near voice
  stood dry in front -- Rain River's presence +5.0 dB and 109 ticks a minute more, Night Burst Cyclone's +6.1 dB
  (probe73f, Depth 0 against the bank's); so the bank gives Depth 0.5-0.75 to tonal presets (6240) and 0.1-0.3 to a
  field palette, Dust or noise from 0.45 (4000), and a near grain goes clear with Depth's chance. Middle voices as
  points too (tried) narrowed the presence 1.5-2.2 dB for 0.02 of coherence: only the near ones. The resonators
  skipped the new bus (a near voice lost its Resonance): they run on all six now.
- **Coherence** (`coh_mid` 0.06 -> 0.05, the row **not met**): not the reverbs. Rich's mids are coherent per band
  (0.17) but hardly correlated and wide (-0.5 dB over 500 Hz) -- time differences between his channels, as from
  spaced microphones; ours are amplitude-panned points in a diffuse field. Chord renders (coh_hunt, 40 s, three
  notes): as set 0.12; all space off and the grains without scatter or clip stereo 0.39; the master stages off as well
  (ImageMatch's moving side EQ, Balance, Tame, Leveler, Width) 0.61; no conductor and no hall 0.91 -- every stage
  takes a little, the conductor's many voices at changing places in the same bands most. Points raise the chord to
  0.16, the presets by 0.00-0.02. What would move it is a structure: per-voice time differences instead of level
  pans, fewer voices held longer (the conductor phase), the image matched without a moving side EQ. Not in this phase.
- **Results** (7.2 -> 7.3, Rich's median): `corr_low` 0.74 -> **0.16** (0.16; 19 presets over the limit -> 0),
  `width_low` -8.3 -> **-1.4** dB (19 -> 0), `width_pres` -1.95 -> **-1.37** (in the corridor), mono loss -1.35 ->
  -2.41 dB (>= -3.5), `coh_mid` 0.06 -> 0.05 (0.17, no); presence -24.06 -> -24.11, its loud tenth -17.8 -> -18.1,
  presence over low -21.4 -> -21.5, `pitch_sharp` 0.247 -> **0.26** (target 0.25 reached), the long four's loudness
  range 8.25 -> 8.9 LU, outliers 5 -> 1 of 24, bass -6.3 -> -6.0, sub -22.4 -> -22.8; ticks 205 -> **222** (the near
  grains unblurred, 13 of 24 over 216), grit 0.25 -> 0.26.
- Selftest: a near voice's grains within +-0.1 of its place, the ground alone 0.27 (under 0.5); `granular_selftest
  <part>` runs one test; Resonance tested at Depth 0 (the hall had sustained the resonated note; a near voice is
  dry), the ground's harmonics over 18 s on the middle (over 6 s the octave its few grains were drawn into moved the
  fifth 5 dB). An older state without `planes` or `chord_mask` keeps its sound (both set to 0 in setState).
- Listening set `work/renders/hoerprobe8` (the fifteen from `work/audit/p73` at -16.8 LUFS, Choir Psalm's ten-minute
  render whole as 16, Rich's anchors beside them).
- Session two: step 3, the slow form.

**Session two done 19.11.2026** (step 3; the set `work/audit/p73s2` against session one's `work/audit/p73`; the user
on hoerprobe8: "Passt, Sitzung zwei"):
- **The leveler** (now `GrainLeveler`, Leveler.h): its long window 90 -> 300 s and a **knee of 3 dB** -- within it
  nothing moves, beyond it the excess is pressed as before. Not the plan's lower default: without a knee 0.35 would
  still have taken a 4 dB swell of two minutes to 1.7 dB (ratio 2.4 on all of it), and the strikes the leveler is
  there for would have come through 1.5 dB further; with the knee it stays at 0.6. Selftest (`GrainLeveler` alone):
  the swell of 4 dB over 120 s keeps 4.0 dB, a strike 15 dB over the level is taken down 7.8 dB.
- **The form rows**: Env 6 a Swell over 90 - 240 s in every preset (Speed 8 / period; its octave rows, where 829
  presets drew Env 6 for them, swell along), and `env6>master` +3 .. +6 dB, `env6>hall_send` +0.05 .. 0.10,
  `env6>bright` +0.015 .. 0.03 -- **not the density**: a probe on Choir Psalm (work/audit/probe73h, 300 s, each row
  taken out in turn) showed the density's swell tipping the balance at every crest (presence +1.4 dB, sub -3.2) and
  adding no range, the master's carrying the range (+1.0 LU) with every share as it was, the hall's send nothing
  measurable; the brightness halved (0.03 - 0.06 took the presence up 0.4 - 0.9 dB). The first set with all four rows
  (work/audit/p73s2a): range 9.05 LU, presence -22.6.
- **The floor's ceiling** reads the master as set, not as the matrix moves it (`m_base`): with the swell it sank 3 - 6
  dB at every crest and held the sub down just where the music grew (Cloud Bowl; Choir Psalm never reached it).
- **Results** (session one -> two, Rich's median): the long four's loudness range 8.9 -> **10.05** LU (11.3; Cloud Bowl
  12.6, Choir Psalm 10.6, Scan Bow 9.5, Haze Drone 8.7), outliers 4.85 -> 5.55 LU (2 of 24 over 9, 1 before),
  presence -24.1 -> -23.9, its loud tenth -18.1 -> -17.7, bass -6.0 -> -6.1, sub -22.8 -> -22.9, the width rows as in
  session one (lows 0.16 / -1.4 dB, presence -1.49 dB), grit 0.26 (8 of 24 over 0.32), ticks 222. The set plays 1-3.5
  LU louder as played (the swell's mean) -- the bank's levels are 7.4's.
- Listening set `work/renders/hoerprobe9` (the fifteen from `work/audit/p73s2` at -16.8 LUFS, Choir Psalm's ten
  minutes whole as 16, Rich's anchors beside them).

### 5.5 Phase 7.5 -- the conductors (two sessions; runs BEFORE 7.4)

The user, 19.11.2026, after hoerprobe9 ("Passt") and with 7.4's measure put off ("Später"): "Bitte schau dir erst mal
die Dirigenten von Empyrean und Noctuary an. Die sollten wir auch unbedingt so hier übernehmen!" It runs before 7.4:
the bank's levels must be measured on the conductors it will play with.

**What they have that Zodiacal has not** (read 19.11.2026):
- **ClusterBrain.** Zodiacal's copy is Noctuary's of 15.10.2026 (73cd905; the header said d263f54) plus its own Follow
  Light and countdown. Since then Noctuary added four rounds, Empyrean took all four: Root Every (1dd4675; the root's
  shortest stand a knob, was 240 s fixed), the two conductors hear each other (20fac56, `listenTo`), the veto against
  a semitone, major seventh or tritone to the other's notes from Consonance 0.5 (8b33ea0, `againstOther`), a conductor
  hears its own notes (c2ca493, `rubsOwn`, `stepRubs`: no minor second beside a sounding voice, a semitone step lets
  the old note go within 2 s). Noctuary measured them on 200 presets an hour each: semitones across the two 3.6 ->
  0.5 %, tritones 1.3 -> 0.06 %, minor seconds within one 3.9 -> 0.3 %, as many note changes as before.
- **Brain 2**, a second conductor in the background. Noctuary's has eleven knobs (own register, holds, consonance,
  golden); Empyrean's five (on, interval, density, rate, depth: Free mode, the first one's holds twice, its register the
  first one's moved by the interval, its own dice) -- Zodiacal takes Empyrean's, its plane the far one.
- **Figures** (Empyrean 11.11.2026, own page): up to four short motifs, each on a loop of its own length (the first's
  times 1, 2^(1/4), 3 - golden, golden: they never meet the same way twice), begun and ended on a chord tone, steps
  before leaps, no note that rubs against either conductor's sounding notes (in cents of the tuning, not in keys), a
  note moved to the nearest fitting one when the chord moves under it, renewed one note at a time (Change), as loud as
  the chord's voices together times Level. Noctuary's near layer took them as its lines (b96b23a); the near layer
  itself (512 sample events) stays Noctuary's. In Zodiacal they are the near tones.

**Measured now** (p73s2, the rows the conductors answer): harmony stands 10.1 s (Rich 3 - 6), moves 0.5 a minute (7 -
15), thirds 0.28 of the pairs (0.30 - 0.42), fifths 0.39 (0.18 - 0.28), coh_mid 0.05 (0.12 - 0.28).

**Session one: the conductor**
1. ClusterBrain.h as Noctuary's c2ca493 (a three-way merge kept Follow Light and the countdown), Zodiacal's own
   additions unchanged.
2. `brain_root_every` "Root Every" (Chords box, 20 - 1200 s, default 240 = as before).
3. Brain 2: `brain2_on`, `brain2_interval` (-24 .. 24 st, -12), `brain2_notes` (1 .. 6, 2), `brain2_rate` (2 - 300 s,
   60); Free mode, the first one's knobs with its holds twice, its register the first one's moved by the interval but
   kept inside 48 .. 108 (the ground holds the octave from C2), its root the first one's plus the interval, its own dice
   from the seed (not from the grains' stream: switching it on moves nothing else). Its voices (source 4) always on the
   far plane; each conductor hears the other. A "Brain 2" box on the Conductor page. Off in an older state.
4. `Engine::auditConductor` (as Noctuary's: the conductors on their own clock, nothing rendered) and the selftests
   `testConductorsListen` (the second on the fifth, three hours: under 3 % of the time rubbing across them) and
   `testConductorOwnVoices` (Free at Consonance 0.95: under 2 % with a minor second inside one; a semitone step lets
   the old voice go within 3 s).
5. The bank: Root Every 40 - 120 s (Noctuary's Sleep Concert after Rich: 40 - 80), Brain 2 in about two fifths of the
   tonal presets (not a field palette, Dust or noise from 0.45), Thirds 0.4 - 0.7 (fifths 0.39 against Rich's 0.23).
6. Audit, selftest, pluginval, `work/renders/hoerprobe10`. Commit. **Stop.**

**Session one done 20.11.2026** (the set `work/audit/p75` against 7.3's `work/audit/p73s2`):
- **ClusterBrain.h** by a three-way merge (base Noctuary 73cd905, ours Zodiacal's, theirs Noctuary c2ca493): no
  conflict, Follow Light and the countdown kept. The header's "d263f54" was wrong: the copy was 73cd905 (eight lines
  apart).
- **Root Every** (`brain_root_every`, Chords box) into `BrainParams::m_rootEvery`; **Brain 2** (`brain2_on`,
  `brain2_interval`, `brain2_notes`, `brain2_rate`, its own box on the Conductor page) as Empyrean's: Free, the first
  one's holds twice, its register the first one's moved by the interval inside 48 .. 108 (`Brain2Lowest`, C3: the
  ground holds C2's octave and the bed begins at C3), its dice from the seed alone. Its voices are source 4, always on
  the far plane; the ground follows the first conductor and the hand, not them. Each conductor hears the other
  (`listenTo` before each `update`, in the block and in `auditConductor`). `readBrainParams` reads both in one place.
  An older state keeps Brain 2 off and Root Every at 240 s (setState).
- **Selftest** `Conductors`: the second on the fifth, three hours: **0.0 %** of the time rubbing across them (Noctuary
  41 % before listening); three notes at Consonance 0.95: **0.0 %** with a minor second among them; Brain 2's grains
  far (746, the nearest at 0.81).
- **The bank**: Root Every 40 - 120 s in all 10,240, Thirds 0.4 - 0.7 (0.1 - 0.4), Brain 2 in 2,561 presets (two
  fifths of the 6,240 tonal ones): interval -12 / -12 / +7 / +12, one to three notes, events 3 - 6 times the first
  one's (at most 300 s). In the audit set five of 24 play it (Choir Psalm on the fifth, Pulse Harp, Frozen Ritual,
  Deep Pulse Neon, Looping Lattice Reed).
- **Results** (7.3 -> 7.5 s1): the balance as it was (bass -6.1 -> -6.1, sub -22.9 -> -22.2, presence -23.9 -> -23.6,
  over low -21.3 -> -20.6), width and lows as they were, the long four's range 10.05 -> 9.7 LU, outliers 5.55 -> 5.15
  (none over 9); fifths 0.39 -> 0.36 (0.18 - 0.28 not met), thirds 0.28 -> 0.29 (0.30 - 0.42 not met), ticks 222 -> 230
  (Brain 2's voices: Choir Psalm 189 -> 250). **The harmony rows did not move** (stands 10.1 -> 9.9 s, moves 0.5 a
  minute): `moves` counts two-second chroma frames that correlate under 0.8 with the one before, and four or five held
  voices with the bed and the ground under them change the pitch-class picture of two seconds hardly at all when one
  note comes or goes -- Rich's does in a third of them. That is the figures' row (session two), not the conductor's.
- Listening set `work/renders/hoerprobe10` (Brain 2 in 04 Choir Psalm, 07 Pulse Harp, 13 Frozen Ritual and the ten
  minutes of Choir Psalm as 16).

**Session two: the figures, the near tones**
1. Empyrean's figures (eleven knobs, a "Figures" page; `figureFit`, `drawFigureNote`, `composeFigure`, `stepFigures`)
   against both conductors' sounding notes. Played by eight figure voices of their own (own GPU streams: a figure never
   takes a chord voice), on the near plane by Figure Depth, their grains short and tonal (Figure Pure: no noise, the
   harmony held, narrow), their level against the chord's voices together as in Empyrean. Their partials go into the
   chord mask.
2. The bank by archetype: sung single notes over drones and choirs, lines of bells where the sound is struck, seldom
   over a field.
3. Selftest (no figure note rubs against a conductor's, each begins on a chord tone), audit (the harmony rows, the
   intervals, ticks), pluginval, `work/renders/hoerprobe11`. Commit. **Stop.** Then 7.4.

**Session two done 20.11.2026** (the set `work/audit/p75c` against session one's `work/audit/p75`):
- **Eleven knobs** on a page of their own, "Figures" (`figures`, `figure_every`, `figure_notes`, `figure_pace`,
  `figure_change`, `figure_register`; `figure_level`, `figure_attack`, `figure_release`, `figure_depth`,
  `figure_pure`), Empyrean's ranges and defaults. Brain 1's "Loop" is called "Ring" now (two knobs of one name). An
  older state keeps them off (setState).
- **The engine** as Empyrean's 11.11.2026: up to four motifs on loops of unequal length (1, 1.19, 1.38, 1.62 times
  Figure Every), each note fitted in cents of the tuning against both conductors' sounding notes (`figureFit`: no
  semitone, major seventh or tritone to one unless it is one of theirs), arch velocities, now and then a held pace.
  Eight figure voices of their own on own GPU streams (`FigureStream`): a figure never takes a chord voice. Their
  envelope: the attack, a decay to 0.55 over 1.5 s, the release. Their grains short (0.45 of the pace, 0.12 - 0.7 s),
  tonal by Figure Pure, near by Figure Depth (plus or minus 0.04; the clear bus by chance 1 - depth); a struck note's
  first grain asks the corpus for an onset and is twice as long. Their level is the chord's voices together
  (`m_figMatch`, followed over 4 s) times Figure Level times `FigureLift` 2 (+6 dB: at Empyrean's scale they stood
  some 10 dB under the rest -- the chord's grains go through the blur, the ensemble and the hall and the bed carries
  the chord, a figure is dry; work/audit/probe75f added 0.4 LU in the median of nine presets with figures). Their
  partials go into the chord mask; the panic clears them.
- **Selftest** `Figures`: both conductors (the second on the fifth, chords of its own), four figures that change,
  chords every 15 s, an hour: 6,784 figure notes, **none** rubbing against a conductor's, 5,262 on one of their notes;
  as played, 15 notes in 30 s, 1,286 grains on the figure streams, the farthest at 0.14.
- **The bank** (`figure_rule`): figures in 3,152 presets -- none where the conductor is off or the palette is a
  field; lines of two to five notes where the palette is struck (Bowls & Bells, Glass & Ice, Keys & Mallets,
  Plucked: chance 0.7, attack 8 - 50 ms), single sung notes, seldom two, where it sings or holds and in the slow and
  night moods (1,183 presets, attack 1.2 - 4 s, level 0.6 - 0.95: at 0.3 - 0.5 they were not heard,
  work/audit/probe75g), 0.15 over a noisy texture, 0.6 elsewhere; the sparse archetypes (Pulse, Lattice, Burst, Rain,
  Cinder) at a third of the level (Pulse Harp's line stood 4.3 LU over the rest); 916 with the figures a fourth,
  fifth or octave off.
- **Results** (session one -> two): balance, width and lows as they were (bass -6.06 -> -6.09, presence -23.58 ->
  -23.58, its loud tenth -17.65 -> -18.05, presence outliers 3 -> 1 of 24); the long four's range 9.7 -> 9.4 LU; the
  outliers over their 30 s 5.15 -> 5.15 in the median, but **Cloud Bowl 9.9 LU** (the limit 9, Rich's upper quartile
  7.9): three lines of bells at a pace of 2.4 s over a quiet chord; ticks 230 -> 239 (15 of 24 over 216); thirds 0.29
  -> 0.30, fifths 0.36 -> 0.37. **The harmony moved little: 0.5 -> 0.7 moves a minute** (Rich 7 - 15), stands
  9.9 -> 9.8 s. 78 % of the figure notes stand on a conductor's note, the rest on a fitted neighbour, and a near note
  over the held chord, the bed and the ground does not turn a two-second chroma frame's correlation under 0.8. That
  row asks for chords that change, not for notes over them; it stays open for the user's ear.
- hoerprobe11: **"Passt"** (20.11.2026). Phase 7.5 is closed; next 7.4.
- Listening set `work/renders/hoerprobe11`: figures in 01 Cloud Bowl, 02 Mosaic Chime, 04 Choir Psalm, 05 Scan
  Bow, 06 Haze Drone and 07 Pulse Harp; the ten minutes of Cloud Bowl as 16.

### 5.4 Phase 7.4 -- the bank as played (one session and a night)

1. `make_presets.py` with everything 7.1-7.3 added (planes, chord mask, form rows, the lower brightness, the tonal
   palettes). All 10,240 presets may change, the first 256 included (the user, 18.11.2026: "Natürlich dürfen sich
   in 7.4 alle Presets ändern!") -- say in PLAN.md that they did.
2. **ASK** before the measure: it holds the GPU about 14 hours (work/bank10k/run.py, resumable, pauses on
   GPU_PAUSE.txt). Move the old `bank*.json` aside first. Then `make_presets.py --levels`, `make_map.py`,
   `make_journeys.py`, rebuild.
3. The audit on the set **and** on 64 presets drawn with a fixed seed from the whole bank, as played with the new
   gains; the spread of the loudest 3 s after levelling within +-1.5 LU.
4. Version 0.7.0, README, PLAN.md (Phase 7 summary, the Open list), tests, commit. A last listening set from the
   moods (twenty presets the user has not heard).

**Under way (21.11.2026).** The go: "Bitte einmal Zodiacal vermessen, aber möglichst schnell" (with the question why
Empyrean measures faster).
- Faster (a190d3e): `zodi_render --measure-bank --jobs N` runs N engines in one process. Engines in processes of
  their own took the card by turns (WDDM): four of them rendered no more than one did, some 10 audio-seconds a
  second; in one process 19-21 (then the CPU is full). run.py drives chunks of 256 with 12 engines (jobs.txt);
  4.8 hours for the bank instead of 14. Empyrean was faster for two more reasons that stay: it renders 45 s a preset
  with its warm-up inside them (Zodiacal 20 + 45: its slow form brings the loudest moments late), and its engine is
  lighter (Zodiacal pays Noctuary's chain and a round trip to the card every 128 samples, whose block sets the
  search's cap and so the sound). The engines in one process measure bit-identical to one alone (12 presets).
- **The measure found bursts**: 111 presets over -8 LUFS loudest 3 s, Looping Ebb Pool +3.0 (13.11.2026: -22.5),
  peaks up to +19.6 dBFS without the ceiling. Not the mix: the grains came off the card that loud (the near voices'
  clear bus 3.6). A grain takes its first unit's lift (up to +24 dB for a quiet unit, levelUnits) and reads on for a
  second or more -- born in the hush before a bell's stroke, it carried the hush's lift into the stroke.
  **Fix** (Grains.cu `bear`, `SpanLiftSlack`): the loudest unit a grain reads may take no more than 6 dB over its own
  lift. Looping Ebb Pool +3.0 -> -14.9, Loom Bell -0.2 -> -21.5, Deep Sediment Chime -0.1 -> -14.0; of 36 presets
  drawn (seed 75) 35 are no longer bit-identical, 8 move more than 0.5 dB, 4 more than 1 (Deep Ebb Pool -6.2, a burst
  too). So the night's bank (work/bank10k/old/2026-11-21-ohne-Deckel) is set aside and the bank measured again.

**Done (21.11.2026, 0.7.0; docs/PLAN.md "Phase 7.4").** The bank measured again with the fix (resumed once, 3.0 h for
the last 5,864): loudest 3 s median -18.2, 35 over -8 (111 before), none over -4.8. Levels, map (15 routes) and 86
journeys written from it. The Master made a volume (the instrument hears its loudness before the Master as set; at
0 dB nothing changes). The spread after levelling, 64 presets (seed 74), as played: median -0.1 LU, 61 of 64 within
+-1.5 -- three event presets outside (+1.8, +2.2, -2.5) whose loudest moment moves with any small change. Not met for
those three, and not to be met by one performance: with other dice a preset's loudest 3 s swing by several dB (Lattice
Ledger -16.1 .. -20.5, Wide Burst Plasma -15.0 .. -26.9). Levelling by several performances is left to the user.

### 5.6 Motion -- the cast (27.11.2026, Noctuary's docs/PLAN_MOTION.md)

Rene, 27.11.2026: the note choice good, but **"sehr, sehr statisch"** -- why not more than one preset at a time, at
least one for each conductor? Phase A (M1, M8, M2, M3): **the cast**. Up to three guest presets lend their sound to some
of the conductors' notes (Core/include/granular/Cast.h). A guest brings its clips -- its own draw of its palette, at
most 24 clips, loaded behind home's palette and near colour, chosen only by its own notes' grains (GrainRequest's unit
range; a guest's notes find their clips by the guest's hash in either generation of a corpus fade) -- and its grain
shape (density, length, window, the selection and fit knobs, brightness, noise, detune, octaves, swarm, width, burst,
pulse, calm: isGuestParam), at home's level plus Guest Level (see the level check below); home keeps the envelope's times, both
conductors and the frame, the planes, the space, every effect, the master, the floor and the modulation. Nothing on the
card is engine-wide per preset but the corpus, so every preset can be a guest. Every note keeps its sound until it has
rung out; a guest's place is given to another preset only while no voice plays it. Per piece (the first conductor's
pieceCount) two sounds A and B: the opening home and the first guest; every new piece B another guest, A stays one time
in two or changes sides. A conductor's note takes A or B by its conductor (a coin with one conductor), one time in
Registers (cast_split, 0.35) by register (A under the middle of the conductors' range, B over it, a coin within two
semitones); keys, near events, figures, the ground and the bed stay home's. The pool: a journey's other steps, the
nearest first; else the preset's 3rd, 8th and 16th neighbour on the map; a user preset none (plugin); the render tool's
--cast auto|off|"Name;Name;Name" (off by default there), --cast-only for the level check, and --trace shows each voice's
sound. Knobs at the end of the list, group Cast: cast_on, cast_pieces, cast_split, cast_level. With no guests, or Cast
off, the instrument renders the same samples (its dice are its own; the selftest checks it).

Phase B (M4 engine side, M6, M7's knob): **Form** (piece_form, 0.5, Conductor) goes to both conductors as
BrainParams::m_form, and a conductor's note that starts at a piece's edge (pieceArc 0) is up to Form x 30 % darker and
Form x 0.2 farther, at its height as the preset; **Vary** (note_vary, 0.3, Cast): every conductor's note draws from dice
of its own its brightness (+-15 % x Vary), detune (+-25 %), attack (x0.75 .. x1.5), plane (+-0.08) and a slow swell of
its level (up to 2 dB x Vary, 20 .. 60 s, taken by the grains born, so nothing steps); **Answer** (brain2_answer, 0.5)
goes to the second conductor's m_answer; **Pace** (brain_pace, 0.5 .. 4, 1) to both conductors' m_pace (how often
anything begins; 1 as before). A note keeps what it started with. At 0 nothing is drawn. The defaults change
the sound: the music audit's golden recorded again (with the family conductor's Form, Answer and fewer standing pieces).

M10 (journeys keep their key): of the 86 journeys' 1,104 steps (the cycle's last to first counted), 256 moved the
key a semitone or a tritone -- in 79 of the 86 journeys. As Noctuary's journeyKey: a step after the first keeps the key
when its own lies a semitone away, takes the fifth when a tritone; otherwise its own (Journey.h, the plugin's glide).

The level check (27.11.2026, Cloud Bowl, every conductor's note forced on one guest, 20 s warm-up, 60 s, ceiling
off, Form/Vary/Answer 0): home alone -24.0 LUFS integrated; the three guests with the two presets' Master apart
(+1.2, +1.3, +3.3 dB) -20.7, -21.9, -20.9 -- 2.1 .. 3.3 LU over home. The bank's Master levels a whole preset, not its
grains (the corpus levels them per unit), so a guest's notes now play at home's level (castGuests: 0 dB).

After the reviews of the same evening (Noctuary's PLAN_MOTION.md M16): the cast's knobs and Spread are the listener's
(`keptByPresets` in Presets.h -- no preset change, journey step or map move sets them back); a state saved before
today loads them at their defaults (for now: nothing of this is released; before a release, neutral); a place does not take a guest another place
holds; `--cast-only` is clamped; a reloaded journey state keeps its pool (ROOT is not compared); the render tool
prints "guests trimmed". Open: every change of a place reloads the whole corpus; a large home palette trims guests.

### 5.7 Motion -- a floor of more than one tone (27.11.2026, PLAN_MOTION.md M15)

Measured against 68 reference pieces one low tone owned too much of the family's sound (Noctuary 66 % of the power,
references 14 %); Zodiacal stood nearest them (22 .. 26 %, its ground is grains), so the change here is the smallest of
the three. `floor_spread` ("Spread", Floor page, 0 .. 1, default 0.6; 0 = as before, to the bit): the ground's
fundamental shares its power with a sine on its fifth and one on its octave, both between 100 and 215 Hz
(`Engine::stepSpread`): fifth Spread x 0.30 x w5, octave Spread x 0.20 x (0.3 + 0.7 x pieceArc) x w8, w5 and w8 slow
wanders (sines of 97 and 61 s, 131 and 79 s, no dice). Smaller shares than Noctuary's 0.45 and 0.30 because FloorMatch
here reads the bass band alone: what leaves the band it adds again (about a decibel at these shares). The sines are
sized from the ground's leveller (the fundamental's own RMS), stand in the sub's quadrature, and are mixed into the
ground voice before FloorMatch. The fifth only where the tuning's lies within 20 cents of 3:2 and the frame holds it or
has no tone a semitone beside it; the octave only under 215 Hz and where no tone of the frame stands a semitone beside
the ground. A tone never slides: when the ground moves it fades (three seconds), takes its new pitch and comes back.

### 5.8 Motion -- the corpus's parts kept, and a Cast page (27.11.2026, evening)

Every change of a place in the cast had read home's palette and every guest again from disk -- up to four whole loads
in a row after a journey's step, as the places came free one after the other. The loader now keeps the corpus's parts
by their keys (home's palette with its near colour, each guest; `Engine::m_parts`) and reads only what this load names
and no earlier one read; a part's key names what is in it, so two presets with the same palette, clips and draw share
one. Only the parts the load names are kept -- the host holds one corpus's audio at most, and none once no guest is
asked for (Cast off: as before). `corpusClipsRead()` counts what was read; the selftest's cast part checks that a new
guest reads its own 4 clips and not home's 6 again.

The Cast page: a big page beside the map -- the Cast knobs (they left the Harmony page) over a picture of who plays
what: home and its three guests by name, this piece's sounds A and B, the piece's progress with its form as it
unfolds, and the conductors' notes that sound, each in the row of the sound it plays (`Engine::castPicture`).

### 5.9 No steps at a block's edge (27.11.2026, late evening; the user: "auch in Noctuary und Zodiacal")

A third of the large jumps in Zodiacal's output fell on one position of the 128-sample GPU block, and as many every
100 ms. Found by switching stages off one at a time (two minutes of Choir Psalm each): the Spread sines' amplitude set
once a block (5.7's code; now ramped across it), the resonators' make-up gain set once a block (ramped; and a
resonance still ringing when its voice takes a new note fades out over a block before it is tuned afresh, it was
emptied at once), and the tonal balance's equaliser jumping to its new trims every 100 ms (it glides over the next 100
ms in steps of 32 samples, as in Noctuary and Empyrean). After: no pile-up at any position; in seven minutes of a
dense near Sequence the click finder finds 3 (7 before), single grains 3 .. 5 dB over the highs for 2 ms -- the
material. The tamer here ramped already.

### 5.10 The body and the cast's timing (27.11.2026, late)

The family conductor draws a voice into 100 .. 200 Hz and one into 200 .. 400 Hz where nothing sounds there yet (Noctuary
and Empyrean had a hole of 10 to 15 dB there against Robert Rich's; Zodiacal stood near his and was left as it was
otherwise). The cast's B changes where a piece begins, A -- when it changes sides -- 30 to 70 % through the piece
(CastDirector::step takes the piece's phase): the two sounds never change together.

### 5.11 Four voices, not two (28.11.2026; Rene: "deutlich duenner ... teils nur zwei Noten gleichzeitig")

The family conductor tops up: under min(Density, 4) sounding voices the next note comes within four seconds, one at a
time, not at the event rate. Density had been a ceiling only (what sounds settles at Hold over Event Rate, 2.8 voices in
the median). Noctuary's docs/PLAN_MOTION.md M19.

### 5.12 A subsonic filter, and the sub as it is heard (29.11.2026; Rene: "extrem viel echten Tiefbass 0-30 Hz")

Zodiacal had only its 5 Hz DC blocker: the corpus's field recordings and drones left -33 .. -36 dB of the whole
under 22 Hz (real masters -38 .. -55). Now a fourth-order Butterworth at 25 Hz before the ceiling (Haze Drone and
Choir Psalm: -56 dB under 16 Hz, the sub at 35 .. 56 Hz as it was); the tonal balance and the floor measure the sub
from 22.1 Hz, as their references do (Noctuary's docs/PLAN_MOTION.md M20); the phrase shape Saw Up falls back over
7 % of its cycle instead of 0.5 %.

### 5.13 Rich's pace and fewer mids (29.11.2026, after Noctuary's PLAN_MOTION.md M22 .. M26)

Holds had been a median 33 .. 89 s, a Chords exchange every 17 s. Now Hold 6 .. 10 s, Rate 8 / Notes s, Bass Hold 3.75,
Layers off, the second conductor 30 / its Notes (Tools/presets/rich_pace.py, run by make_presets.py; the defaults the
same); every note holds at least its attack and 4 s more. After the tonal balance a bell takes 3 dB at 775 Hz, times
Balance (by ear the mids had carried 47 .. 50 % of the loudness against Rich's 44 %: the milder of Noctuary's two).

### 5.14 The near events in most of the bank (29.11.2026; Rene: "schalte die Nah-Ebene bei Zodiacal ein bei der Mehrzahl der Presets, wo sie passt")

The near events of item 14 below (Noctuary's Near.h on the figure voices, a colour of their own) had been off in every
preset. Tools/presets/near_layer.py gives them to 7322 of the 10,240 (72 %), from each preset's name, group and values
alone: only where the conductor plays; a tonal preset in 85 of 100, a field palette's or a noisy texture's in 55,
Dust's in 25; a colour of the palette's kind (bowls and bells over Bowls & Bells and Water, a voice over Choir & Chant,
a bow over Strings, a flute over Breath, Night Country and the drones, piano and mallets over Keys, a guitar over
Plucked, the radio over Tape & Radio, the cities and the machines, now and then the palette's own grains); a Phrase
where the colour sings or holds, a Sequence mostly where it is struck, never over Pulse, Lattice, Burst, Rain or
Cinder, seldom in Slow and Night; the values round hoerprobe2611's hand settings (a Phrase every 40 - 100 s, 10 - 18 s
long; a Sequence every 50 - 120 s, 18 - 32 s, five to eleven steps of 0.35 - 0.65 s). 6370 Phrases, 952 Sequences;
Flute 1466, Bowl 1361, Bell 1000, Radio 783, Voice 736, Palette 669, Bowed 467, Mallet 327, Guitar 272, Piano 241.
Applied to the bank as checked in (its levels and its pace stay); make_presets.py runs the same rule. Not measured
again: the levels, the map's descriptors and the journeys are the bank's without them (ASK before a re-measure).
With them the family conductor's Hold Brain had let the background go (holds of 6 .. 10 s run out under a phrase:
24,315 s of silence in the audit where its golden had 2,176) and M27's relaxation had waived the rests (the selftest's
"a pitch let go rests" red): Noctuary's M28 fixes both -- 634 s, the selftest green, the harmony 14.7 moves a minute.
The audit's golden is measured again with them (29.11.2026, afternoon), after Noctuary's M29: the top-up never
slower than the conductor's own clock, and its notes under the Onset Guard.

### 5.15 The mode's tones, and the rest of thirty seconds again (29.11.2026, night; Noctuary's PLAN_MOTION.md M30, M31)

Checked against Robert Rich's arhythmic recordings (rich_measure, four check renders of 420 s): the harmony moved 3.1 ..
8.8 times a minute (his 7.5 .. 15). Over 200 Hz the family conductor's frame now lets the mode's tones come and go
beside the chord in force (the chord's own still first; Rene: "Ja, bitte beides umsetzen"), and a pitch let go rests
thirty seconds again at any pace (4 x the rate had made it eight at a decision every two seconds; 52 % of the golden
sample's onsets were restrikes). After: 7.9 .. 11.4 moves a minute, 6 .. 7 notes sounding (his 5 .. 8), rubs 0.17 ..
0.27 (his 0.15 .. 0.25), restrikes none. Hold Brain holds at most 20 s (M30; the bank's phrases last 10 .. 18 s).

### 5.16 Harmonic and in tune, checked over the bank (30.11.2026, night; Noctuary's PLAN_MOTION M32)

The family conductor keeps the frame a veto at every relaxation, sounds no interval more than 40 cents off an
equal-tempered one and lets a chord it cannot fill still move. Zodiacal's audit of 512 presets changed little (it had no
wolves; presets with nine pitch classes a minute 8 -> 6, all in Free mode). As it sounds -- the spectrum's standing
tones, not the notes -- two of four check renders had stood over the references' 90th percentile of pairs off an
equal-tempered interval (Scan Chant 0.26, Reverse Bell 0.22: Otonality 1-11's eleventh harmonic, 71.4 Hz over G sharp);
after, with the frame's scale leaving such degrees out: 0.16 and 0.14 (cast on, five minutes). Of eight presets its
journeys play (drawn at random) six keep every rule as heard; Night Mist Keys and Night Reverse Firefly rub a little
over the references (0.11, 0.12 of the tone pairs, the 90th percentile 0.10) -- from the grains, not the notes, which
rub in none. Bass 5 .. 9 %, presence 13 .. 19 %, mids 33 .. 45 % of what is heard: within the references.

### 5.17 Sections (30.11.2026, morning; Noctuary's PLAN_MOTION M34)

A piece goes through sections of 75 .. 210 s, and at each CastDirector::step gives sound B another guest (its new
argument `sections`, the conductor's sectionCount()): the check renders cast 3 .. 4 times in ten minutes instead of once
or twice. The conductors play as before.

### 5.18 The conductors' notes lower (30.11.2026, midday; Noctuary's PLAN_MOTION M35)

The family conductor: half the rest under C5, a wide register opens upward only after 20 silent seconds, three voices
to an octave from middle C, the tenor wanted until two voices, over C5 half as welcome an octave. Zodiacal's
conductors (512 presets): middle note G4 -> E4, over C6 9 -> 2 %, onsets unchanged (16.4 a minute).

### 5.19 A piece on one chord at most three to six minutes (30.11.2026, afternoon; Noctuary's PLAN_MOTION M36)

Still and field pieces (one in ten, one in five) had been drawn as long as the others, up to twenty-two minutes on one
chord; now 180 .. 360 s at the most, from the sections' dice.

### 5.20 The cloud as strands (30.11. .. 01.12.2026; Rene: "Dort hoert man immer noch die einzelnen Grains sehr deutlich" -- then, of shorter grains: "Kriegen wir das irgendwie weg?")

Single grains stood out; shorter and more of them (hoerprobe wolke3011 B, C: a quarter and an eighth as long, each
grain started on its voice's running phase, Grains.cu alignStart) stood less out but added a noise band -- a sum of
grains from random places is noise as wide as one over their length. Each chord voice now plays as six strands
(Engine.cpp DefaultStrands, scheduleVoice): a strand reads one place of the library on without a seam -- grains of
80 ms every 40 ms, each starting within a period of where its last one goes on, where the waveform fits it best
(WSOLA, Grains.cu wsolaStart: normalised cross-correlation over the overlap) --, a few cents of its own (0.6 of
Detune, 3 at least), its own place, far share and octave; it fades in and out as a sine over 3 .. 12 s (ten grain
lengths, shorter at low Coherence), staggered so the six powers add to a constant, and then chooses a new place. The
cloud comes from the strands, as Empyrean's from its partials. The selftest's strand stands as still as the tone
itself (flutter 0.058 against the tone's 0.058, 0.18 read at one place).

Six check presets (60 s, A as before, C an eighth as long, D strands), noise in the mids / highs: Cloud Bowl 0.24 /
0.30, 0.17 / 0.31, 0.10 / 0.14; Scan Bow highs 0.38, 0.45, 0.30; Slow Cloud Keys highs 0.37, -, 0.20; Mosaic Chime
highs 0.34, 0.49, 0.22; presence peaks a minute down by a third. Choir Psalm about as A (its noise is the breath in
the recordings); Rain River stays rain, continuous instead of 16 events a minute. The slow fluctuation stays in
Rich's range (0.25 .. 0.33). Rene: D, for every preset, Rain River too.

- Level: as strands the presets sounded 2.4 .. 4.3 dB under the grains (they read on into a recording's decays where
  grains chose its stronger places); StrandLiftDb 2.6 brings them within -1.5 .. +1.3 dB of before (median -0.9).
  The bank's levels were measured with the grains and are not measured again.
- The bed, the ground, the figures and the near events keep their grains; the figures' (and the near events') start
  on their voice's phase (ZODIACAL_ALIGN=0 turns it off), the ground's and the bed's not -- few long grains with no
  noise to lose: the ground's fifth harmonic fell 2 dB against its fundamental (testGroundHarmonics, which now reads
  both sides' power), a bed on its voice's note cancelled it as often as it added. The bed draws its own dice
  (m_bedRng): with a voice of a few strands, each keeping its draw for seconds, the bed on or off gave the voice
  other strands.
- Density sets how many strands (01.12.2026; Rene: "Ja, bitte mach das mit Density und Reverse"): six at 40 a second
  (its default), 0.9 more for each doubling, 3 .. 12 (the bank's 5th .. 95th percentile 5.5 .. 3930 a second; the
  check presets 4 .. 7); the level takes the count unrounded, and a strand over the count lives its life out.
  Reverse is the share of strands read backwards, as seamless as forwards (a grain matched hop frames over its first
  frame; the selftest's flutter 0.059 against the tone's 0.058); their scan goes down the clip. Check renders: within
  -1.4 .. +0.5 dB of six strands; Reverse Pad backwards as loud as forwards, its high noise 0.29 against 0.24.
- On the chord voices Pulse, Burst, Length Jitter and the window (Shape, Flat) no longer act; Length and Coherence
  set a strand's life, Spray at most 50 ms. ZODIACAL_STRANDS=0 plays the grains as before (for comparing), another
  number that many strands whatever Density says (at most 12).

### 5.21 Sounds of space and eight groups of them (02.12.2026; Rene: "Mach das bitte auch noch fuer die anderen beiden Ambient-Synths" -- "Abwechslung ist Trumpf")

After Empyrean's space presets (its Phase 38: a pulsar, meteors' echoes, the primordial sound, ring particles), the same
for Zodiacal -- with four sounds of its own, not Empyrean's (Sky.h, on the CPU, into the near and far planes before the
effects, on their own dice): what spacecraft and telescopes heard and NASA made audible.

- **Saturn Radio** (Cassini's kilometric radiation): arcs of tone, each from a note of the chord round C6 (Band),
  bending a twentieth to a quarter of an octave and half of them back (the inverted V), Rate a second, in storms.
- **Perseus** (the cluster's pressure waves): three dark voices on the root (C2's octave), its octave and twelfth,
  bending slowly (up to a semitone), swelling and opening as a pressure wave passes (Swell seconds); mostly far.
- **Starlight** (Kepler's light curves): a note of the chord high up with its fifth and octave, flickering with its
  granulation; every Transit seconds the light dips (Depth, a limb-darkened U over an eighth of the period) and the
  star takes a note of the chord as it is then; flares brighten it at once.
- **Plasma** (Voyager 1 beyond the heliopause): a faint narrow band on a note of the chord high up, its width
  breathing; a shock arriving (Shocks a minute) makes it ring out and moves it up to the next note of the chord.

Eight groups of 256 (12,288 presets; the 10,240 before stay byte for byte -- `make_presets.py --space` writes only
theirs into the bank as it stands): Saturn Radio, Perseus Deep, Starlight, Interstellar Plasma, Ice Moons, Solar Wind,
Starships, Cosmic Dawn, each with one or two of the four over its palettes. Journeys: two per group, two whole nights
(Far Worlds, Radio Sky) and three voyages through the groups (Out of the Solar System, The Long Flight, Before the Stars:
two presets a group, each the nearest of another archetype). Selftest "Sky".

Levelled in the presets, not by the test alone: at the first levels the four went under the grains -- Saturn 33 dB,
the star 27, the groan 17 under the whole, measured in presets of their groups with the sound on and off, and the new
groups sounded like the old ones. Measured alone (conductor, ground, floor, sub and drops off; the preset's rooms
kept) against the whole in twelve presets: now 6 .. 18 dB under, the median about 10 (Sky.cpp). testSky holds each
at its knob's 1 within -38 .. -20 dBFS. The 2048 presets measured as played (work/bank10k/run38.py, 6 engines, 2.2 h):
median -17.6 LUFS before their gain (the bank -18.2), none under -30; then the map, routes and journeys again.

Names: 48 presets were called "Deep Deep Chime" and the like (the adjective "Deep" before a noun that has it already).
Rene: "Ja, bitte umbenennen" -- they are "Deepest Chime" now, 40 old and 8 new. Only the shown name changed:
`make_presets.py` `shown()` renames as it writes, and the dice that read a preset's name while it is made
(`near_layer.py` `dice_name()`, the modulation text) still read the old one, so every value stays as it was.

## 6. Not to do

- Do not answer "bass-poor" by raising the sub, or "bright" by the tamer alone: both were tried (Phases 3, 6) and
  both measured fine.
- Do not call a phase done on the long-term band shares; use the audit's time-resolved rows and its worst presets.
- Do not level listening files one by one and then judge the bank by them; the bank's own gains are part of the
  sound (7.4).
- Do not tune a single preset by hand to pass; the bank is drawn, fix the draw.
- Do not copy more of Noctuary's chain in: the chain is complete, the sources are the problem.
- Do not take another reference than Rich's arhythmic recordings without asking.

## 7. The user's answers (18.11.2026)

1. How much bass: **Rich's median** ("Für den Bass würde ich Richs Median ansetzen"); after the ear test showed
   the median to be where 0.6.0 already stands: **D, his upper quartile** ("D", 18.11.2026).
2. The anchors: the five proposed in 5.0 ("die Vorschläge sollten passen").
3. The first 256 presets: **all presets may change** in 7.4.

4. hoerprobe6 (Phase 7.1): **"Passt, weiter mit 7.2"** (19.11.2026) -- the bass and the top as they are.
5. hoerprobe7 (Phase 7.2, session one): **"Ja, weiter mit Sitzung zwei"** (19.11.2026) -- the pitches stand.
6. The conductor (after 7.2): Noctuary's and Empyrean's second conductor and figures belong here too, but their
   conductors are being built still -- **"erst mal 7.3"** (19.11.2026). A conductor phase follows when they settle:
   bring ClusterBrain up to theirs (hearing itself and the other, the veto, Root Every), Empyrean's figures as the near
   tones, Brain 2 on the far plane, the bank towards thirds.
7. hoerprobe8 (Phase 7.3, session one): **"Passt, Sitzung zwei"** (19.11.2026) -- the lows and the planes stand.
8. hoerprobe9 (Phase 7.3, session two): **"Passt"** (19.11.2026) -- the slow form stands; 7.3 is closed.

9. The conductors (19.11.2026): **"Die sollten wir auch unbedingt so hier übernehmen!"** -- Phase 7.5 (5.5), before
   7.4; 7.4's measure: **"Später"**.
10. hoerprobe10 (Phase 7.5, session one): **"Passt, Sitzung zwei"** (20.11.2026) -- the conductors stand.
11. hoerprobe11 (Phase 7.5, session two): **"Passt"** (20.11.2026) -- the figures stand, Cloud Bowl's bells with
    them; 7.5 is closed.
12. 7.4's measure (21.11.2026): **"Bitte einmal Zodiacal vermessen, aber möglichst schnell."**
13. On all three ambient synths (25.11.2026): the near melodies in Eno's manner **"klingen furchtbar ... Das sollten wir
    weglassen, wenn wir es nicht substantiell verbessern koennen"**; the chord progressions do not fit (with notes on
    ambient, dark-ambient and just harmony, and the rule of thumb for the bass: the root alone under 100 Hz, root and
    fifth or octave to 200 Hz, thirds, sevenths and ninths above); many presets too noisy up high, low notes too bright,
    the whole too bright. Done the same night: the figures out of the bank (3152 presets; nothing else moved), the
    family conductor's harmonic frame (brain_frame, on by default), low voices ask for darker units (0.07 an octave
    under C4, as 0.08 an octave over it), the tamer's aims a dB under Rich's calm medians (presence -24.6, air -40.9;
    they were 2 dB over). Twelve presets of the audit set: presence -23.8 -> -25.0 dB, air -46.6 -> -46.9; the bank's
    levels are measured again.
14. 26.11.2026: **"Die Nah-Phrasen durften gerne drin bleiben, nur die "Eno"-Like Figures sollten raus"** (Noctuary's
    near Phrases and Sequences, dropped there with the figures, are back), and to whether the other two should have
    them: **"Ja, fang damit an"** -- a prototype in Zodiacal first. Noctuary's Near.h on the figure voices (a copy,
    Core/include/granular/Near.h; near_kind Off/Phrase/Sequence, off by default and in the bank), each note able to
    slide (a Phrase's glides and its meri as cents on the grains) and to move between the planes (Approach: from the
    horizon and back into it), with the figures' sound knobs; and a colour of its own (near_colour: Flute, Voice,
    Bowed, Bowl, Bell, Mallet, Piano, Guitar, Radio -- eight clips of those categories loaded after the palette's, and
    only the near events choose from them: GrainRequest's unit range). hoerprobe2611 (six presets of hoerprobe2511,
    the settings by hand) waits for his ear; only then the bank, and Empyrean.
15. 26.11.2026, while listening to Noctuary: the conductor sounded thin, the chord changes were hardly heard, and there
    were clicks now and then. The family conductor: the second conductor looks an octave over its register when the
    bass rule leaves it nothing (c62c6c5); the frame likes two moving tones and a chord on another degree, stands three
    to five units, and lets the left tones go a sixth of the rate apart. The clicks were the Ensemble's Microshift (the
    down-tuned shifter's hand-over jumped 400 ms), the same code here: fixed.
16. 27.11.2026, in Noctuary's Dream Depth journey: **"sehr viele Sekunden ... keinesfalls Harmonie"**. The family
    conductor voices the frame's chord open: no close second under C6 against either conductor's notes (the ninth as a
    ninth, the major seventh as a seventh), and the Seconds knob seeks only the spread second under the frame. In
    Noctuary the journeys keep their key and a crossfade's arriving conductors hear the leaving notes (Noctuary only:
    its journeys and its crossfade).
17. 27.11.2026, Rene's paper "Harmonik im (Dark) Ambient" (literature and 56 measured albums): **"Ja, setze sie bitte
    alle 4 um"** -- the family conductor plays pieces of the albums' lengths (the root moves only where one ends; still,
    field, pendulum or loop), voices the chord's third first (the Thirds knob picks the kinds), keeps the bass on the
    root or the fifth, weighs Mixolydian most and Lydian least, and lets a dark piece carry the spread minor ninth.
18. 24.12.2026: **"Bitte die Zodiacal-Korrekturen noch durchführen"** -- two corrections of 27.11.2026 Noctuary had and
    Zodiacal had missed. *The near layer*: no close second under C6 against a held note or one still over -12 dB (Near.h, now
    one of the shared files): 365 of 2,427 near notes before, none of 2,349 after (41 presets, half an hour each, the
    figures off); what stays, 9.7 %, are the chord's own spread tritones and sevenths. *The floor*: Noctuary scales its floor
    voices' readings to their whole power; the ground here keeps harmonics up to 500 Hz that are not bass, so the
    readings are divided by what the meters read of the tone itself (FloorMatch::setTones(): 0.50 at 65 Hz, 0.57 at 92, 0.37
    at 123). The audit set (24 presets, five minutes, work/audit/n_before and n_final): the bass band's median -5.2 -> -5.7
    dB (its row passes again), its swing within a piece (p90 - p10) 6.9 -> 5.0 dB in the median and 6.4 -> 5.8 in the mean, the
    loudest three seconds -13.2 -> -15.0 LUFS (the bank is levelled to -16.8 by them), as a whole 1 dB quieter. Aims now
    -7.2 and -22.5, by the measurement.

Still open, each asked where it comes up: C's width (not answered with D, nor with hoerprobe6: the width rows stay at
his median for 7.3); the bank measure's go was given (answer 12); hoerprobe12 (7.4, the bank at its own levels); one
performance or several per level (ASK).
