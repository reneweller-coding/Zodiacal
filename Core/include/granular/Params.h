/**
 * @file Params.h
 * @brief Every parameter of the instrument: its id, key, name, group, range, default and unit, in one table that the
 *        engine, the plugin, the presets and the render tool all read.
 *
 * A value is always the plain value (seconds, grains per second, semitones), never a normalised one; the plugin
 * normalises with min, max and skew as JUCE's NormalisableRange does. Keys are what presets store: a key once
 * published never changes its meaning.
 * @author Rene Weller
 */
#pragma once

#include <cstdint>

namespace granular
{

/** @brief The parameters, in the order of the table (paramDesc). */
enum class ParamIdE : int
{
    // Corpus: which clips are cut into grains
    PALETTE,         ///< the palette: which categories of Noctuary's library form the corpus (PaletteNames)
    PALETTE_CLIPS,   ///< how many clips of the palette are loaded
    PALETTE_SEED,    ///< which clips of the palette are drawn

    // Grains: what one grain is
    DENSITY,         ///< grains per second of one voice
    LENGTH,          ///< seconds a grain lasts
    LENGTH_JITTER,   ///< how much the length varies, 0 .. 1
    SHAPE,           ///< the window's lean: -1 struck (fast rise), 0 even, 1 swelling
    FLAT,            ///< the window's plateau, 0 a Hann bell .. 1 almost square
    REVERSE,         ///< the share of grains played backwards

    // Selection: which grain of the corpus is chosen
    COHERENCE,   ///< 0 every grain chosen anew from the whole corpus (mosaic) .. 1 grains follow on in one clip (scan)
    SCAN,        ///< how fast a coherent voice moves through its clip, times real time (0 frozen, negative backwards)
    SPRAY,       ///< seconds of jitter round the place a coherent grain is read from
    HARMONY,     ///< how much a grain must fit the harmony to be chosen
    CHORD,       ///< 0 a voice's grains fit its own note .. 1 they fit the whole chord sounding
    SHIFT,       ///< semitones a grain may be transposed to fit (0: only grains that fit as they are)
    REGISTER,    ///< 0 grains keep their octave .. 1 they are moved to the voice's octave
    BRIGHT,      ///< the brightness wanted, 0 dark .. 1 bright
    NOISE,       ///< the noisiness wanted, 0 tonal .. 1 noise
    FOCUS,       ///< how much brightness and noisiness count in the choice
    VARIETY,     ///< 0 always the best grain .. 1 almost any grain (the choice's temperature)
    DETUNE,      ///< cents of random detuning per grain
    OCTAVES,     ///< the share of grains an octave above or below

    // Motion: how the grains of a voice move together
    SWARM,          ///< how far the voice's place, brightness and pitch wander, together for all its grains
    SWARM_RATE,     ///< how fast they wander, Hz
    WIDTH,          ///< how wide a voice's grains are spread across the stereo field
    SOURCE_WIDTH,   ///< how much of a clip's own stereo a grain keeps
    BURST,          ///< grains that call grains: births cluster in bursts (a Hawkes process)
    PULSE,          ///< 0 births at random (Poisson) .. 1 at an even pulse

    // Drops: single grains that are heard as events
    DROPS,         ///< drops per minute
    DROP_LENGTH,   ///< seconds a drop lasts
    DROP_LEVEL,    ///< the drops' level against the voices
    DROP_HEIGHT,   ///< semitones above the chord's root the drops sound around

    // Voice: a note's envelope
    ATTACK,     ///< seconds a voice takes to swell in
    RELEASE,    ///< seconds it takes to fade
    VELOCITY,   ///< how much the velocity changes the level

    // Conductor: Noctuary's ClusterBrain plays by itself
    AUTO,         ///< the conductor plays
    AUTO_MODE,    ///< Free or Chords
    AUTO_NOTES,   ///< notes it keeps sounding
    AUTO_RATE,    ///< seconds between its decisions
    AUTO_LOW,     ///< the lowest note it chooses
    AUTO_HIGH,    ///< the highest
    CONSONANCE,   ///< 0 anything goes .. 1 strictly consonant
    WANDER,       ///< how often the root moves

