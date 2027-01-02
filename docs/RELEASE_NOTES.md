# Zodiacal: release notes

## Unreleased: the foundation is back

**The foundation stands where recordings have it** (02.01.2027). The balance held everything under 56 Hz at -14 dB of the
whole at the most, and the floor aimed at -22.5; the median of 1,495 recordings of dark ambient lies at -8, of 1,577 of
space ambient at -11. Both aim there now, and every factory preset is 3 dB louder. Over eight journeys the bass stands at
-22.7 dB, where the middle of space ambient has it (-22.9), and carries 42 per cent of the loudness under 160 Hz
(recordings of dark ambient 39, of space ambient 30).

**Tame Highs takes the highs down as far as it says** (02.01.2027). Its shelves were so flat that a cut of 10 dB came to
about 3; a cloud of noisy grains stayed bright whatever the knob asked for. Zodiacal has Noctuary's and Empyrean's tamer now.
The brightest of the eight journeys fell from -7.7 dB over 1.4 kHz to -12.3 (recordings of dark ambient: -13.8), all eight
from -17.3 to -20.6.

**The journeys are held to their bass** (02.01.2027): a station has to stand on its foundation and be dark enough, measured
and not only ranked among its neighbours. All 235 are composed anew.

**A bass that rests does not leave** (02.01.2027). Since 1.3.0 the floor could be gone for a minute or two in up to two
pieces of five. Now it rests in one piece of nine and sinks by 9 dB.

**The clip at the output leaves everything under 0.7 alone** (02.01.2027); it bent every sample a little before.

## 1.3.0 (01.01.2027): pieces of more than one form, and journeys composed anew

**The library may lie anywhere** (01.01.2027). Noctuary's setup now asks where its sample library should go, and Zodiacal reads
the answer by itself: nothing has to be set here, and its own setup looks there too.

