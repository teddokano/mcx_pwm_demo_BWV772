/*
  J.S. Bach, Invention No. 1 in C major, BWV 772 -- complete
  (FRDM-MCXA153 / mcx-arduino-core, FlexPWM0 hardware output)

  All 22 bars, both voices, 52.8 seconds at quarter = 600ms. The score
  data in score_BWV772.h is generated from a MusicXML edition by
  extras/musicxml2score.py -- it is not typed in by hand, so what plays
  is what the edition says:

      python3 extras/musicxml2score.py extras/BWV_0772.xml --quarter-ms 600 > score_BWV772.h

  An invention is written for exactly two independent lines, which is what
  this hardware gives us: PWM0 sits on FlexPWM0 sm2 and PWM2 on sm1, so
  each holds its own pitch (pins sharing a submodule share its period
  register and could only ever play in unison).

  THE OCTAVE PROBLEM. The piece spans C2..C6 -- four octaves. A piezo
  sounder covers maybe two, so no single transposition fits: shift it far
  enough for the bass to speak and the treble lands at 8kHz+. So the two
  voices are shifted independently, by the amount that centres each on the
  1-5kHz band a piezo actually radiates:

      right hand  +2 octaves -> 1048..4188Hz
      left  hand  +3 octaves ->  520..3728Hz

  That folds the left hand up into the right hand's register: the voices
  now cross constantly and the counterpoint's intervals are displaced by
  an octave from what Bach wrote. It is the deliberate trade -- an
  audible bass line, at the cost of the registral separation between the
  parts. With a real speaker instead of a piezo, set both to 0 and hear
  it as written. musicxml2score.py prints the suggested shift per voice,
  weighted by how long each pitch actually sounds, so a single low note
  at a final cadence doesn't drag the whole voice upward.

  About the dissonances: these intervals are Bach's, not chosen to suit a
  buzzer. Passing sevenths and tritones on weak sixteenths are correct
  counterpoint, and on square waves they will beat audibly. That is the
  music, not a conversion error.

  Articulation is a compile-time switch, ARTICULATION_ENVELOPE:
    0 (default) hard gate -- full duty switched on and off in one write,
                with a short silence before each detached note. Crisp
                attacks, which is what a piezo wants.
    1           duty-cycle ramps -- soft attack, a dip rather than
                silence at slurred boundaries, fade-out into rests.
                Gentler, but it blurs the start of every note (see the
                note above ARTICULATION_ENVELOPE for why).
  Either way the converter slurs stepwise motion only -- leaps and
  repeated pitches are detached, because a slurred leap smears two notes
  into a siren.

  circuit:
  - right hand: piezo sounder on PWM0 (P3_11, FlexPWM0 sm2)
  - left  hand: piezo sounder on PWM2 (P3_9,  FlexPWM0 sm1)
  - PWM4 (sm0) is still free -- a three-part Sinfonia would fit.
  - To drive ONE sounder from both pins, do not tie the pins together
    (that is a short between two push-pull outputs): sum them through a
    resistor each, e.g. 1k from PWM0 and 1k from PWM2 into the sounder.

  engine based on the Arduino built-in example "toneMelody" by Tom Igoe
  https://docs.arduino.cc/built-in-examples/digital/toneMelody/

  Bach's music is public domain. This sketch is released under the MIT
  license -- see LICENSE.
*/

#include "pitches.h"

#define VOICE1_PIN        PWM0    // P3_11, FlexPWM0 sm2
#define VOICE2_PIN        PWM2    // P3_9,  FlexPWM0 sm1 (independent period)

// Per-voice transposition in octaves, applied at playback (see the header:
// four octaves of music will not fit a piezo's band in one piece). Set both
// to 0 to hear the piece as written -- which is what you want on a speaker.
// musicxml2score.py prints a suggestion for each voice.
#define VOICE1_OCTAVES    1
#define VOICE2_OCTAVES    1