    // Tuning
    SCALE,   ///< the scale (ScaleNames)
    ROOT,    ///< its root

    // Space
    DISTANCE,        ///< how much of every grain stands far (into the hall) rather than near
    HALL_SIZE,       ///< the hall's size
    HALL_DECAY,      ///< seconds to -60 dB
    HALL_DAMP,       ///< the hall's damping of the highs
    HALL_SEND,       ///< how much of the near grains also feed the hall
    ECHO,            ///< the echo's level
    ECHO_TIME,       ///< seconds between echoes
    ECHO_FEEDBACK,   ///< how long the echoes go on
    MASTER,          ///< the output's level, dB

    // Resonance: the grains through resonators on the chord sounding (noise turns tonal and moves with the harmony)
    RESONANCE,   ///< how much of the grains is heard through the resonators
    RING,        ///< how narrow they are, how long they ring

    // Modulators (Modulation.h)
    LFO1_SHAPE,     ///< LFO 1's shape (LfoShapeNames)
    LFO1_RATE,      ///< its rate, Hz
    LFO2_SHAPE,     ///< LFO 2's shape
    LFO2_RATE,      ///< its rate
    LFO3_SHAPE,     ///< LFO 3's shape
    LFO3_RATE,      ///< its rate
    LFO4_SHAPE,     ///< LFO 4's shape
    LFO4_RATE,      ///< its rate
    ENV1_SHAPE,     ///< envelope 1's shape (EnvShapeNames)
    ENV1_RATE,      ///< its speed (1: as the shape is written)
    ENV2_SHAPE,     ///< envelope 2's shape
    ENV2_RATE,      ///< its speed
    MACRO1,         ///< macro 1
    MACRO2,         ///< macro 2
    MACRO3,         ///< macro 3
    MACRO4,         ///< macro 4
    CHAOS_PERIOD,   ///< seconds the attractors and the Kuramoto bank take for a turn
    COUPLING,       ///< how strongly the Kuramoto oscillators pull each other into step
    CHORD_FADE,     ///< seconds the Chord source fades over after a change

    // Floor (12.11.2026): the bass under the music
    FLOOR,           ///< how much of the floor's level FloorMatch sets (0: Ground and Sub at their own levels)
    GROUND,          ///< the ground voice's own level (long grains on the root, in the octave from C2)
    GROUND_LENGTH,   ///< its grains' length
    SUB,             ///< the sub's own level (a sine an octave under the ground)
    SUB_TONE,        ///< the sub's tone: 0 a sine .. 1 a triangle

    // Mix (12.11.2026, after Noctuary's and Empyrean's): the near plane, the far plane, the long loop, the master
    NEAR_MIX,        ///< the near plane's small reverb
    NEAR_DECAY,      ///< its decay
    EARLY,           ///< the early reflections of a room, from the near grains
    FAR_LOWCUT,      ///< under this the far plane stands dry beside the hall (20 Hz: all of it goes into the hall)
    DIFFUSE,         ///< the far plane's diffusion before the hall
    UNMASK,          ///< the hall stepping aside for the near plane, band by band
    LOOP_MIX,        ///< the long loop's level (0 off)
    LOOP_TIME,       ///< its length
    LOOP_FEEDBACK,   ///< how long it goes round
    LOOP_TONE,       ///< its tone (a low pass in the loop)
    LOOP_TO_FAR,     ///< how much of it goes on into the far plane
    BASS_MONO,       ///< under this the master is mono
    STEREO_WIDTH,    ///< the side's level
    IMAGE,           ///< the width per band toward Robert Rich's masters (Image.h)
    BALANCE,         ///< the tonal balance toward them (Balance.h)
    CALM,            ///< how much the grains shun the attacks in the recordings (strikes, clicks, plucks)