**Pieces of more than one form** (31.12.2026). A piece used to be one arch: out, up, back. Measured on 2,800 pieces of dark
ambient, space ambient, drone and ambient, three in ten are level, many only grow, some wear away, and brightness and
density go ways of their own beside the loudness. **Shape** now draws one of eight forms for each piece, never the same
twice running. **Rests** lets who plays step out for a while: the second conductor, the bass under 100 Hz for a minute or
two before it comes back, the foreground between its episodes -- never all at once, and never silence: a piece goes over
into the next on the tones both share. **Harmony** chooses among 29 written progressions, Deep, Mystic, Dark or Light;
Auto lets not quite every second piece take one that suits its scale and rubs nowhere. A piece rises and falls about the
level of its preset, so on the average it is as loud as before, and the first one sets out from the preset as it is. All three are the listener's; a
factory preset leaves them alone. What it rests on: [Noctuary's docs/ARRANGEMENT.md](https://github.com/reneweller-coding/Noctuary/blob/master/docs/ARRANGEMENT.md).

**The bass swells and recedes** (31.12.2026). In the measured pieces the share of the lowest octaves moves by five decibels
from one part of a piece to another; here it lay at one level from end to end. It now swells and recedes on a course of
its own, slower than half a decibel a second. **Form** sets how far, **Rests** too.
The light and the width of the whole mix go such ways too, each its own: over 500 Hz up to 4 dB darker and 2 dB brighter, the
sides 1.5 dB narrower and wider, over minutes. Until now only new notes had a piece's light, and nothing its width.

**The journeys are composed anew** (31.12.2026). All 235 of them: along a course of energy and brightness with one height
after the middle, in steps of about equal size and two or three contrasts instead of a chain of the nearest presets; a
quiet, long end near the sound it began with; neighbours share most of their scales' tones (49 % of them before, 75 % now), and the
jump in loudness between them fell from 3.3 to 1.2 dB.

**The key of a journey's step is heard** (31.12.2026). The conductor stayed in the key it began in, whatever a step asked
for, and noticed a new tuning only with the next piece. Now it goes to the step's key together with its tuning.

**48 kHz and ASIO from the first start** (30.12.2026). The standalone opens at 48 kHz, and on Windows through ASIO:
Voicemeeter's output if Voicemeeter runs, else the ASIO driver of the device Windows plays through, else Windows' own
output as before. A choice made in the audio settings stays; where Voicemeeter was chosen and does not run, its output is
put aside until it does.

**The ground is a pedal** (30.12.2026). Under the harmonic frame the ground and the sub stand on the centre of the piece
in every preset, and the sub goes to a new centre in a dip instead of a slide. They had followed the lowest voice, 257
times an hour, and stood on the centre 55 % of the time.

**A new palette comes within twenty seconds on a busy computer too** (01.01.2027). While the host is stopped it waits for the
last grains of the palette before; the wait was counted in pauses, not in seconds, and could last over a minute.

## 1.2.0 (26.12.2026): the pictures see each note

**KaleidoscopeEnhanced plays along** (Settings, Score cues for a visualiser; as in Noctuary). On the same computer it is
told the key, a scene for every new preset, every note -- when it begins, glides, swells and ends, how loud it is and what
plays it -- and the mixer's eight layers, how loud and how bright each is. Off until you switch it on; the sound is the same
either way. A rendering with `--cues` writes the notes into a file beside them, `name.notes.tsv`.

**The menus look like the instrument**: the panel's colours and type instead of the toolkit's grey.

## 1.1.0 (25.12.2026): an instrument that explains itself, a night's listening, your own recordings

**Zodiacal explains itself.** Every one of its 311 knobs says in a sentence or two what it does to the sound and when to
turn it: along the bottom of the window as you point at it, with its value and what moves it. F1 opens the help, the page
in front knob by knob and the whole manual in chapters. A short tour shows the first steps.

**A manual**, as PDF beside the program and as a page: from the first sound to every knob.

**Undo.** Ctrl+Z takes back a knob, a preset or a row of the matrix, Ctrl+Y makes it again. A journey's step and the map
are no steps; undo begins anew behind them.

**Search.** Ctrl+K finds any knob, preset, journey or action. A knob's page opens and it lights up; "cutoff 800" sets it.

**Settings**, behind the cog: the picture behind the panel, the overview over the pages, the window's size, full screen.

**Zodiacal Journeys**, a program of its own, renders the journeys into WAV, FLAC, Ogg Vorbis or MP3, with a cue sheet, as
the instrument would play them: step, glide, key, cast and near events come from the same function in both. Your own
journeys are text files in Documents\Zodiacal\Journeys. zodi_render does the same with `--journey`.

**A night's listening** (Settings, Night and listening; as in Noctuary). A sleep timer; a night's curve that lets a long
journey sink by 3, 6 or 9 dB and come back before its end; quiet listening that keeps the bass at bedroom level. The last ten
minutes are always kept, F8 writes them to a file; it can record as FLAC or WAV. F6 likes what plays, F7 never wants it
again, and in the morning a list says what played when. When the graphics card fails, the standalone starts itself again and
plays on, the journey at its step.

**A journey has an end.** The 235 went round until somebody stopped them. Now a night ends with its last step, so that the
sleep timer can follow it and the night's curve knows when it is morning; the last preset plays on until you choose
otherwise. "Journeys begin again at their end" (Settings, Night and listening) brings the endless ones back.

**Five knobs less.** Length Jitter, Shape, Plateau, Burst and Pulse are gone from the panel. They shape single grains, and
the voices have been unbroken strands since 1.0: the knobs did next to nothing. Presets, projects and hosts keep them;
no preset sounds different for it.

**Your own recordings.** Choose a folder or files -- WAV, AIFF, FLAC, any rate -- with "My recordings ..." in the corner
of the map, or drop them on the panel, and they play in the palette's place: cut into excerpts, listened to and chosen
grain by grain on the sounding chord as the library's clips are. This works with no library at all. The project and your
presets remember the folder; it is only read, never written to. When it is gone the panel says so and the palette plays.

**Strands that keep to the chord.** A strand reads on in its recording for seconds, but it was chosen by the one place
it begins at; the recording could change its note on the way, die away or end. Now the whole stretch it will read is
looked at first. In eight presets of held, tonal sounds, a minute each and 7,282 strands before and after: 14.9 % of the
strands had more than a quarter of their power on notes outside the chord, now 0.05 %; 11.4 % died away by more than 6
dB, now 0.1 %; 11.5 % spent a tenth of their life or more past the end of their recording, now 0.7 %. The price is
variety: the recordings that only gave such strands are heard less, and those presets now play as if from three quarters
as many recordings as before. Two lose most: Night Canticle Ripple, and Night Canticle Basin, where one recording now
gives a third of the strands (a fifth before). More Variety, or a new Draw, brings others in. The loudness of the eight
stays within 1 dB of what it was.

**A part of the library is enough to play.** A palette draws from the clips that are on the disk. With the whole library
every preset draws the same clips as before. Noctuary's setup offers a starter library of 2 GB since its version 2.13.0:
it holds 270 of the 8,328 recordings Zodiacal reads, so choose the full one there.

**The panel says what is missing.** A palette whose recordings are not there was silently replaced by the one before,
under the old one's name. Now one line says what is missing and what plays instead, and how many recordings could not be
used.

**When the graphics card stops** -- a driver reset or update while playing -- the sound fades out in four seconds without a
click, the panel says why, and the standalone starts itself again (a plug-in asks for it). Before, it fell silent for good
without a word.

**Closing and changing the audio settings while a palette loads** is safe and quick. The card's memory could be freed
under a palette still on its way to it, closing could take long (46 seconds in a test, now a hundredth of one), and an
engine opened again could stay silent, taking a palette for loaded that had gone to the old one.

**Corrected.** Pace moves the chords as well as the notes. When a journey's step changes the key, the conductor comes home to
the new one, not to the key of the journey's first preset.

An error of the graphics card now has a line of its own under the header. In a window of the usual size there was no room
for it and it could not be read.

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
