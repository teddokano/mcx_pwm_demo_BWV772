#!/usr/bin/env python3
"""
MusicXML -> mcx-arduino-core two-voice score tables.

Emits the `const Note voice1Score[]` / `voice2Score[]` arrays that
mcx_pwm_demo_BWV772.ino plays: one PWM pin per staff, durations in milliseconds,
plus the legato flags the duty-cycle envelope uses.

  python3 musicxml2score.py score.xml --quarter-ms 600 > score.inc

Conversions and the choices behind them:
  - staff 1 -> voice 1 (PWM0), staff 2 -> voice 2 (PWM2).
  - Each staff is flattened to ONE monophonic line, because one PWM
    channel can hold one pitch. Where a staff has a chord or two
    simultaneous voices, the upper staff keeps the highest note and the
    lower staff the lowest -- the outer parts, which is what carries the
    counterpoint.
  - Tied notes are merged into one long note; grace notes are dropped
    (they have no duration and would need their time stolen from a
    neighbour); ornament marks are ignored (they are not note data).
  - Gaps are filled with explicit rests so each voice's durations sum to
    the same total and the two stay in step.
  - legato = the next note follows with no gap, is a different pitch, and
    is no further away than --legato-max-step semitones. Repeated
    pitches are always detached (with no pitch change to hear, the
    envelope's re-attack is the only thing separating them), and so are
    leaps: slurring a leap smears the two notes into a siren. The
    default of 2 semitones slurs stepwise motion only, which is how
    Baroque sixteenth-note figuration wants to be articulated. Pass a
    large value to slur everything.
"""

import argparse
import math
import re
import sys
import xml.etree.ElementTree as ET
from fractions import Fraction

STEP_SEMITONES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
NOTE_NAMES = ['C', 'CS', 'D', 'DS', 'E', 'F', 'FS', 'G', 'GS', 'A', 'AS', 'B']