    // The rest of Noctuary's mix (13.11.2026): the near plane's blur, ensemble, second delay and Haas band; the hall's
    // mode, pre-delay and tail; the far plane's width, rotation, envelopment, mid low cut and comodulation; the
    // convolution room on Noctuary's impulses; the feedback loop through everything; the patina and the floor's ceiling
    BLUR,             ///< the near plane through the Nebula: the grains' attacks wiped into texture
    BLUR_SMEAR,       ///< how long the blur holds a spectrum (1: frozen)
    ENS_MIX,          ///< the ensemble (a chorus of three) on the near plane
    ENS_DEPTH,        ///< its depth
    ENS_RATE,         ///< its rate
    ECHO_TIME_R,      ///< the first delay's right side, seconds (Echo Time is its left)
    ECHO_CROSS,       ///< how much of each side's echoes cross to the other
    ECHO_DAMP,        ///< how much darker each echo comes back
    ECHO_TO_FAR,      ///< how much of the echoes recede into the far plane
    ECHO_DUCK,        ///< the echoes step aside while the near plane plays
    ECHO2,            ///< the second delay, in series after the first
    ECHO2_TIME,       ///< its left side
    ECHO2_TIME_R,     ///< its right side
    ECHO2_FEEDBACK,   ///< how long its echoes go on
    ECHO2_DAMP,       ///< how much darker each comes back
    ECHO2_TO_FAR,     ///< how much recedes into the far plane
    HAAS,             ///< the Haas band: the near plane's middle spread by a few milliseconds between the ears
    HAAS_TIME,        ///< its delay
    HALL_MODE,        ///< the hall's kind (HallModeNames)
    HALL_PREDELAY,    ///< the gap before the hall answers
    HALL_TAIL_CUT,    ///< the hall's tail above this is damped away
    FAR_WIDTH,        ///< the far plane's width (narrower: it reads as distance)
    FAR_ROTATE,       ///< the far plane slowly turning, left into right
    ENVELOP,          ///< the far plane's side lifted under 500 Hz: the sense of being inside the room
    FAR_MID_LOWCUT,   ///< the far plane's middle under this belongs to the near plane and the floor
    FAR_COMOD,        ///< the far plane breathing to one random envelope (the near plane heard through it)
    ROOM,             ///< the convolution room's level (Noctuary's impulses)
    ROOM_IMPULSE,     ///< which room (RoomNames)
    ROOM_PREDELAY,    ///< its gap
    ROOM_TONE,        ///< its tail above this is cut
    ROOM_TO_FAR,      ///< how much of the room goes on into the hall
    FB_BUS,           ///< the feedback loop: the mix back into the near plane, through everything again
    FB_TONE,          ///< a low pass in the loop
    FB_DRIVE,         ///< the loop's saturation
    FB_TAPE,          ///< tape in the loop: wow, flutter and a noise floor that rises with the level
    PATINA,           ///< the master's age: tape wow, lost highs, a noise floor
    PATINA_WOW,       ///< its wow
    PATINA_HISS,      ///< its hiss
    PATINA_AGE,       ///< its lost highs
    SUB_CEILING,      ///< the floor's own ceiling, dBFS at the output

    // The rest of the family's modulation (13.11.2026): four more LFOs, envelopes and macros; Lenia, the reservoir and
    // Risset's pulse (Modulation.h)
    LFO5_SHAPE,     ///< LFO 5's shape
    LFO5_RATE,      ///< its rate
    LFO6_SHAPE,     ///< LFO 6's shape
    LFO6_RATE,      ///< its rate
    LFO7_SHAPE,     ///< LFO 7's shape
    LFO7_RATE,      ///< its rate
    LFO8_SHAPE,     ///< LFO 8's shape
    LFO8_RATE,      ///< its rate
    ENV3_SHAPE,     ///< envelope 3's shape
    ENV3_RATE,      ///< its speed
    ENV4_SHAPE,     ///< envelope 4's shape
    ENV4_RATE,      ///< its speed
    ENV5_SHAPE,     ///< envelope 5's shape
    ENV5_RATE,      ///< its speed
    ENV6_SHAPE,     ///< envelope 6's shape
    ENV6_RATE,      ///< its speed
    MACRO5,         ///< macro 5
    MACRO6,         ///< macro 6
    MACRO7,         ///< macro 7
    MACRO8,         ///< macro 8
    LENIA_RATE,     ///< Lenia fields a second
    LENIA_GROWTH,   ///< Lenia's growth centre
    RES_CHAOS,      ///< the reservoir's spectral radius (under 1 it forgets, about 1 it rings, over it runs on)
    RES_MEMORY,     ///< how long it remembers, seconds
    RES_INPUT,      ///< how hard the music drives it
    RISSET_RATE,    ///< Risset's middle pulse
    RISSET_TIME,    ///< seconds an octave of tempo takes
    RISSET_WAY,     ///< slower for ever, or quicker (RissetWayNames)

