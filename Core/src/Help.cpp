/**
 * @file Help.cpp
 * @brief The sentences behind the knobs (Help.h): one table, keyed by the parameters' keys, in the order of the panel.
 *
 * Writing one: say what is heard, then when one would turn it, and only what the engine does (Engine.cpp) -- where
 * Noctuary or Empyrean have the same thing, their words are used. A key that is missing here gives "", and the selftest
 * says which.
 * @author Rene Weller
 */
#include "granular/Help.h"

#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace granular
{

namespace
{

/** @brief One entry of the table: a parameter's key and its sentences. */
struct HelpEntry
{
    const char *m_key;    ///< the key as Params.cpp has it, a family's number written N
    const char *m_text;   ///< the sentences; an N standing alone in them is the family member's number
};

/** @brief Every parameter's sentences, box by box. */
const HelpEntry Help[] = {
    // ---- the corpus: which recordings
    { "palette",
      "Which recordings the sound is made of: a family of the library's sounds, from bowls and choirs to rain, radio and factories. Choosing one loads its clips onto the graphics card and fades over to them." },
    { "palette_clips",
      "How many recordings of the palette are loaded. A few give the sound a face you recognise, many make it a landscape without a single source." },
    { "palette_seed",
      "Which of the palette's recordings are drawn: every number is another hand of the same cards. Turn it when a palette is right but these clips are not." },

    // ---- grains
    { "density",
      "How thickly a chord voice is woven: at 40 a second it is six strands, each reading its own place of the library, about one more for every doubling, three at the least and twelve at the most. More strands make a denser, calmer cloud at the same loudness; few let you hear each recording." },
    { "length",
      "How long the sound stays with one place of a recording before it moves on: a strand lives ten times this long, three seconds at the least and twelve at the most, and Coherence stretches that. Short is restless and changing, long holds a colour." },
    { "length_jitter",
      "How unequal single grains are in length. The chord voices play as unbroken strands, which do not read it; it belongs to the older clouds of single grains and is kept so that presets carry it." },
    { "shape",
      "The lean of a single grain's window: struck to the left, swelling to the right. The chord voices play as unbroken strands, which do not read it; it belongs to the older clouds of single grains and is kept so that presets carry it." },
    { "flat",
      "How square a single grain's window is, from a soft bell to a plateau. The chord voices play as unbroken strands, which do not read it; it belongs to the older clouds of single grains and is kept so that presets carry it." },
    { "reverse",
      "The share of the strands that read their recording backwards. Struck and plucked sources turn into swells; pads and winds hardly change." },

    // ---- selection
    { "coherence",
      "How long a voice keeps to one place: at 0 the strands change over twice as often and the sound is a mosaic of the whole palette, at 1 each lets its recording run on. Turn it up to recognise the sources, down to blend them." },
    { "scan",
      "How fast a strand moves through its recording, against real time: 1 as it was recorded, 0 standing on one moment, negative backwards through it. The pitch stays; only the course of the sound slows or freezes." },
    { "spray",
      "How far off its chosen place a strand may begin, fifty milliseconds at the most. It keeps voices that chose the same recording from sounding in step." },
    { "harmony",
      "How much a place in the library must fit the harmony to be chosen. High keeps the clouds in tune with the chord; low lets noises, voices and foreign pitches in for their colour." },
    { "chord",
      "What the choice listens to: at 0 a voice takes sounds that fit its own note, at 1 sounds that fit the whole chord. Up, and the voices melt into one body; down, and each note stands for itself." },
    { "shift",
      "How far, in semitones, a recording may be transposed to fit its note. At 0 only what already lies right is played, untouched; more reaches further through the library, and far transpositions change a sound's size." },
    { "register",
      "The share of the sounds moved to the voice's own octave. Lower, and recordings keep the octave they were made in: the chord spreads out over the registers and loses its outline." },
    { "bright",
      "The brightness the choice asks for, 0 dark to 1 bright. It picks other recordings rather than filtering these, so it changes who plays; high notes always ask for something a little darker." },
    { "noise",
      "How noisy the chosen sounds may be: 0 asks for pure tone, 1 for wind, breath and rain." },
    { "focus",
      "How much Brightness and Noise count in the choice against the harmony. At 0 they are ignored; up, the clouds keep strictly to the colour asked for." },
    { "variety",
      "How freely the choice is made: 0 always takes the best match and may stay with a few recordings, 1 takes almost anything that will do. Turn it up when a sound repeats itself." },
    { "calm",
      "How much the choice shuns the attacks in the recordings -- strikes, clicks, plucks. High for a drone that only breathes; low to let the material's own rhythm through." },
    { "detune",
      "Spread of the strands in cents round the note: each is a little off, three cents at the least, and the cloud beats and thickens. Low for a clear unison, high for a choir out of tune with itself." },
    { "octaves",
      "The share of the strands an octave away: about a third of this much goes up (only for voices under C5), about a seventh down. It widens a thin chord without adding notes." },

    // ---- motion
    { "swarm",
      "How far a voice wanders as one body: its place, its brightness, its density and a few cents of pitch drift together, half of it shared by all voices. At 0 every voice stands still; up, the clouds move like birds." },
    { "swarm_rate", "How fast the swarm wanders. A twentieth of a hertz is weather, one hertz a flutter." },
    { "width",
      "How far apart left and right the strands of a voice stand. Swarm draws them together again, so a wide cloud and a moving one are two different things." },
    { "source_width",
      "How much of a recording's own stereo is kept: 0 makes every strand a point in the field, 1 leaves it as wide as it was recorded." },
    { "burst",
      "Grains that call grains: births that come in gusts with rests between. The chord voices are unbroken strands and have no births to gather; only the ground's long grains still follow it." },
    { "pulse",
      "How evenly grains are born, from chance to a steady pulse. The chord voices are unbroken strands and have no births to time; only the ground's long grains still follow it." },

    // ---- drops
    { "drops",
      "How many single sounds fall a minute, at moments of their own: short pieces of the palette with their strike, on a note of the chord, some way off. A few make a room; many make rain. 0 is none." },
    { "drop_length", "How long a drop rings, struck and falling away." },
    { "drop_level", "How loud the drops are against the voices." },
    { "drop_height", "How far above the chord's root the drops sound, in semitones. 12 is an octave up, where they glint." },

    // ---- voice
    { "attack",
      "Seconds a voice takes to swell in. Everything the chord plays takes it, the conductors' notes and yours; under a tenth of a second it is a plucked instrument, over five a tide." },
    { "decay",
      "Seconds a voice takes to fall from its peak to Sustain. With Sustain at 1 there is nothing to fall to, and it does nothing." },
    { "sustain", "The level a held note keeps after Decay. 1 holds it as it came; lower and a chord recedes by itself." },
    { "release",
      "Seconds a voice takes to fade once its note ends. Long releases let one chord dissolve into the next." },
    { "velocity",
      "How much a note's velocity changes its level: 0 plays every note alike, 1 lets a soft one almost vanish." },
    { "env_vel_attack",
      "Velocity as an attack time rather than as a level: up, a soft note enters slower and a hard one faster, up to four times either way; down, the other way round." },

    // ---- filter
    { "filter_on",
      "Puts the filter in or out. It works on the sum of the voices, not on the floor and not on each note alone; off, the clouds are as the recordings are." },
    { "filter_model",
      "The filter's character behind the same knobs: low passes from 6 to 24 dB, high and band pass, notch, peak, a ladder, a comb tuned to Cutoff, a vowel -- and five modelled on their circuits, Moog, SEM, Prophet, Juno and Diode, which saturate the way those did." },
    { "cutoff",
      "Where the filter works: the corner of a low or high pass, the centre of a band, the pitch of the comb. Env Amount, Key Track, Drift and Slide move it from here." },
    { "filter_resonance",
      "Emphasis at the cutoff. A little brings the edge out; near the top the ladder types ring by themselves, and on the comb it deepens the teeth." },
    { "filter_env",
      "How far the newest voice's envelope opens the filter, four octaves at 1; negative closes it as the note swells." },
    { "keytrack",
      "How much the cutoff follows the notes: 1 moves it an octave for every octave the chord's middle moves, 0 leaves it where it stands." },
    { "filter_drift", "Lets the cutoff wander slowly by itself, up to an octave or two at full. It keeps a long chord from standing still." },
    { "filter_drive",
      "Pushes the sound into the filter: soft saturation that adds harmonics rather than loudness. On Moog, SEM, Prophet, Juno and Diode it is the circuit itself that saturates." },
    { "filter_morph",
      "The SEM's response: low pass at 0, a notch in the middle, high pass at 1, and every blend on the way. The other models do not listen to it." },

    // ---- resonance
    { "resonance",
      "How much of the clouds is heard through resonators tuned to the sounding notes: noise and rain turn into tone and follow the harmony. The level stays; only the kind of sound changes." },
    { "ring",
      "How narrow those resonators are and so how long they ring: low is a coloured breath, high a struck glass that sings on." },

    // ---- pitch
    { "tide",
      "The whole instrument's pitch leans by up to about this many cents on a very slow curve, like a tape machine over an evening. All voices move together, so the harmony stays." },
    { "tide_period", "Minutes for one swing of the tide." },
    { "transpose",
      "A pure interval on everything that sounds: a fourth, a fifth or an octave, up or down. It glides there and stops exactly on the ratio, so a drone can be lifted for a passage and set down again." },
    { "portamento",
      "Seconds a new note glides from the last one's pitch: yours from the last key, each conductor's from its own last note. 0 starts every note where it belongs." },

    // ---- space: planes, hall, room
    { "distance",
      "How much of every voice stands far off, heard through the hall, rather than near and dry. The first knob to turn for closer or further away." },
    { "planes",
      "Sets the voices on planes: some nearer and clearer, some in the middle, some further and softer, this far apart. At 0 they all stand at Distance; up, the chord gains depth." },
    { "hall_mode",
      "How the hall is built. Classic is the plain network; Scattering makes the echoes dense sooner; Colourless is that with lengths chosen so the tail rings on no pitch of its own; Rotating mixes its lines slowly instead of bending them, so nothing in the tail wavers." },
    { "hall_size", "The size of the hall: small is a chamber with quick echoes, large a space whose walls answer late." },
    { "hall_decay", "Seconds the hall takes to die away. Tens of seconds are the point of this music; short brings the clouds back into a room." },
    { "hall_damp", "How fast the hall loses its highs: with every reflection a little darker. High is stone behind curtains, low is glass." },
    { "hall_send",
      "How much of the near sound also feeds the hall. It ties the front to the back; at 0 the near voices stand before a hall that does not hear them." },
    { "hall_predelay", "The gap before the hall answers, in milliseconds. A longer one keeps the sound in front clear of its own room." },
    { "hall_tail_cut", "Above this the hall's tail is taken away, so it lies behind the music and does not hiss." },
    { "room",
      "How much is heard of a real or designed room beside the hall: a convolution with one of fourteen impulses, chambers, cathedrals, caverns, plates, and a hall measured in Aachen." },
    { "room_impulse", "Which room: chamber, hall, cathedral, cavern, plate, bunker, or the Aula Carolina heard from near, from far and from behind." },
    { "room_predelay", "Milliseconds before the room's response starts." },
    { "room_tone", "Above this the room's response is cut. Lower it when a bright room covers the clouds." },
    { "room_to_far",
      "How much of the room goes on into the hall, so that the two sound like one place going on. A tenth to a fifth is enough. Without Room it does nothing." },

    // ---- delays
    { "echo", "How loud the echoes are beside the near sound." },
    { "echo_time", "Seconds between the left side's echoes. Unequal times left and right are what makes them wide." },
    { "echo_time_r", "Seconds between the right side's echoes." },
    { "echo_feedback", "How much of each echo returns: low is one or two repeats, near the top they go on for minutes." },
    { "echo_cross", "How much each side's echoes feed the other: at 1 they bounce from left to right." },
    { "echo_damp", "How much darker each echo comes back than the last." },
    { "echo_to_far", "How much of the echoes goes on into the hall, so they recede instead of only getting softer." },
    { "echo_duck",
      "The echoes make room: while something new arrives, both delays turn darker, and open again as it settles. A steady drone does not move them." },
    { "echo2", "The second delay, fed by what comes out of the first: echoes of echoes, for patterns no single delay makes. 0 leaves it out." },
    { "echo2_time", "Seconds between the second delay's echoes on the left." },
    { "echo2_time_r", "Seconds between the second delay's echoes on the right." },
    { "echo2_feedback", "How much of the second delay's echoes returns, so how long they go on." },
    { "echo2_damp", "How much darker each of the second delay's echoes comes back." },
    { "echo2_to_far", "How much of the second delay goes on into the hall." },

    // ---- loop
    { "loop_mix",
      "Robert Rich's sleep-concert loops: what plays circles on a delay of many seconds, a little darker and softer every round, under what is played now. 0 switches it off." },
    { "loop_time",
      "How long a round lasts, 4 to 16 seconds; the right side is a 23rd longer, so the rounds drift apart. A new time glides in like a tape's speed." },
    { "loop_feedback", "How much comes round again: at 0.9 a round loses about a decibel and the loop lasts minutes." },
    { "loop_tone", "The low pass inside the loop: the lower, the sooner every round grows dark." },
    { "loop_to_far", "How much of the loop goes on into the hall, to dissolve there." },

    // ---- near plane
    { "near_mix", "A small reverb round the near sound: a little of it takes the dryness off without pushing anything back." },
    { "near_decay", "How long the small reverb rings, in seconds." },
    { "early",
      "The first reflections of a room round the near sound. The ear takes a room's size and a source's distance from these, not from the tail: a little makes the place believable." },
    { "haas",
      "Widens the near sound in one band only, between about 1.2 and 4 kHz, by giving each side the other's, a few milliseconds late. The edges open; bass, top and the mono sum stay as they are." },
    { "haas_time", "How late that band arrives on the other side. Twelve to eighteen milliseconds is the studio's figure: wide, and not yet an echo." },

    // ---- far plane
    { "far_lowcut",
      "Lows under this do not go into the hall but stand dry beside it, so a deep chord does not turn the hall to mud. At 20 Hz everything goes in." },
    { "diffuse", "Smears what enters the hall, so the tail arrives instead of starting. At 0 the hall answers at once." },
    { "unmask",
      "The hall and the room step aside for the near sound, band by band: while something plays in front, they lose that part of the spectrum and let it back when it goes. Turn it up when a dense tail covers the notes." },
    { "far_width",
      "The width of the hall alone. Drawn in while the front stays wide, it reads as distance; 1 is the hall as it comes, 0 mono, above 1 wider." },
    { "far_rotate", "How far the whole background slowly turns, its left into its right and back, never twice alike. At 0 it stands." },
    { "envelop",
      "The sense of being inside the room: lifts the background's sides under 500 Hz, by up to six decibels, and leaves its middle alone. Best heard on wide speakers or headphones." },
    { "far_mid_lowcut",
      "Takes the lows out of the middle of the background and leaves its sides alone, so the centre belongs to the near voices and the floor. 20 Hz switches it off." },
    { "far_comod",
      "The whole background breathes to one slow random envelope. The ear then hears it as one thing and listens past it, and what plays in front is clearer. Full is more than most backgrounds want." },

    // ---- floor and bed
    { "floor",
      "How far the bass under the music is set for you: the ground and the sub follow what the rest holds, so every preset has a floor and none drowns in it. At 0 they stand at their own two knobs below." },
    { "ground",
      "The ground voice's own level: long, dark grains on the chord's root in the octave from C2. Heard as far as Floor is turned down." },
    { "ground_length", "How long the ground's grains are. Long ones make an even bass, short ones let it stir." },
    { "sub", "The sub's own level: a sine an octave under the ground. Heard as far as Floor is turned down." },
    { "sub_tone", "Turns the sub from a sine toward a triangle, whose harmonics let small speakers tell of it." },
    { "sub_ceiling",
      "The floor's own limiter, in dBFS at the output: it holds the bass's peaks alone, so that a swinging sub does not press the whole mix into the master's." },
    { "floor_spread",
      "A floor of more than one tone: the ground shares its power with its fifth and its octave, and the three trade slowly. The fifth only sounds where the chord and the tuning have one. At 0 it is one tone." },
    { "bed",
      "A carpet under thin passages: up to three soft, dark voices on the chord's notes, wide and far, as much as the clouds leave room for. Under a full chord it is silent." },
    { "bed_length", "How long the bed's grains are. Longer is smoother." },

    // ---- blur, ensemble, feedback, patina
    { "blur", "The near sound through a spectral blur: attacks are wiped into texture. The clearest near voices pass beside it." },
    { "blur_smear", "How long the blur holds what it hears: 0 follows closely, 1 is a freeze that lets new sound in only slowly." },
    { "ens_mix", "How much of the ensemble, a slow chorus of three, is on the near sound. The clearest near voices pass beside it." },
    { "ens_depth", "How far the chorus bends the pitch. Little is width, much is an old string machine." },
    { "ens_rate", "How fast the chorus moves." },
    { "fb_bus",
      "The finished mix back into the near sound and through everything again. It is held back by its own level, so it hums and holds instead of running away. A little goes far." },
    { "fb_tone", "The low pass in the feedback's path: lower keeps the loop a dark hum." },
    { "fb_drive", "How hard the feedback saturates: more harmonics, sooner a tone of its own." },
    { "fb_tape", "Tape in the feedback's path: wow, flutter and a hiss that rises with the level." },
    { "patina",
      "The master's age: tape wow, the highs a worn machine no longer carries, a noise floor under the music, a gentle saturation. Off at 0." },
    { "patina_wow", "How far the patina's pitch wavers, slow and irregular with a little flutter on top." },
    { "patina_hiss", "The patina's noise floor, a touch louder when the tape carries more." },
    { "patina_age", "How much top end the patina's machine has lost." },

    // ---- master
    { "master",
      "The output's level. A soft clip and a limiter stand after it, so it cannot overload; pushed far up, the music gets denser instead of louder." },
    { "leveler",
      "Rides the clouds' level toward its own long average when a recording swings it by more than three decibels. The slow swells of the music pass. 0 leaves the recordings their full range." },
    { "stereo_width", "The master's width: below 1 narrower, above it wider. The bass stays as Bass Mono says." },
    { "bass_mono", "Below this the output is mono, so the low end stands in the middle and survives any speaker." },
    { "image",
      "Brings the width of five bands into the range of Robert Rich's calm recordings, slowly and by a few decibels, and keeps every side under its middle so that nothing cancels in mono. 0 leaves the width alone." },
    { "balance",
      "Brings the tonal balance of six bands into the range of Robert Rich's calm recordings: a band louder than theirs is lowered, a quieter one raised, four decibels at the most and slowly. 0 leaves the sound alone." },
    { "tame",
      "Takes the highs down where they stand over Robert Rich's calm recordings, with shelves at 1.8 and 6 kHz. Nothing is raised; 0 leaves them as they are." },

    // ---- tuning
    { "scale",
      "The tuning every note comes from: twelve equal steps, just scales, the harmonic series and its mirror, slendro, Bohlen-Pierce. In a just scale the chords stand still instead of beating." },
    { "root", "The key's root. The conductor's chords, the floor and the drops all stand on it; a journey never moves it by a semitone or a tritone from one step to the next." },
    { "purity",
      "How purely the scale is tuned: 1 puts every note on its ratio, 0 on the nearest key of a piano. In between, the beating locks in as you turn it up." },
    { "ref_pitch", "The pitch of A4 in hertz, for playing with other instruments." },
    { "keymap",
      "How the keyboard lies on the scale: each of the twelve keys goes to the nearest note of it, or every key is the scale's next note, whatever their number in an octave." },
    { "chord_mask",
      "Holds the hall to the harmony: what goes into it is kept to the partials of the notes that sound, so noise and wrong pitches do not ring on. At 0 the hall takes everything." },

    // ---- conductor
    { "auto",
      "Autoplay: the conductor plays by itself, chords that change one voice at a time. Play over it, or switch it off and play alone; the figures and the near events rest with it." },
    { "auto_mode",
      "Free lets notes come and go on their own timers, so the cluster breathes. Chords keeps a chord and exchanges one voice at a time, so the harmony travels." },
    { "auto_notes", "How many notes the conductor keeps sounding. Two or three are open and still, six or more a cluster." },
    { "auto_rate",
      "Seconds between the conductor's decisions. A few seconds is Robert Rich's pace; at a minute the harmony goes somewhere without your ever catching it move." },
    { "auto_low", "The lowest note the conductor chooses. Its register is the piece's: lower is darker, and fewer notes fit." },
    { "auto_high", "The highest note the conductor chooses." },
    { "consonance",
      "How strongly the conductor prefers intervals that agree with what already sounds: 1 is pure, 0 lets anything stand together." },
    { "wander", "How readily the conductor's root moves to a new centre over time. At 0 the piece keeps circling one." },
    { "brain_hold_min", "The shortest a note is held, in seconds." },
    { "brain_hold_max", "The longest a note is held, in seconds. Far from Hold Min, and notes of very different lengths overlap." },
    { "auto_lead",
      "In Chords: how far, in semitones, the voice that is exchanged may travel. Small is voice leading, and the chord shifts; large lets the harmony jump." },
    { "auto_tension",
      "In Chords: how much the arriving note may lean against the ones that stay. At 0 only notes that sit well with all of them come." },
    { "auto_root_move",
      "How often an exchange also moves the root, and the floor with it. Without it the harmony circles one centre; with it the piece travels." },
    { "brain_root_every",
      "The shortest time a root stands, and a third of the longest. Four minutes is a sleep concert, half a minute travels." },
    { "brain_frame",
      "Keeps the conductors to one chord at a time over a pedal: the root alone in the deep, its fifth above, the colours higher up, and pieces that each move in their own way. At 0 every note is weighed on its own." },
    { "piece_form",
      "How much a piece changes on its way: where it stands low fewer notes, softer, darker and further off, at its height more and a little louder; its level on the average is the preset's. The light and the width of the whole mix go slow ways of their own. 0 makes every moment alike." },
    { "piece_shape",
      "How a piece goes from its beginning to its end; Auto draws another shape for each. Arch (one height and back), Level, Growth (to its height shortly before the end), Weathering (full early, then less and less), Waves (three swells), Valley (thin in the middle), Plateau (a quiet opening, then a long plain), Period (few single near tones, later the background they left). No piece ends in silence: the next comes in over the tones the two share. Its depth is Form's." },
    { "piece_rests",
      "Who plays steps out of a piece for a while and comes back: the second conductor, the bass under 100 Hz, the near events between their episodes. Never all of them at once. At 0 whoever plays plays on." },
    { "piece_harmony",
      "The pieces' chords. Free finds them in the scale. Deep, Mystic, Dark and Light take written progressions of that kind where the tuning holds them. Auto, the default: not quite every second piece takes one that suits the scale's mood and never rubs." },
    { "brain_pace", "How often anything begins: gaps, holds and the chords' stay divided by it. As many voices, changing more often; 1 is the pace the presets were made with." },
    { "brain2_on",
      "A second conductor in the background, with its own register and clock, on the first one's root plus an interval. The two make a slow counterpoint neither would play alone." },
    { "brain2_interval", "The second conductor's root and register against the first one's, in semitones: 7 answers a fifth up, -12 an octave down." },
    { "brain2_notes", "How many notes the second conductor keeps sounding." },
    { "brain2_rate", "Seconds between the second conductor's decisions." },
    { "brain2_answer",
      "The second conductor waits for the first to speak and answers shortly after, instead of keeping a clock of its own. 0 keeps its own clock." },

    // ---- the conductor's character
    { "brain_smooth",
      "Small steps: the conductor prefers the exchange that moves the chord the shortest way, and in Free the note near the last one. Leaps stay possible." },
    { "brain_harmonic",
      "Judges a chord by whether all of it fits one harmonic series, rather than pair by pair. Up, and chords sound rooted, with octaves, fifths and pure thirds." },
    { "brain_key",
      "How strongly the conductor prefers the stable notes of the key it hears itself in. Nothing sets that key; up, the music gains a home it keeps coming back to." },
    { "brain_even",
      "Prefers chords spread evenly round the octave, the kind that can move on by small steps. Against it, Harmonic pulls toward octaves and low harmonics." },
    { "brain_spacing",
      "Keeps notes apart that would fall into one critical band of the ear and be heard as one rough sound. Up for clear chords; 0 leaves clusters as they come." },
    { "brain_cascade",
      "Events that cause events: notes arrive in gusts with quiet between them, not at a steady average. At full the conductor acts about three times as often." },
    { "brain_surprise",
      "How unpredictable the conductor aims to be, on the intervals it has lately chosen: 0 keeps to a few, 1 to none. It is only the aim; Homeostat is how hard it is held." },
    { "brain_homeostat",
      "How hard the conductor steers toward Surprise: too predictable, and unlikely notes get their turn; too random, and the best-fitting win. At 0 nothing steers." },
    { "brain_dejavu",
      "The chance that a note comes back from a ring of the last ones instead of being drawn afresh. In the middle a figure returns and slowly changes; at 1 it goes round and round." },
    { "brain_loop", "How many notes the Deja Vu ring holds: the length of the figure that can come back." },
    { "brain_spread",
      "How the conductor draws loudness and hold: at 0.5 evenly, toward 0 every note about as loud and as long as the last, toward 1 pushed to the ends: soft or loud, short or long." },
    { "brain_bias", "Leans those draws: up, notes come louder and longer, down, softer and shorter." },

    // ---- the conductor's voicing
    { "brain_layers",
      "Register as a role: one voice at the bottom, most in the middle, few at the top, and the high ones held shorter. Up keeps the low end clear." },
    { "brain_bass_hold",
      "The lowest voice holds this many times longer than the rest: the foundation lies still while what stands on it moves." },
    { "brain_top_soft", "High notes arrive softer, down to less than half at the very top, so the air stays far and quiet." },
    { "brain_thirds",
      "Thirds against every sounding note: negative avoids them, for the open sound of fifths and octaves; positive seeks them, for a warm, lit harmony." },
    { "brain_seventh",
      "Lifts the minor seventh. In a just scale that is 7/4, which melts into the root instead of pressing against it." },

    // ---- the cast
    { "cast_on",
      "The cast: other presets lend their sound to some of the conductors' notes -- on a journey its other steps, otherwise neighbours on the map. The envelope, the space and the effects stay this preset's. Off, every note is its own." },
    { "cast_pieces",
      "A new pair of sounds with every piece the chords play; notes that sound keep theirs until they have rung out. Off, it is this preset and the first guest throughout." },
    { "cast_split",
      "How many notes take their sound by register, one under the middle and the other over it, rather than by which conductor plays them." },
    { "cast_level", "The guests' notes against this preset's own, in dB, after the two presets' measured levels have been matched." },
    { "note_vary",
      "Every conductor's note a little different: its brightness, detune, attack and place, and a slow swell of its level. 0 makes every note alike." },

    // ---- figures
    { "figures",
      "How many short motifs come round over the chord, each on a loop of its own, so they never meet the same way twice. They play with Autoplay; 0 is none." },
    { "figure_every", "How long the first figure's loop is, in seconds. The others' are longer, in no simple ratio." },
    { "figure_notes", "How many notes the first figure has. The others draw theirs, up to as many." },
    { "figure_pace", "Seconds from one note of a figure to the next, now and then two. A slow Attack holds it back to twice the attack." },
    { "figure_change", "How often a figure changes one of its notes when it has come round. 0 repeats it for ever, 1 keeps composing." },
    { "figure_register", "Moves the figures up or down against the conductor's register, in semitones." },
    { "figure_level", "How loud the figures and the near events are against the chord's voices together." },
    { "figure_attack",
      "Seconds a note of a figure or a near event takes to come in. Under a tenth it begins on a strike of the recordings, like a plucked or struck instrument." },
    { "figure_release", "Seconds a note of a figure or a near event rings on once let go." },
    { "figure_depth", "Where the figures and the near events stand: 0 at the ear and dry, 1 far off in the hall." },
    { "figure_pure",
      "How tonal, narrow and in tune a figure's sound is against the clouds': up it is an instrument, down another part of the texture." },

    // ---- near events
    { "near_kind",
      "What the instrument plays close to the ear now and then: Phrase, a held tone that slides on to others like a flute or a bowed string, or Sequence, a slow ring of steps that comes and goes. They play with Autoplay." },
    { "near_colour",
      "What the near events sound like: the palette, or recordings of their own -- flute, voice, bowed, bowl, bell, mallet, piano, guitar, radio. Choosing one loads its clips." },
    { "near_rate", "Seconds from the end of one near event to the next, on average; never a pulse." },
    { "near_length", "How long a near event lasts, in seconds; for a sequence, its whole run." },
    { "near_steps", "How many steps a Sequence's ring has. Odd numbers go round against the ear's counting." },
    { "near_step", "Seconds from one step of a Sequence to the next." },
    { "near_approach",
      "The share of a near event it spends arriving out of the distance; it leaves the same way. Negative, it starts at the ear and only recedes." },
    { "near_glide", "Seconds a Phrase takes to slide from one tone to the next. 0 is a fifth of a note's length." },
    { "near_mutation", "The chance, each time round, that one step of a Sequence changes. 0 repeats it for its whole run." },
    { "near_scatter", "Soft ghost notes between a Sequence's steps, and accents thrown far off." },

    // ---- Saturn, Perseus, Starlight, Plasma
    { "saturn",
      "Saturn's radio as Cassini received it: short arcs of tone round a high C, each from a note of the chord, scattered left and right. 0 is silence." },
    { "saturn_rate", "How many of Saturn's chirps come in a second, at the height of a storm." },
    { "saturn_band", "Moves Saturn's chirps down or up, in octaves, from two octaves above middle C." },
    { "saturn_storms", "How much the chirps come in storms with calm between. At 0 they keep coming evenly." },
    { "perseus",
      "The groan of the Perseus cluster: three dark voices on the root, its octave and the fifth over that, swelling as a pressure wave passes. Mostly far off." },
    { "perseus_swell", "Seconds from one of the pressure waves to the next. Each lifts the groan and opens its tone." },
    { "perseus_bend", "How far the groan's voices bend, up to about a semitone at 1. At 0 they stand on their notes." },
    { "kepler",
      "A star's light as Kepler watched it, made a tone: one high note of the chord with its fifth and octave, flickering a little. 0 is silence." },
    { "kepler_transit", "Seconds between two passages of the star's planet. At each the light dips, and the star takes another note of the chord." },
    { "kepler_depth", "How deep the light dips while the planet passes. At 1 it goes out in the middle." },
    { "kepler_flares", "How many flares a minute brighten the star at once and fade over a few seconds." },
    { "plasma",
      "The hum Voyager 1 hears between the stars: a faint tone in a narrow band of noise, on a high note of the chord, far off. 0 is silence." },
    { "plasma_width", "How wide the plasma's band is: narrow is nearly a tone, wide a breath." },
    { "plasma_events", "How many shocks from the Sun arrive a minute. Each makes the hum ring out and moves it up to the chord's next note." },

    // ---- modulation: the families
    { "lfoN_shape", "LFO N's wave: sine, triangle, two saws and a square with soft edges, a smooth random walk, or random steps it glides between. It moves what the matrix sends it to." },
    { "lfoN_rate", "How fast LFO N runs, from one turn in a quarter of an hour to five a second. Sync takes over when it is set." },
    { "lfoN_phase", "Where in its turn LFO N starts. Two LFOs at one rate and different phases move against each other." },
    { "lfoN_depth", "Scales LFO N before the matrix; every route scales it again." },
    { "lfoN_sync", "Ties one turn of LFO N to a note value of the clock, up to 64 bars. Free uses its Rate." },
    { "lfoN_mode", "Global lets LFO N run on by itself; Retrigger starts it over with every note." },
    { "envN_shape",
      "Envelope N's course over a phrase: swell, pulse, bloom, flicker, wobble, rising, falling, a saw. It starts over when a note arrives into silence, and some go round for ever." },
    { "envN_rate", "How fast envelope N runs: 1 as its shape was drawn, a quarter four times slower. Sync takes over when it is set." },
    { "envN_depth", "Scales envelope N before the matrix; every route scales it again." },
    { "envN_sync", "Ties envelope N's whole course to a note value of the clock. Free uses its Speed." },
    { "macroN",
      "Macro N: one knob for whatever the matrix hangs on it. Route it to several knobs at once and play the sound with one hand or one controller." },

    // ---- modulation: chaos, fields, clock
    { "chaos_period",
      "How long the two strange attractors take for a turn: the Lorenz sources swing between two centres at irregular moments, the Roessler ones circle slowly and now and then climb at once. Never a cycle, never a step." },
    { "coupling",
      "How strongly the four Kuramoto oscillators pull one another into step: at 0 they run free, near 1 they fall together. The matrix reads them as Kura 1 to 4." },
    { "chord_fade", "Seconds the source Chord falls back over after the conductor has changed the chord. Send it to Brightness, and every change glows and settles." },
    { "lenia_rate", "How fast the Lenia field lives: a sheet of soft cells that drift, pulse and split by their neighbours' doing. The matrix reads it near four corners." },
    { "lenia_growth", "How much company a Lenia cell wants before it grows. 0.15 is the classic; lower wanders sparsely, higher pulses densely, and a field that dies is seeded again." },
    { "reservoir_chaos", "How the reservoir, a small network that listens to the music, answers: under 1 it forgets, near 1 it rings on, over it lives a life of its own." },
    { "reservoir_memory", "How long the reservoir remembers what it heard, in seconds." },
    { "reservoir_input", "How strongly the music drives the reservoir. At 0 it moves only by itself." },
    { "risset_rate", "The middle pulse of Risset's endless rhythm, a source that seems to slow down for ever and never arrives." },
    { "risset_time", "Seconds the endless pulse takes for an octave of tempo: to halve it, or to double it." },
    { "risset_way", "Whether the endless pulse slows for ever or quickens for ever." },
    { "clock_source", "Where the tempo for Sync comes from: Tempo here, or the host's, if there is one." },
    { "tempo", "The internal clock in beats a minute, for LFOs and envelopes on Sync. The conductors do not follow it." },

    // ---- expression
    { "mpe",
      "Each finger its own bend, pressure and slide, for controllers that send every note on a channel of its own. Off, wheel and pressure move everything that sounds. Presets never switch it." },
    { "bend_range", "How far the pitch wheel, or a finger's bend, reaches in semitones. Presets never change it." },
    { "press_level", "How much pressure on a key lifts its note, to twice the level at 1." },
    { "press_bright", "How much pressure makes a note ask for brighter sounds, or, negative, darker ones." },
    { "press_distance", "How far pressure draws a note out of the background toward you." },
    { "slide_cutoff", "How far a finger's slide (CC 74) moves the filter's cutoff, in octaves, up or down. Needs the filter on." },

    // ---- morph
    { "morph_active", "Plays a blend of the two sounds kept in slots A and B, at the place A - B says. It does nothing until both slots are filled." },
    { "morph_pos", "Where between slot A and slot B the sound stands. Modulate it, and one sound slowly turns into the other and back." },
    { "morph_glide", "Seconds the sound takes to follow when Morph is switched or a slot is filled anew." },
};

/**
 * @brief A key with its family's number taken out: "lfo3_rate" -> "lfoN_rate", "macro7" -> "macroN".
 * @param[in]  key     the parameter's key
 * @param[out] number  the digit taken out, 0 when the key belongs to no family
 * @return the key to look up
 */
std::string familyKey( const char *key, char &number )
{
    number = 0;
    std::string k = key;
    for ( const char *family : { "lfo", "env", "macro" } )
    {
        const size_t n = std::strlen( family );
        if ( k.compare( 0, n, family ) != 0 || k.size() <= n || !std::isdigit( static_cast<unsigned char>( k[n] ) ) )
            continue;
        number = k[n];
        k[n] = 'N';
        break;
    }
    return k;
}

/**
 * @brief A family's sentences with the member's number in them.
 * @param[in] text    the sentences
 * @param[in] number  the digit, 0: none
 * @return the text, every N that stands alone replaced
 */
std::string withNumber( const char *text, char number )
{
    std::string s = text;
    if ( number == 0 ) return s;
    auto letter = []( char c ) { return std::isalnum( static_cast<unsigned char>( c ) ) != 0; };
    for ( size_t i = 0; i < s.size(); ++i )
        if ( s[i] == 'N' && ( i == 0 || !letter( s[i - 1] ) ) && ( i + 1 == s.size() || !letter( s[i + 1] ) ) )
            s[i] = number;
    return s;
}

/** @brief Every parameter's sentences, written out once. */
struct HelpTexts
{
    std::vector<std::string> m_text;   ///< by parameter

    /** @brief Looks every parameter's key up in the table. */
    HelpTexts() : m_text( static_cast<size_t>( ParamIdE::COUNT ) )
    {
        for ( size_t i = 0; i < m_text.size(); ++i )
        {
            char              number = 0;
            const std::string key = familyKey( paramDesc( static_cast<ParamIdE>( i ) ).m_key, number );
            for ( const HelpEntry &e : Help )
                if ( key == e.m_key )
                {
                    m_text[i] = withNumber( e.m_text, number );
                    break;
                }
        }
    }
};

}   // namespace

const char *paramHelp( ParamIdE id )
{
    static const HelpTexts texts;
    const auto             i = static_cast<size_t>( id );
    return i < texts.m_text.size() ? texts.m_text[i].c_str() : "";
}

}   // namespace granular