def midi_to_macro(midi):
    return 'NOTE_%s%d' % (NOTE_NAMES[midi % 12], midi // 12 - 1)


def load_pitch_table(path):
    text = open(path).read()
    return {m: int(f) for m, f in re.findall(r'#define\s+(NOTE_\w+)\s+(\d+)', text)}


def parse(path):
    """Return {staff: [event, ...]} with times measured in quarter notes."""
    root = ET.parse(path).getroot()
    if root.tag != 'score-partwise':
        sys.exit('only score-partwise MusicXML is supported (got <%s>)' % root.tag)

    events = []
    warnings = []

    for part in root.findall('part'):
        divisions = 1
        measure_start = Fraction(0)

        for measure in part.findall('measure'):
            number = measure.get('number', '?')
            pos = measure_start
            end_of_measure = measure_start
            prev_start = pos

            if measure.find('.//repeat') is not None:
                warnings.append('measure %s has a repeat mark -- not expanded' % number)

            for el in measure:
                if el.tag == 'attributes':
                    div = el.find('divisions')
                    if div is not None:
                        divisions = int(div.text)

                elif el.tag == 'backup':
                    pos -= Fraction(int(el.findtext('duration', '0')), divisions)

                elif el.tag == 'forward':
                    pos += Fraction(int(el.findtext('duration', '0')), divisions)

                elif el.tag == 'note':
                    if el.find('grace') is not None:
                        continue

                    dur = Fraction(int(el.findtext('duration', '0')), divisions)
                    chord = el.find('chord') is not None
                    start = prev_start if chord else pos

                    if el.find('rest') is not None:
                        midi = None
                    else:
                        p = el.find('pitch')
                        midi = (12 * (int(p.findtext('octave')) + 1)
                                + STEP_SEMITONES[p.findtext('step')]
                                + int(p.findtext('alter') or 0))

                    events.append({
                        'staff': int(el.findtext('staff', '1')),
                        'start': start,
                        'dur': dur,
                        'midi': midi,
                        'measure': number,
                        'tie_start': any(t.get('type') == 'start' for t in el.findall('tie')),
                    })

                    if not chord:
                        prev_start = pos
                        pos += dur
                        end_of_measure = max(end_of_measure, pos)

            measure_start = end_of_measure

    staves = {}
    for ev in events:
        staves.setdefault(ev['staff'], []).append(ev)
    return staves, warnings


def flatten(evs, keep_highest):
    """Collapse one staff to a monophonic, gapless line."""
    notes = [e for e in evs if e['dur'] > 0]
    notes.sort(key=lambda e: (e['start'], -(e['midi'] or -1)))

    picked = []
    for ev in notes:
        if picked and picked[-1]['start'] == ev['start']:
            prev = picked[-1]
            if prev['midi'] is None or ev['midi'] is None:      # a rest against a note
                if prev['midi'] is None:
                    picked[-1] = ev
                continue
            better = ev['midi'] > prev['midi'] if keep_highest else ev['midi'] < prev['midi']
            if better:
                picked[-1] = ev
            continue
        picked.append(ev)

    out = []
    for ev in picked:
        if out:
            prev = out[-1]
            end = prev['start'] + prev['dur']
            if ev['start'] < end:                                # overlap: truncate
                prev['dur'] = ev['start'] - prev['start']
                if prev['dur'] <= 0:
                    out.pop()
            elif ev['start'] > end:                              # gap: explicit rest
                out.append({'start': end, 'dur': ev['start'] - end, 'midi': None,
                            'measure': ev['measure'], 'tie_start': False})
        out.append(dict(ev))

    merged = []
    for ev in out:
        if (merged and merged[-1]['tie_start'] and merged[-1]['midi'] == ev['midi']
                and merged[-1]['start'] + merged[-1]['dur'] == ev['start']):
            merged[-1]['dur'] += ev['dur']
            merged[-1]['tie_start'] = ev['tie_start']
            continue
        merged.append(ev)

    return merged


def emit(name, line, quarter_ms, pitches, legato_max_step):
    rows = []
    bar = None
    for i, ev in enumerate(line):
        ms = int(round(float(ev['dur']) * quarter_ms))
        if ms <= 0:
            continue

        if ev['midi'] is None:
            macro = 'REST'
        else:
            macro = midi_to_macro(ev['midi'])
            if macro not in pitches:
                sys.exit('%s is outside pitches.h' % macro)

        nxt = line[i + 1] if i + 1 < len(line) else None
        legato = bool(nxt and nxt['midi'] is not None and ev['midi'] is not None
                      and nxt['midi'] != ev['midi']
                      and abs(nxt['midi'] - ev['midi']) <= legato_max_step
                      and nxt['start'] == ev['start'] + ev['dur'])

        if ev['measure'] != bar:
            bar = ev['measure']
            rows.append('\n  // bar %s' % bar)
        rows.append('  { %-9s %5d, %-5s },' % (macro + ',', ms, str(legato).lower()))

    return 'const Note %s[] = {%s\n};\n' % (name, '\n'.join(rows))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('xml')
    ap.add_argument('--quarter-ms', type=int, default=600, help='ms per quarter note')
    ap.add_argument('--bars', help='slice, e.g. 1-8')
    ap.add_argument('--legato-max-step', type=int, default=2,
                    help='slur intervals up to this many semitones (default 2 = stepwise only)')
    ap.add_argument('--pitches', default='pitches.h')
    args = ap.parse_args()

    pitches = load_pitch_table(args.pitches)
    staves, warnings = parse(args.xml)

    if sorted(staves) != [1, 2]:
        sys.exit('expected exactly 2 staves, found %s' % sorted(staves))

    lines = {s: flatten(staves[s], keep_highest=(s == 1)) for s in (1, 2)}

    if args.bars:
        lo, _, hi = args.bars.partition('-')
        wanted = {str(n) for n in range(int(lo), int(hi or lo) + 1)}
        lines = {s: [e for e in l if e['measure'] in wanted] for s, l in lines.items()}
        for line in lines.values():                              # rebase to bar 1's downbeat
            if line:
                offset = line[0]['start']
                for e in line:
                    e['start'] -= offset

    def total(line):
        return sum(int(round(float(e['dur']) * args.quarter_ms)) for e in line)

    def band(line):
        used = [pitches[midi_to_macro(e['midi'])] for e in line if e['midi'] is not None]
        return min(used), max(used)

    def centre(line):
        """Duration-weighted geometric mean pitch of a voice, in Hz.

        The plain min/max range is the wrong thing to aim at: one low note
        held once (BWV 772's final bass C2) drags the whole voice upward
        and leaves everything you actually hear shrill. Weighting by how
        long each pitch actually sounds puts the recommendation where the
        music spends its time.
        """
        num = den = 0.0
        for e in line:
            if e['midi'] is None:
                continue
            ms = float(e['dur']) * args.quarter_ms
            num += ms * math.log2(pitches[midi_to_macro(e['midi'])])
            den += ms
        return 2.0 ** (num / den) if den else 0.0

    def suggest(line):
        """Octaves of shift putting a voice's centre near 2.2kHz, the middle
        of a piezo sounder's useful 1-5kHz band (log scale)."""
        c = centre(line)
        return int(round(math.log2(2200.0 / c))) if c else 0

    report = ['generated by musicxml2score.py from %s' % args.xml.split('/')[-1],
              'quarter = %dms, slur up to %d semitones'
              % (args.quarter_ms, args.legato_max_step)]
    report += ['warning: %s' % w for w in warnings]

    for v in (1, 2):
        used = [e['midi'] for e in lines[v] if e['midi'] is not None]
        lo, hi = band(lines[v])
        sh = suggest(lines[v])
        report.append('voice %d: %3d notes, %6d ms, %s..%s (%d..%dHz, centre %dHz)'
                      % (v, len(lines[v]), total(lines[v]),
                         midi_to_macro(min(used)), midi_to_macro(max(used)),
                         lo, hi, round(centre(lines[v]))))
        report.append('         shift %+d -> %d..%dHz (centre %dHz)'
                      % (sh, lo * 2 ** sh, hi * 2 ** sh, round(centre(lines[v]) * 2 ** sh)))

    if total(lines[1]) != total(lines[2]):
        report.append('warning: voices differ in total length by %d ms'
                      % abs(total(lines[1]) - total(lines[2])))

    print('/*')
    for r in report:
        print(' *  %s' % r)
    print(' *')
    print(' *  Expects struct Note and the NOTE_* macros to be defined already;')
    print(' *  include this after pitches.h and the struct.')
    print(' */')
    print('#pragma once')
    print()
    print(emit('voice1Score', lines[1], args.quarter_ms, pitches, args.legato_max_step))
    print(emit('voice2Score', lines[2], args.quarter_ms, pitches, args.legato_max_step))

    for r in report:
        print(r, file=sys.stderr)


if __name__ == '__main__':
    main()