    // Phase 6 (13.11.2026): the conductor's own knobs (Noctuary's ClusterBrain, drawn from Robert Rich's ranges), the
    // bed that carries through thin passages, the leveler that rides the recordings' swings, the highs tamed
    BRAIN_HOLD_MIN,    ///< the shortest hold a note draws in Free mode, seconds
    BRAIN_HOLD_MAX,    ///< the longest
    AUTO_LEAD,         ///< Chords: how far the exchanged voice may move, semitones
    AUTO_TENSION,      ///< Chords: 0 the new note fits the ones that stay .. 1 anything goes
    AUTO_ROOT_MOVE,    ///< Chords: how often the exchange moves the root as well
    BRAIN_SMOOTH,      ///< the next note near the last one (small steps)
    BRAIN_HARMONIC,    ///< pulls toward low harmonics and octaves of the root
    BRAIN_KEY,         ///< pulls toward the key it hears
    BRAIN_EVEN,        ///< prefers chords spread evenly round the octave
    BRAIN_SPACING,     ///< keeps the notes apart
    BRAIN_CASCADE,     ///< an event breeds events (a Hawkes process)
    BRAIN_SURPRISE,    ///< the interval entropy aimed for
    BRAIN_HOMEOSTAT,   ///< how hard the draw leans toward it
    BRAIN_DEJAVU,      ///< the chance a figure comes back
    BRAIN_LOOP,        ///< the figure's length
    BRAIN_SPREAD,      ///< the holds' draw: gathered round the middle .. pushed to the ends
    BRAIN_BIAS,        ///< the holds' draw moved up or down
    BRAIN_LAYERS,      ///< a voice at the bottom, most in the middle, few at the top
    BRAIN_BASS_HOLD,   ///< the lowest voice holds this many times longer: the foundation
    BRAIN_TOP_SOFT,    ///< the top of the register arrives softer
    BRAIN_THIRDS,      ///< -1 avoids thirds .. +1 seeks them
    BRAIN_SEVENTH,     ///< lifts the minor seventh (7/4 in a just scale)
    BED,               ///< the bed: long, calm grains on the chord, as much as the voices leave room for
    BED_LENGTH,        ///< its grains' length
    LEVELER,           ///< rides the grains' level toward its own long average (the recordings' swings)
    TAME,              ///< takes presence and air down to Robert Rich's, as far as they stand over it
    CHORD_MASK,        ///< holds the far plane and the hall's send to the partials of the notes sounding (Phase 7.2)
    PLANE_DEPTH,       ///< the voices on planes: near, middle, far, this far apart (Phase 7.3)