/*
 *  ARTICULATION: 0 = hard gate (default), 1 = duty-cycle envelope.
 *
 *  The envelope version ramps the duty cycle at every note boundary. It
 *  is gentler, but it muddies the start of each note on a piezo, for two
 *  reasons:
 *    - during a ramp the pulse is very narrow, and a narrow pulse is
 *      spectrally rich -- on a resonator that reads as a smear of noise
 *      rather than a pitch, so each note begins with a scrape before it
 *      settles.
 *    - a slurred note starts from the previous note's dip (~55% duty)
 *      and swells up to full, so its beginning is a crescendo rather
 *      than an event. Over running sixteenths that blurs the line.
 *  Gating instead switches full duty on and off in one write, and gives
 *  detached notes a fixed GATE_GAP_MS of silence to begin from. Slurred
 *  notes simply keep sounding while the frequency changes.
 */
#define ARTICULATION_ENVELOPE  0
#define GATE_GAP_MS       25      // gate mode: silence before a detached note

// ---- envelope shape, only used when ARTICULATION_ENVELOPE is 1 ----
// (duty values are on analogWrite()'s default 8bit scale)
#define VOICE1_PEAK       128     // ~50% = square wave = loudest
#define VOICE2_PEAK       112     // a touch under voice 1, so entries stay audible
#define LEGATO_DIP_PCT    55      // duty dipped to, as a % of the voice's peak
#define ATTACK_MS         8       // silence -> peak at a note start
#define RELEASE_MS        30      // peak -> silence at a detached note end
#define LEGATO_FALL_MS    12      // peak -> dip into a slur
#define LEGATO_RISE_MS    12      // dip -> peak out of a slur
#define ENV_STEP_MS       2       // envelope update interval

// Durations in the generated score are already in milliseconds (the
// converter is told the tempo), so there are no note-value macros here.

#define REST  0

// legato = tie this note into the next one (no release, only a duty dip)
struct Note {
  int   pitch;
  int   duration;   // ms, envelope included -- a note occupies exactly this long
  bool  legato;
};

// The score itself: 477 notes, generated from extras/BWV_0772.xml. Included
// here, after struct Note, because that is the type its tables use.
#include "score_BWV772.h"

/*
 *  One voice = one PWM pin + its own score + its own envelope state.
 *
 *  A note is expanded into up to 4 "segments", each a linear duty ramp
 *  from whatever the duty currently is to a target, over a given time.
 *  A flat sustain is a ramp whose target equals its start, and a
 *  zero-length segment is an instant jump -- which is all the difference
 *  between the two articulations:
 *    envelope, note : {peak, rise} {peak, hold} {dip-or-0, fall}
 *    envelope, rest : {0, fall} {0, remainder}
 *    gate, note     : {peak, 0} {peak, hold} {0, 0} {0, gap}
 *    gate, rest     : {0, 0} {0, duration}
 *
 *  Segment boundaries are scheduled off the previous boundary's *nominal*
 *  end time, not off millis() at the moment it was noticed, so a late
 *  tick doesn't accumulate into tempo drift or let the two voices slide
 *  apart from each other -- in a canon at two beats, that is immediately
 *  audible.
 */
class Voice {
public:
  void begin(int pin, const Note *score, int count, int peak, int octaves, unsigned long now) {
    _pin    = pin;
    _score  = score;
    _count  = count;
    _peak   = peak;
    _shift  = octaves;
    _index  = 0;
    _duty   = 0;
    _done   = false;

    analogWrite(_pin, 0);
    startNote(now);
  }

  void update(unsigned long now) {
    if (_done)
      return;

    if ((long)(now - _segEnd) >= 0) {     // segment finished
      applyDuty(_segTarget);
      _segStart = _segEnd;                // schedule from the nominal end

      if (++_segIndex >= _segCount)
        startNote(_segStart);             // ... which advances to the next note
      else
        startSegment();

      return;
    }

    if ((long)(now - _lastStep) < ENV_STEP_MS)
      return;                             // don't hammer the PWM registers

    _lastStep = now;

    unsigned long elapsed = now - _segStart;
    applyDuty(_segFrom + (int)(((long)(_segTarget - _segFrom) * (long)elapsed) / (long)_segDur));
  }

