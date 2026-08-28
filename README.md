# mcx_pwm_demo_BWV772

*[日本語版はこちら](README.ja.md)*

**A demo sketch for
[mcx-arduino-core](https://github.com/teddokano/mcx-arduino-core). It drives
the first and the second voice from separate PWM pins, playing two-part
polyphony.**

[A demo video is available<br />
![demo](extras/youtube.png)](https://youtube.com/shorts/eucV-gJnHdA)

| Voice | Pin | FlexPWM submodule |
|---|---|---|
| Voice 1 (right hand) | `PWM0` | A153: sm2 chB (P3_11) / N947: sm2 chB (P2_3) |
| Voice 2 (left hand) | `PWM2` | A153: sm1 chB (P3_9) / N947: sm1 chB (P2_5) |

The music is J.S. Bach's Invention No. 1 in C major, BWV 772, all 22 bars.
An invention is written for exactly two independent lines, which is the
shape this hardware already has: two independent PWM channels. Verified on
real hardware on both FRDM-MCXA153 and FRDM-MCXN947.

`tone()` is not used. It toggles a GPIO from a CTIMER interrupt, so all it
can produce is a square wave that is either on or off — and only one of
them at a time. Here the PWM peripheral itself makes the sound, and the
**duty cycle is used as volume**. The CPU takes no part in generating the
waveform.

- pitch → `analogWriteFrequency(pin, frequency)` sets the PWM period to 1/frequency
- volume → `analogWrite(pin, duty)` (duty 128 ≈ 50% = square wave = loudest, 0 = silence)

Playback is a `millis()`-driven state machine; no `delay()`. That is what
makes two simultaneous voices possible, and it leaves `loop()` free for
whatever else the sketch wants to do.

## Why two voices can hold two different pitches

A FlexPWM period register belongs to a **submodule**, and channels A and B
share it. Two pins on the same submodule can therefore only ever play the
same frequency; independent pitches require crossing submodules.

| Logical pin | Physical pin (A153) | Submodule | ch | Period |
|---|---|---|---|---|
| `PWM0` / `PWM1` | P3_11 / P3_10 | sm2 | B / A | shared |
| `PWM2` / `PWM3` | P3_9 / P3_8 | sm1 | B / A | shared |
| `PWM4` / `PWM5` | P3_7 / P3_6 | sm0 | B / A | shared |

This sketch puts the right hand on `PWM0` (sm2) and the left hand on `PWM2`
(sm1). `PWM4` (sm0) is still free, so a three-part sinfonia would fit.

## How this differs from other polyphony demos

There is no shortage of demos that play several notes at once on a
microcontroller. In nearly all of them the CPU is what makes the sound, in
one of three ways.

| Approach | Example | Character |
|---|---|---|
| Toggle GPIOs from timer interrupts | [bhagman/Tone](https://github.com/bhagman/Tone) | voices = hardware timers: 3 on an Uno, 6 on a Mega, and those timers are then unavailable for anything else |
| One interrupt servicing many pins | [Arduino Tone Polyphony](https://diyelectromusic.com/2021/02/05/arduino-tone-polyphony/) | up to 12 voices on an Uno, but pitch accuracy degrades in the upper octaves, each pin is hard-wired to one note, and it eats the main loop |
| PWM as a DAC, synthesis in software | Mozzi, [ESP32Synth](https://github.com/danilogcrf2-oss/ESP32Synth) | any waveform and envelope you like; the output is mixed onto one pin and the CPU synthesises continuously |

This demo does none of those. **The PWM period register is the pitch.**

- **The CPU does nothing while a note sounds.** `loop()` is entirely free
  apart from an envelope update every 2ms.
- **Classic Arduino cannot do this at all**: `analogWrite()` is stuck at a
  fixed 490/980Hz there. The approach only becomes available on a core that
  exposes something like `analogWriteFrequency()`.
- The voice count is bounded by **submodules, not timers** (three on this
  chip).
- The score is generated from MusicXML. The existing converters
  ([musicxml_to_arduino](https://github.com/shvelo/musicxml_to_arduino),
  [XQuery/MusicXML to Arduino](https://en.wikibooks.org/wiki/XQuery/MusicXML_to_Arduino),
  and similar) mostly emit a single monophonic array for `tone()`.

This comes from a survey of mostly English-language sources and is not
exhaustive. It is not a claim of being first — only that this is not the
usual shape.

## What you need

| | Qty | |
|---|---|---|
| FRDM-MCXA153 **or** FRDM-MCXN947 | 1 | the same sketch runs on either |
| Piezo sounder | 2 | one per voice. Must be the passive type, with no oscillator built in |
| ~1kΩ resistor | (2) | only if you want both voices from a single sounder |
| USB cable | 1 | PC to MCU-Link; carries both programming and power |

**A self-driving buzzer with a built-in oscillator will not work.** Its
oscillator sounds at its own frequency and ignores the one you feed it, so
it cannot play pitches. Use a passive (externally driven) sounder, which
reproduces whatever waveform is applied to its terminals.

Why a single-sounder setup needs resistors is explained in the next section.

Different parts favour different registers, so if you do not like what you
hear, adjust the octave settings (see [Tuning by ear](#tuning-by-ear)).

## Wiring

![wiring](extras/wiring.png)

Two piezo sounders, each between a PWM pin and GND. That is all.

| | Pin |
|---|---|
| Right hand (upper voice) | `PWM0` = P3_11 |
| Left hand (lower voice) | `PWM2` = P3_9 |

To hear both voices from ONE sounder, **do not tie the two pins together** —
that is a short between two push-pull outputs. Sum them through a resistor
each (about 1kΩ from each pin into the sounder node) so that every pin only
ever drives its own resistor.

FRDM-MCXN947 uses the same logical pin names and the same wiring works
unchanged (`PWM0`=P2_3, `PWM2`=P2_5, backed by FlexPWM1 there).

## Build and upload

### With the Arduino IDE

#### If mcx-arduino-core is not installed yet

1. Add the core's index under **Preferences → Additional boards manager URLs**:

   ```
   https://raw.githubusercontent.com/teddokano/mcx-arduino-core/main/package_nxp_mcx_index.json
   ```

2. Open **Boards Manager**, search for `mcx`, and install mcx-arduino-core.

#### Once the core is installed

1. Open `mcx_pwm_demo_BWV772.ino` (open the whole folder — `pitches.h` and
   `score_BWV772.h` have to sit next to it).
2. Pick your board under **Tools → Board**:
   - `FRDM-MCXA153 (mcx-arduino-core)`
   - `FRDM-MCXN947 (mcx-arduino-core)`
3. Select the MCU-Link port under **Tools → Port**, then **Upload**.

Nothing in the sketch depends on which board it is. Selecting the other
board is the entire porting effort.

### With arduino-cli

```bash
arduino-cli compile -b nxp:mcx:frdm_mcxa153 .    # FRDM-MCXA153
arduino-cli compile -b nxp:mcx:frdm_mcxn947 .    # FRDM-MCXN947
```

```bash
arduino-cli upload -b nxp:mcx:frdm_mcxa153 -p /dev/cu.usbmodem<...> .
```

### Footprint

Flash/RAM is 41% / 20% on the A153 and 2% / 1% on the N947. The score is
`const`, so it lives in .rodata (flash) and costs no RAM.

## The music data

`score_BWV772.h` is generated from a MusicXML edition, not typed in by hand.

**That MusicXML is not included in this repository.** Bach's music is public
domain, but the encoded score is someone else's work, so this repo points at
where to get it rather than redistributing it:

- **Tobis Notenarchiv** <https://tobis-notenarchiv.de/wp/en/bach-archive/instrumental-works/keyboard-works/inventions/>

Since `score_BWV772.h` is already generated, **you do not need the MusicXML
just to play the piece**. You need it only to change the tempo, extract a
range of bars, or convert a different piece. In that case download the
MusicXML for Invention No. 1 (BWV 772), save it as `extras/BWV_0772.xml`,
and regenerate:

```bash
python3 extras/musicxml2score.py extras/BWV_0772.xml --quarter-ms 600 > score_BWV772.h
```

| Option | Default | Meaning |
|---|---|---|
| `--quarter-ms` | 600 | length of a quarter note in ms, i.e. the tempo |
| `--bars 1-8` | all | extract a range of bars |
| `--legato-max-step` | 2 | slur intervals up to this many semitones |
| `--pitches` | `pitches.h` | where the note-name macros are defined |

What the converter does:

- staff 1 → voice 1, staff 2 → voice 2. One PWM channel holds one pitch, so
  each staff is flattened to a single line (the upper staff keeps the
  highest note, the lower staff the lowest — the outer parts)
- tied notes are merged into one long note; grace notes are dropped
- gaps are filled with explicit rests, so both voices sum to the same total
- a note is slurred when it is followed with no gap by a different pitch
  within `--legato-max-step`. Repeated pitches and leaps are always
  detached — a slurred leap turns two notes into a siren
- it prints a suggested octave shift per voice, computed from the
  **geometric mean of the pitches weighted by how long each actually
  sounds** (going by the lowest note instead would let a single low note at
  a final cadence drag the whole voice up into a shriek)

The current data: 477 notes, all 22 bars, both voices exactly 52800ms.

## Piezo sounders and octave shifting

A piezo sounder is a resonator rather than a loudspeaker: it is loud only
in a narrow band around a few kHz. This piece, meanwhile, spans C2..C6 —
**four octaves**. No single transposition fits: shift it far enough for the
bass to speak and the treble lands above 8kHz.

So the shift is per voice.

```c
#define VOICE1_OCTAVES    1   // right hand
#define VOICE2_OCTAVES    1   // left hand
```

| Setting | Sounding | Character |
|---|---|---|
| both `1` (current) | RH 524–2094Hz / LH 130–932Hz | keeps Bach's octave relationship; sits on the low side |
| both `2` | RH 1048–4188Hz / LH 260–1864Hz | same relationship, one octave up |
| RH `2` / LH `3` | RH 1048–4188Hz / LH 520–3728Hz | folds the left hand up so it speaks; the voices then cross constantly and the intervals are displaced by an octave |
| both `0` | as written | what you want on a real speaker |

`musicxml2score.py` writes its per-voice suggestion (+2 and +3 for this
data) into the comment at the top of the generated header.

### Tuning by ear

**Piezo sounders differ from part to part — most resonate somewhere around
2-4kHz — so the same settings can sound quite different on your part.** A
register that rings on one sounder can be swallowed by another. Treat the
suggestion above as a starting point and find what you like by listening.

- try `VOICE1_OCTAVES` / `VOICE2_OCTAVES` ±1 first
- if the two voices are unbalanced, `VOICE1_PEAK` / `VOICE2_PEAK`
- if the articulation does not suit you, `GATE_GAP_MS` (larger = more staccato)

If the two voices use different sounders, giving them different shifts can
hold together better. The counterpoint's intervals get displaced by an
octave, but an inaudible line is worse than a displaced one.

## Articulation

```c
#define ARTICULATION_ENVELOPE  0
```

| Value | Method | Segments |
|---|---|---|
| `0` (default) | Gate. Full duty switched on and off in a single write, with `GATE_GAP_MS` of silence before a detached note | `{peak,0} {peak,hold} {0,0} {0,gap}` |
| `1` | Envelope. Duty ramps: soft attack, a dip of about 50% rather than silence at slurred boundaries, a fade-out into rests | `{peak,rise} {peak,hold} {dip,fall}` |

The envelope is gentler, but on a piezo it **muddies the start of every
note**:

- during a ramp the pulse is very narrow, and a narrow pulse is spectrally
  rich. A resonator renders that as noise rather than pitch, so each note
  begins with a scrape
- a slurred note starts from the previous note's dip, so every note begins
  as a small crescendo. Over running sixteenths that blurs the line

Either way a note occupies exactly its written value, so the tempo is
unaffected.

## What you can adjust

| Macro | Default | Meaning |
|---|---|---|
| `VOICE1_PIN` / `VOICE2_PIN` | `PWM0` / `PWM2` | output pins; they must be on different submodules |
| `VOICE1_OCTAVES` / `VOICE2_OCTAVES` | `1` / `1` | per-voice octave shift |
| `VOICE1_PEAK` / `VOICE2_PEAK` | `128` / `112` | duty while sounding, i.e. volume |
| `ARTICULATION_ENVELOPE` | `0` | gate / envelope |
| `GATE_GAP_MS` | `25` | silence before a detached note in gate mode; larger = more staccato |

The tempo is fixed at conversion time (`--quarter-ms`).

## Files

| File | |
|---|---|
| `mcx_pwm_demo_BWV772.ino` | the playback engine (state machine, envelope, transposition) |
| `score_BWV772.h` | generated score data. **Do not edit by hand** |
| `extras/musicxml2score.py` | MusicXML → `score_BWV772.h` converter |
| `extras/BWV_0772.xml` | the source score. **Not included in this repository** — see above for where to get it |
| `pitches.h` | note name → frequency macros (from the Arduino example) |
| `extras/wiring.png` / `extras/youtube.png` / `extras/js_bach.png` | images that go with this README |

`extras/` takes no part in the build. It holds the source score, the
converter and the README's figures. The name is the one the Arduino library
specification reserves for "a folder the IDE will not build", so it can ship
alongside the sketch without getting in the compiler's way. Only three files
are needed to build: `.ino`, `pitches.h` and `score_BWV772.h`.

## Notes on what you will hear

- **The dissonances are Bach's**, not conversion errors. Seconds, sevenths
  and tritones appear as passing sixteenths on weak beats, about 22% of the
  sounding time. Two square waves make them beat audibly.
- With the folded setting (`VOICE1_OCTAVES` < `VOICE2_OCTAVES`) the lower
  voice sounds above the upper one about 23% of the time. That is the
  unavoidable price of moving one voice by an octave.
- There are two 32nd notes, 75ms each. In gate mode, when a note is shorter
  than the gap, the gap is dropped and the note keeps its full value.

## Credits

- Music: Johann Sebastian Bach, Invention No. 1 in C major, BWV 772 (public domain)
- Score data available from [Tobis Notenarchiv](https://tobis-notenarchiv.de/wp/en/bach-archive/instrumental-works/keyboard-works/inventions/) (the MusicXML itself is not bundled here)
- The engine started from the Arduino built-in example [toneMelody](https://docs.arduino.cc/built-in-examples/digital/toneMelody/) by Tom Igoe
- `pitches.h` comes from that same example (public domain)
- `extras/js_bach.png` is an AI-generated illustration (made with ChatGPT), not a scan of a historical portrait
- This sketch is released under the MIT license — see [LICENSE](LICENSE)