    // Phase 7.5 (19.11.2026): Noctuary's and Empyrean's conductors
    BRAIN_ROOT_EVERY,   ///< the shortest time a root stands, seconds (it must move after three times it)
    BRAIN2_ON,          ///< the second conductor, in the background on the far plane
    BRAIN2_INTERVAL,    ///< its root and register against the first one's, semitones
    BRAIN2_NOTES,       ///< its notes at once
    BRAIN2_RATE,        ///< seconds between its events
    FIGURES,            ///< 0 .. 4: the figures, motifs that come round on loops of unequal length (Empyrean's)
    FIGURE_EVERY,       ///< s: the first figure's loop; the others' are longer by irrational factors
    FIGURE_NOTES,       ///< 1 .. 6: the notes of the first figure (the others draw up to as many)
    FIGURE_PACE,        ///< s: from one note of a figure to the next
    FIGURE_CHANGE,      ///< 0 .. 1: how often a figure renews one of its notes when it has come round
    FIGURE_REGISTER,    ///< semitones: the figures' register against the conductor's
    FIGURE_LEVEL,       ///< 0 .. 1: their notes against the chord's voices together
    FIGURE_ATTACK,      ///< s: their notes' attack (under 0.1 s a note begins on a strike of the recordings)
    FIGURE_RELEASE,     ///< s: and release
    FIGURE_DEPTH,       ///< 0 .. 1: where they stand, 0 at the ear
    FIGURE_PURE,        ///< 0 .. 1: how tonal, narrow and in tune their grains are against the chord's
    BRAIN_FRAME,        ///< 0 .. 1: the conductors' harmonic frame (25.11.2026, ClusterBrain::Frame); 0: as before
    NEAR_KIND,       ///< the near events (26.11.2026, Noctuary's Near.h): 0 off, 1 Phrase, 2 Sequence (NearKindNames)
    NEAR_COLOUR,     ///< their sound: 0 the palette's grains, else clips of a colour of their own (NearColourNames)
    NEAR_RATE,       ///< s: the mean gap from one event's end to the next one's start
    NEAR_LENGTH,     ///< s: an event's length, a sequence's whole run
    NEAR_STEPS,      ///< 3 .. 16: a Sequence's ring
    NEAR_STEP,       ///< s: a Sequence's step
    NEAR_APPROACH,   ///< -0.45 .. 0.45: share of an event spent arriving from the horizon (negative: leaving)
    NEAR_GLIDE,      ///< s: a Phrase's slide (0: a fifth of a note)
    NEAR_MUTATION,   ///< 0 .. 1: a Sequence's chance per cycle that one step changes
    NEAR_SCATTER,    ///< 0 .. 1: a Sequence's ghosts between the steps and accents sent far

    // The cast (27.11.2026, PLAN_MOTION M1-M3): guest presets lend their sound to some of the conductors' notes
    CAST_ON,       ///< the cast: guests play some of the conductors' notes (no guests: nothing changes)
    CAST_PIECES,   ///< a new cast with every piece the frame plays (off: home and the first guest throughout)
    CAST_SPLIT,    ///< 0 .. 1: the share of notes cast by register (A under the middle, B over it), the rest by conductor
    CAST_LEVEL,    ///< dB: the guests' notes against home's, on top of the bank's levels
    NOTE_VARY,     ///< 0 .. 1: every conductor's note a little different (brightness, detune, attack, plane, a swell)
    PIECE_FORM,    ///< 0 .. 1: a piece sets out, rises and recedes (the conductors' density; a note's brightness, plane)
    BRAIN2_ANSWER, ///< 0 .. 1: the second conductor waits for the first to speak and answers (BrainParams::m_answer)
    BRAIN_PACE,    ///< 0.5 .. 4: how often anything begins: gaps, holds and the chords' dwell divided by it -- as many
                   ///< voices, changing more often (BrainParams::m_pace, both conductors; 1 as before)
    FLOOR_SPREAD,  ///< 0 .. 1: the ground shares its power with its fifth and its octave (PLAN_MOTION M15; 0 as before)
    // 02.12.2026: four sounds of space (Sky.h), Zodiacal's own
    SATURN,            ///< 0 .. 1: Saturn's radio -- arcs of tone from notes of the chord, in storms (Cassini)
    SATURN_RATE,       ///< /s: its chirps in a storm
    SATURN_BAND,       ///< oct: their band against C6
    SATURN_STORMS,     ///< 0 .. 1: how much they come in storms (0: steady)
    PERSEUS,           ///< 0 .. 1: the Perseus cluster's groan on the root, swelling with its pressure waves
    PERSEUS_SWELL,     ///< s: between the pressure waves
    PERSEUS_BEND,      ///< 0 .. 1: how far its voices bend (a semitone at 1)
    KEPLER,            ///< 0 .. 1: a star's light curve as a tone -- a note of the chord high up
    KEPLER_TRANSIT,    ///< s: between its planet's transits (the light dips; the star takes a new note)
    KEPLER_DEPTH,      ///< 0 .. 1: how deep a transit dips
    KEPLER_FLARES,     ///< /min: flares, brightening it at once
    PLASMA,            ///< 0 .. 1: the interstellar plasma's hum (Voyager 1), a narrow band on a note of the chord
    PLASMA_WIDTH,      ///< 0 .. 1: its band's width
    PLASMA_EVENTS,     ///< /min: shocks arriving: it rings out and moves up to the next note of the chord