  bool playing(void) const { return !_done; }

private:
  void startNote(unsigned long startAt) {
    if (_index >= _count) {
      applyDuty(0);
      _done = true;
      return;
    }

    const Note &note = _score[_index++];

    if (REST == note.pitch) {
#if ARTICULATION_ENVELOPE
      int fall = 0;

      if (_duty > 0)
        fall = (note.duration < RELEASE_MS) ? note.duration : RELEASE_MS;

      _segTargets[0] = 0;  _segDurs[0] = fall;
      _segTargets[1] = 0;  _segDurs[1] = note.duration - fall;
#else
      _segTargets[0] = 0;  _segDurs[0] = 0;              // cut, don't fade
      _segTargets[1] = 0;  _segDurs[1] = note.duration;
#endif
      _segCount = 2;
    } else {
      setPitch(note.pitch);

#if ARTICULATION_ENVELOPE
      int rise = (0 == _duty) ? ATTACK_MS : LEGATO_RISE_MS;
      int fall = note.legato ? LEGATO_FALL_MS : RELEASE_MS;
      int tail = note.legato ? ((_peak * LEGATO_DIP_PCT) / 100) : 0;
      int hold = note.duration - rise - fall;

      if (hold < 0)     // note too short for the full envelope: skip the sustain
        hold = 0;

      _segTargets[0] = _peak;  _segDurs[0] = rise;
      _segTargets[1] = _peak;  _segDurs[1] = hold;
      _segTargets[2] = tail;   _segDurs[2] = fall;
      _segCount = 3;
#else
      // Full duty for the whole note, then a fixed silence so the next
      // note has a beginning to hear. A slurred note never stops: only
      // its frequency changes, which is the one thing the gate cannot
      // articulate -- and does not need to.
      int gap  = note.legato ? 0 : GATE_GAP_MS;
      int hold = note.duration - gap;

      if (hold < 0) {   // note shorter than the gap: keep the note, drop the gap
        hold = note.duration;
        gap  = 0;
      }

      _segTargets[0] = _peak;                     _segDurs[0] = 0;      // on, at once
      _segTargets[1] = _peak;                     _segDurs[1] = hold;
      _segTargets[2] = note.legato ? _peak : 0;   _segDurs[2] = 0;      // off, at once
      _segTargets[3] = _segTargets[2];            _segDurs[3] = gap;
      _segCount = 4;
#endif
    }

    _segIndex = 0;
    _segStart = startAt;
    startSegment();
  }

  void startSegment(void) {
    _segFrom   = _duty;
    _segTarget = _segTargets[_segIndex];
    _segDur    = _segDurs[_segIndex];
    _segEnd    = _segStart + (unsigned long)_segDur;
    _lastStep  = _segStart;
  }

  // change pitch without stopping the wave. analogWriteFrequency() preserves
  // the pulse *width* in microseconds, not the duty *ratio*, so the duty has
  // to be re-asserted right after every frequency change.
  void setPitch(unsigned int frequency) {
    if (_shift > 0)
      frequency <<= _shift;
    else if (_shift < 0)
      frequency >>= -_shift;

    analogWriteFrequency(_pin, frequency);
    analogWrite(_pin, _duty);
  }

  void applyDuty(int duty) {
    if (duty == _duty)
      return;

    _duty = duty;
    analogWrite(_pin, duty);
  }

  int           _pin       = -1;
  const Note   *_score     = nullptr;
  int           _count     = 0;
  int           _peak      = 0;
  int           _shift     = 0;
  int           _index     = 0;
  int           _duty      = 0;
  bool          _done      = true;

  int           _segTargets[4] = { 0, 0, 0, 0 };
  int           _segDurs[4]    = { 0, 0, 0, 0 };
  int           _segCount  = 0;
  int           _segIndex  = 0;
  int           _segFrom   = 0;
  int           _segTarget = 0;
  int           _segDur    = 0;
  unsigned long _segStart  = 0;
  unsigned long _segEnd    = 0;
  unsigned long _lastStep  = 0;
};

Voice voice1;
Voice voice2;

void setup() {
  unsigned long now = millis();

  voice1.begin(VOICE1_PIN, voice1Score, sizeof(voice1Score) / sizeof(voice1Score[0]),
               VOICE1_PEAK, VOICE1_OCTAVES, now);
  voice2.begin(VOICE2_PIN, voice2Score, sizeof(voice2Score) / sizeof(voice2Score[0]),
               VOICE2_PEAK, VOICE2_OCTAVES, now);
}

void loop() {
  unsigned long now = millis();

  voice1.update(now);
  voice2.update(now);

  // both voices are state machines, so there is time left over here for
  // anything else the sketch wants to do.
}