    // Plan I (04.12.2026, Family/docs/PLAN_ZODIACAL_SETTINGS.md; Rene: "Zudem scheint man bei Zodiacal auch im
    // Allgemeinen viel weniger Einstellmoeglichkeiten zu haben"): the settings its siblings have. Every default plays
    // as before, so no preset changes its sound. Phase 1: the envelope as Noctuary's
    DECAY,        ///< s: after its attack a voice falls toward Sustain (three time constants)
    SUSTAIN,      ///< 0 .. 1: the level it holds while its key is down (1: as before, no decay)
    VEL_ATTACK,   ///< -1 .. 1: velocity on the attack, x4 shorter (or longer) at full and soft (Noctuary's Vel to Attack)
    // Phase 2: Noctuary's voice filter (Filter.h) on the voices' buses, off by default
    FILTER_ON,          ///< the filter is in
    FILTER_MODEL,       ///< which of the fifteen models (ambient::FilterModelNames)
    CUTOFF,             ///< Hz: its corner (or centre, or comb pitch)
    FILTER_RESONANCE,   ///< 0 .. 1: its resonance
    FILTER_ENV,         ///< -1 .. 1: the newest voice's envelope on the cutoff, four octaves at 1
    KEY_TRACK,          ///< 0 .. 1: the voices' mean note on the cutoff (1: an octave an octave)
    FILTER_DRIFT,       ///< 0 .. 1: the cutoff wandering slowly, octaves
    FILTER_DRIVE,       ///< 0 .. 1: the drive into it
    FILTER_MORPH,       ///< 0 .. 1: the SEM's response, low pass, notch, high pass
    // Phase 3: the LFOs' phase, depth, sync and mode, the envelopes' depth and sync, a clock (Noctuary's)
    LFO1_PHASE,   ///< 0 .. 1: LFO 1's phase offset
    LFO1_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO1_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO1_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    LFO2_PHASE,   ///< 0 .. 1: LFO 2's phase offset
    LFO2_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO2_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO2_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    LFO3_PHASE,   ///< 0 .. 1: LFO 3's phase offset
    LFO3_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO3_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO3_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    LFO4_PHASE,   ///< 0 .. 1: LFO 4's phase offset
    LFO4_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO4_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO4_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    LFO5_PHASE,   ///< 0 .. 1: LFO 5's phase offset
    LFO5_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO5_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO5_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    LFO6_PHASE,   ///< 0 .. 1: LFO 6's phase offset
    LFO6_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO6_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO6_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    LFO7_PHASE,   ///< 0 .. 1: LFO 7's phase offset
    LFO7_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO7_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO7_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    LFO8_PHASE,   ///< 0 .. 1: LFO 8's phase offset
    LFO8_DEPTH,   ///< 0 .. 1: its depth (1: as before)
    LFO8_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Rate)
    LFO8_MODE,    ///< Global, or Retrigger: it starts over with every note (LfoModeNames)
    ENV1_DEPTH,   ///< 0 .. 1: envelope 1's depth (1: as before)
    ENV1_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Speed)
    ENV2_DEPTH,   ///< 0 .. 1: envelope 2's depth (1: as before)
    ENV2_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Speed)
    ENV3_DEPTH,   ///< 0 .. 1: envelope 3's depth (1: as before)
    ENV3_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Speed)
    ENV4_DEPTH,   ///< 0 .. 1: envelope 4's depth (1: as before)
    ENV4_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Speed)
    ENV5_DEPTH,   ///< 0 .. 1: envelope 5's depth (1: as before)
    ENV5_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Speed)
    ENV6_DEPTH,   ///< 0 .. 1: envelope 6's depth (1: as before)
    ENV6_SYNC,    ///< its cycle from the clock (SyncDivNames; Free: its Speed)
    CLOCK_SOURCE,   ///< the clock the synced LFOs and envelopes follow: Internal (Tempo) or the Host's
    TEMPO,          ///< bpm: the internal clock
    // Phase 4: the tuning as Noctuary's
    REF_PITCH,      ///< Hz: A4
    KEY_MAP,        ///< the twelve keys snap to the scale's degrees, or consecutive keys take consecutive degrees
    PURITY,         ///< 0 .. 1: 0 twelve equal steps .. 1 the scale's own ratios (as before)
    TIDE,           ///< cents: the whole tuning wandering slowly, up and down
    TIDE_PERIOD,    ///< min: how slowly
    TRANSPOSE,      ///< a pure fourth, fifth or octave up or down (TransposeNames), glided
    PORTAMENTO,     ///< s: a new note glides from the last one's pitch (the played keys' from the last key, the
                    ///< conductors' from their own last note)
    // Phase 5: the hands on the played notes, as Noctuary's Expression -- per note with MPE, the wheel's otherwise
    MPE_ON,         ///< each note on its own channel: its bend, pressure and slide are its own
    BEND_RANGE,     ///< semitones the pitch wheel (or a note's bend) reaches
    PRESS_LEVEL,    ///< 0 .. 1: pressure lifts a played note's level (x2 at 1)
    PRESS_BRIGHT,   ///< -1 .. 1: pressure on its grains' brightness
    PRESS_NEAR,     ///< 0 .. 1: pressure brings it near
    SLIDE_CUTOFF,   ///< octaves: the slide (CC 74) on the filter's cutoff
    // Phase 6: Morph A - B (Empyrean's): two slots, the place between them, a glide
    MORPH_ACTIVE,   ///< the sound is the blend of the two slots at A - B (Engine::setMorphSlot)
    MORPH_POS,      ///< 0 .. 1: A - B
    MORPH_GLIDE,    ///< s: Morph switched in or out, or a slot set anew, the sound glides over this

    PIECE_SHAPE,   ///< how a piece goes from its beginning to its end (31.12.2026, Noctuary's docs/ARRANGEMENT.md; BrainParams::m_shape)
    PIECE_RESTS,   ///< 0 .. 1: who plays steps out for a while and comes back (BrainParams::m_rests)
    PIECE_HARMONY, ///< the pieces' harmony: free, a kind of chord figures, or by the scale's mood (BrainParams::m_pieceKind)

    COUNT   ///< the number of parameters
};

constexpr int NumParams = static_cast<int>( ParamIdE::COUNT );   ///< entries of the table

/** @brief What kind of control a parameter is. */
enum class ParamKindE
{
    FLOAT,    ///< a continuous value
    CHOICE,   ///< one of a list of names (the value is the index)
    TOGGLE    ///< off (0) or on (1)
};

/** @brief One parameter's description. */
struct ParamDesc
{
    ParamIdE           m_id;                    ///< its id
    const char        *m_key;                   ///< the key presets and the host store it under
    const char        *m_name;                  ///< as the panel names it
    const char        *m_group;                 ///< the panel's box it is in
    ParamKindE         m_kind;                  ///< float, choice or toggle
    float              m_min;                   ///< the lowest value
    float              m_max;                   ///< the highest value
    float              m_def;                   ///< its default
    float              m_skew;                  ///< JUCE's skew factor (1 linear, below 1 more room for the low end)
    const char        *m_unit;                  ///< the unit shown after the value ("" none)
    const char *const *m_choices = nullptr;     ///< a choice's names
    int                m_numChoices = 0;        ///< how many
    bool               m_integer = false;       ///< a float that only takes whole numbers
};

/**
 * @brief The description of a parameter.
 * @param[in] id  the parameter
 * @return its description
 */
const ParamDesc &paramDesc( ParamIdE id );

/**
 * @brief The parameter stored under a key.
 * @param[in] key  the key ("density", "hall_decay" ...)
 * @return its id, or ParamIdE::COUNT when no parameter has that key
 */
ParamIdE paramByKey( const char *key );

/**
 * @brief The name a host lists a parameter by: its own over the whole table (18.12.2026, as in Noctuary 09b1afd).
 *
 * The table's names are the panel's labels, read under a box's title: "Depth" four times, "Feedback" three. A host
 * shows the name alone, so a name that more than one parameter has gets its box in front ("Delay 2 Feedback",
 * "LFOs Depth 1") -- unless the name already begins with it ("Feedback" of the Feedback box stays "Feedback"); a name
 * still not unique after that gets its box too, and anything left over its key in brackets. Only the shown name
 * changes: presets, projects and automation find a parameter by its key.
 * @param[in] id  the parameter
 * @return the name, unique over the table; built once, valid for the program's life
 */
const char *hostName( ParamIdE id );

/**
 * @brief A value on the parameter's normalised axis (JUCE's skewed range): what a modulation depth is a fraction of.
 * @param[in] id  the parameter
 * @param[in] v   the plain value
 * @return 0 .. 1
 */
float paramToNorm( ParamIdE id, float v );
/**
 * @brief A plain value from the normalised axis.
 * @param[in] id  the parameter
 * @param[in] n   0 .. 1
 * @return the plain value
 */
float paramFromNorm( ParamIdE id, float n );

/**
 * @brief A value brought into a parameter's range (and rounded, for a choice, a toggle or an integer).
 * @param[in] id  the parameter
 * @param[in] v   the value
 * @return the value it can take
 */
float clampParam( ParamIdE id, float v );

/** @brief The parameter's values, one per id: what the engine plays and what presets hold. */
struct ParamValues
{
    float m_v[NumParams];   ///< the values, by id

    ParamValues();   ///< every parameter at its default
    /**
     * @brief A value.
     * @param[in] id  the parameter
     * @return its value
     */
    float operator[]( ParamIdE id ) const { return m_v[static_cast<int>( id )]; }
    /**
     * @brief A value to change.
     * @param[in] id  the parameter
     * @return a reference to its value
     */
    float &operator[]( ParamIdE id ) { return m_v[static_cast<int>( id )]; }
};

constexpr int NumScaleChoices = 13;   ///< entries of ScaleNames: eleven tables, the user slot and the timbre scale
constexpr int UserScaleIndex = 11;    ///< the Scala slot, the first choice that is not a table (Tuning.cpp checks it)
extern const char *const ScaleNames[NumScaleChoices];   ///< "12-TET", "JI Major (Ptolemy)", ... (as in Noctuary)
extern const char *const RootNames[12];                 ///< "C", "C#", ... "B"
constexpr int            NumHallModes = 4;              ///< entries of HallModeNames
extern const char *const HallModeNames[NumHallModes];   ///< "Classic", "Scattering", "Colourless", "Rotating"
constexpr int            NumRooms = 14;                 ///< entries of RoomNames and RoomFiles
extern const char *const RoomNames[NumRooms];           ///< "Chamber", "Chamber 2", "Hall", ... for the menu
extern const char *const RoomFiles[NumRooms];           ///< their impulses in Noctuary's Impulses folder
constexpr int            NumKeyMaps = 2;                ///< entries of KeyMapNames
extern const char *const KeyMapNames[NumKeyMaps];       ///< "Snap to 12 keys", "Consecutive degrees" (Noctuary's)
constexpr int            NumTransposes = 7;             ///< entries of TransposeNames
extern const char *const TransposeNames[NumTransposes]; ///< "None", "Fourth up", ... "Octave down" (Noctuary's)
constexpr int            NumNearKinds = 3;              ///< entries of NearKindNames
extern const char *const NearKindNames[NumNearKinds];   ///< "Off", "Phrase", "Sequence"
extern const char *const PieceShapeNames[9];     ///< "Auto", then ClusterBrain::shapeName(1) .. (8)
extern const char *const PieceHarmonyNames[6];   ///< "Free", "Deep", "Mystic", "Dark", "Light", "Auto": BrainParams::m_pieceKind
constexpr int            NumNearColours = 10;           ///< entries of NearColourNames
extern const char *const
    NearColourNames[NumNearColours];   ///< "Palette", "Flute", "Voice", ... (Catalog.cpp's colours)

}   // namespace granular
