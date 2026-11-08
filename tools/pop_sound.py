#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""The game's sounds, read the way PRINCE.EXE loads and plays them
(notes/docs/sound.md): which archive supplies each id on the reference
set-up (Sound Blaster + Adlib), what kind of resource it is, and how long
it plays.

    python3 tools/pop_sound.py --list              # id -> archive, kind, length
    python3 tools/pop_sound.py --wav DIR           # the digitised ones as WAV
    python3 tools/pop_sound.py --smf DIR           # the tunes as .mid
    python3 tools/pop_sound.py --selftest / --write-golden

load_sounds_a 1000:0C63 (ids 0..43) opens ibm_snd1, midisnd1 (a MIDI
device), digisnd1 and digisnd3 (a Sound Blaster); load_sounds_b 1000:0D7B
(44..56) ibm_snd2, midisnd2, digisnd2; dat_lookup 1CC8:8AA5 searches the
archive opened last first. The resource's first byte is its type
(1CC8:6698): 1 digitised (u16 rate, u8 bits, u16 samples, u32 0, then
unsigned 8-bit samples), 2 a standard MIDI file (bit 7: loops), else the
PC speaker's list (u16 timer rate, then u16 value / u8 ticks entries).
"""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)

from pop_files import Files, FilesError  # noqa: E402
from pop_dat import Dat  # noqa: E402
import lps_smf  # noqa: E402

GOLDEN = os.path.join(REPO, 'test', 'golden', 'sound_sha1.txt')

# The archives each loader opens on the reference set-up, in opening
# order (the last wins a lookup).
SET1 = ['IBM_SND1.DAT', 'MIDISND1.DAT', 'DIGISND1.DAT', 'DIGISND3.DAT']
SET2 = ['IBM_SND2.DAT', 'MIDISND2.DAT', 'DIGISND2.DAT']
IDS = 58            # the tables DS:25EC / 2626 / 2660 are 58 long; 57 is never loaded


class Sound:
    def __init__(self, sid, archive, body):
        self.id = sid
        self.archive = archive
        self.body = body
        self.type = body[0]
        self.loops = bool(self.type & 0x80)     # 1CC8:682F / 6ADD: the resource restarts at its end
        if self.type & 1:
            self.kind = 'digi'
            self.rate, self.bits, self.samples = struct.unpack_from('<HBH', body, 1)
            self.pcm = body[10:10 + self.samples]
            self.ms = int(round(self.samples * 1000.0 / self.rate))
        elif self.type & 2:
            self.kind = 'midi'
            self.smf = body[1:]
            self.smf_played = played_smf(self.smf)
            self.ms = smf_end_ms(self.smf_played)
        else:
            # (IBM_SND1's ids 1, 11, 19..22 are a lone type byte: nothing)
            self.kind = 'speaker'
            self.rate = struct.unpack_from('<H', body, 1)[0] if len(body) >= 3 else 0
            self.ms = speaker_ms(body) if len(body) >= 3 else 0


# The sequencer's clock. 1CC8:6FD0 installs its interrupt 1CC8:70D7 at
# [327A] = 240 Hz through timer_install 1CC8:7392, which programs the PIT
# with floor(0x1234DD / rate) (the base at DS:34E6). Each interrupt adds
# the step [3280]:[3282] (MIDI ticks, 16.16) that 1CC8:7179 makes from the
# tempo with three truncating 16.16 divides (1CC8:7278):
#   floor(floor(256e6 / rate) * 65536 / floor(tempo * 256 / division)).
# A tempo event reaches 7179 through 1CC8:7248, which loads the meta's
# first byte into DL and the next two as a little-endian word, so the
# tempo the sequencer uses has its two low bytes swapped (0x0B71B0, 750000,
# plays as 0x0BB071, 766065). The default before any event, 500000 from
# [3325]:[3327], is passed whole. Measured in BizHawk (notes: title.md):
# tune 55 steps 2 + 40025/65536 ticks an interrupt, as this gives.
SEQ_RATE = 240
SEQ_HZ = 1193181.67 / (0x1234DD // SEQ_RATE)
SEQ_DEFAULT_TEMPO = 500000


def _fixdiv(a, b):
    return (a << 16) // b                               # 1CC8:7278


def seq_step(tempo, division):
    """MIDI ticks an interrupt, 16.16, for the tempo 7179 is given."""
    r1 = _fixdiv(tempo << 8, division << 16)
    r2 = _fixdiv(0x0F424000, SEQ_RATE << 16)
    return _fixdiv(r2, r1)


def played_tempo(tempo, division, from_event=True):
    """The microseconds a quarter note really lasts on the original's
    sequencer for a tempo event's value (or the default's)."""
    if from_event:
        tempo = (tempo & 0xFF0000) | ((tempo & 0xFF) << 8) | ((tempo >> 8) & 0xFF)
    step = seq_step(tempo, division)
    return int(round(division * 1e6 * 65536 / (step * SEQ_HZ)))


def played_smf(data):
    """The SMF with each tempo event holding the tempo the original plays
    (played_tempo); a file with no tempo at its start gets the default's
    played value as a first event. Format 0, one track, as every tune is."""
    division = struct.unpack('>H', data[12:14])[0]
    i = 14
    assert data[i:i + 4] == b'MTrk'
    n = struct.unpack('>I', data[i + 4:i + 8])[0]
    start = i + 8
    end = start + n
    out = bytearray(data)
    i = start
    status = 0
    first_tempo_at_zero = False
    t = 0
    while i < end:
        v = 0
        while True:
            b = data[i]
            i += 1
            v = (v << 7) | (b & 0x7F)
            if b < 0x80:
                break
        t += v
        b = data[i]
        if b == 0xFF:
            typ, ln = data[i + 1], data[i + 2]
            if typ == 0x51 and ln == 3:
                tempo = int.from_bytes(data[i + 3:i + 6], 'big')
                out[i + 3:i + 6] = played_tempo(tempo, division).to_bytes(3, 'big')
                if t == 0:
                    first_tempo_at_zero = True
            if typ == 0x2F:
                break
            i += 3 + ln
        elif b in (0xF0, 0xF7):
            i += 2 + data[i + 1]
        else:
            if b >= 0x80:
                status = b
                i += 1
            i += 1 if (status & 0xF0) in (0xC0, 0xD0) else 2
    if not first_tempo_at_zero:
        ev = b'\x00\xff\x51\x03' + played_tempo(SEQ_DEFAULT_TEMPO, division, False).to_bytes(3, 'big')
        out[start:start] = ev
        out[start - 4:start] = struct.pack('>I', n + len(ev))
    return bytes(out)


def smf_end_ms(data):
    """The end-of-track time through the tempo map (the sequencer
    1CC8:6FD0 / 70D7 reports the end there: 1CC8:682F clears [31A0])."""
    if data[:4] != b'MThd':
        raise ValueError('not a MIDI file')
    division = struct.unpack('>H', data[12:14])[0]
    i = 14
    assert data[i:i + 4] == b'MTrk'
    n = struct.unpack('>I', data[i + 4:i + 8])[0]
    i += 8
    end = i + n
    t = 0
    status = 0
    tempo = 500000
    us = 0.0
    last_t = 0
    while i < end:
        v = 0
        while True:
            b = data[i]
            i += 1
            v = (v << 7) | (b & 0x7F)
            if b < 0x80:
                break
        t += v
        us += (t - last_t) * tempo / division
        last_t = t
        b = data[i]
        if b == 0xFF:
            typ, ln = data[i + 1], data[i + 2]
            if typ == 0x51:
                tempo = int.from_bytes(data[i + 3:i + 6], 'big')
            if typ == 0x2F:
                break
            i += 3 + ln
        elif b in (0xF0, 0xF7):
            i += 2 + data[i + 1]
        else:
            if b >= 0x80:
                status = b
                i += 1
            i += 1 if (status & 0xF0) in (0xC0, 0xD0) else 2
    return int(round(us / 1000.0))


def speaker_ms(body):
    """The list's ticks at its timer rate: entries of u16 value, u8 ticks
    from +3; 0 ends, 1..0x12 are commands with no time of their own,
    above 0x12 a tone held `ticks` ticks (timer_isr_music 1CC8:6ADD;
    the commands are not read in full, R16)."""
    rate = struct.unpack_from('<H', body, 1)[0]
    i = 3
    ticks = 0
    while i + 3 <= len(body):
        v, d = struct.unpack_from('<HB', body, i)
        i += 3
        if v == 0:
            break
        if v > 0x12:
            ticks += d
    return int(round(ticks * 1000.0 / rate)) if rate else 0


def load(files):
    """id -> Sound for the reference set-up."""
    out = {}
    for archives, lo, hi in ((SET1, 0, 43), (SET2, 44, 56)):
        dats = []
        for name in archives:
            try:
                dats.append((name, Dat(files, name)))
            except FilesError:
                pass
        for sid in range(lo, hi + 1):
            for name, dat in reversed(dats):
                if 10000 + sid in dat.entries:
                    out[sid] = Sound(sid, name, dat.resource(10000 + sid))
                    break
    return out


def write_wav(path, s):
    with open(path, 'wb') as fh:
        n = len(s.pcm)
        fh.write(b'RIFF' + struct.pack('<I', 36 + n) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, s.rate, s.rate, 1, 8))
        fh.write(b'data' + struct.pack('<I', n) + s.pcm)


KIND_NONE, KIND_DIGI, KIND_MIDI, KIND_SPEAKER = 0, 1, 2, 3


def emit(sounds, path, stamp):
    """pop_audio.h / .c: per id the kind, the length in milliseconds
    (how long 1CC8:6723 reports it playing), and for the digitised ones
    the sample count and rate (the creak 1000:9852 rewrites the rate, so
    the core recomputes that one's length). The played data (the songs and
    the effects for the Loopy's synth) is baked separately (M4)."""
    kinds, ms, samples, rates, loops = [], [], [], [], []
    for sid in range(IDS):
        s = sounds.get(sid)
        if not s:
            kinds.append(KIND_NONE)
            ms.append(0)
            samples.append(0)
            rates.append(0)
            loops.append(0)
            continue
        kinds.append({'digi': KIND_DIGI, 'midi': KIND_MIDI, 'speaker': KIND_SPEAKER}[s.kind])
        loops.append(1 if s.loops else 0)
        ms.append(s.ms)
        samples.append(s.samples if s.kind == 'digi' else 0)
        rates.append(s.rate if s.kind == 'digi' else 0)
    h = [stamp, '#ifndef POP_AUDIO_H', '#define POP_AUDIO_H', '#include <stdint.h>',
         f'#define POP_SOUNDS {IDS}',
         '#define POP_SOUND_NONE 0', '#define POP_SOUND_DIGI 1', '#define POP_SOUND_MIDI 2', '#define POP_SOUND_SPEAKER 3',
         '/* sound id -> what plays it on the reference set-up (tools/pop_sound.py) */',
         f'extern const uint8_t pop_sound_kind[{IDS}];',
         '/* how long 1CC8:6723 reports it, in milliseconds (a digitised one: samples / rate; a tune: its end of track) */',
         f'extern const uint32_t pop_sound_ms[{IDS}];',
         f'extern const uint16_t pop_sound_samples[{IDS}];',
         f'extern const uint16_t pop_sound_rate[{IDS}];',
         '/* the resource restarts at its end (bit 7 of its type byte) */',
         f'extern const uint8_t pop_sound_loops[{IDS}];',
         '#endif']
    c = [stamp, '#include "pop_audio.h"',
         f'const uint8_t pop_sound_kind[{IDS}] = {{ ' + ', '.join(str(v) for v in kinds) + ' };',
         f'const uint32_t pop_sound_ms[{IDS}] = {{ ' + ', '.join(str(v) for v in ms) + ' };',
         f'const uint16_t pop_sound_samples[{IDS}] = {{ ' + ', '.join(str(v) for v in samples) + ' };',
         f'const uint16_t pop_sound_rate[{IDS}] = {{ ' + ', '.join(str(v) for v in rates) + ' };',
         f'const uint8_t pop_sound_loops[{IDS}] = {{ ' + ', '.join(str(v) for v in loops) + ' };']
    with open(path, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(h) + '\n')
    with open(path[:-2] + '.c', 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(c) + '\n')


def digest(sounds):
    h = hashlib.sha1()
    for sid in sorted(sounds):
        s = sounds[sid]
        h.update(f'{sid}:{s.archive}:{s.kind}:{s.ms}:'.encode())
        h.update(hashlib.sha1(s.body).hexdigest().encode())
    return h.hexdigest()


def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--wav', metavar='DIR')
    ap.add_argument('--smf', metavar='DIR')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--write-golden', action='store_true')
    ap.add_argument('--emit', metavar='FILE.h')
    a = ap.parse_args(argv)
    try:
        files = Files.open()
    except FilesError as ex:
        print(f'pop_sound: {ex}', file=sys.stderr)
        return 2
    sounds = load(files)
    if a.list:
        for sid in range(IDS):
            s = sounds.get(sid)
            if not s:
                print(f'{sid:3d}  -')
                continue
            extra = ''
            if s.kind == 'digi':
                extra = f'{s.rate} Hz, {s.samples} samples'
            elif s.kind == 'midi':
                extra = 'a MIDI file'
            else:
                extra = f'timer {s.rate} Hz'
            if s.loops:
                extra += ', loops'
            print(f'{sid:3d}  {s.archive:13} {s.kind:8} {s.ms:6d} ms  {extra}')
    if a.wav:
        os.makedirs(a.wav, exist_ok=True)
        for sid, s in sorted(sounds.items()):
            if s.kind == 'digi':
                write_wav(os.path.join(a.wav, f'snd{sid:02d}.wav'), s)
        print(f'wav -> {a.wav}')
    if a.smf:
        os.makedirs(a.smf, exist_ok=True)
        for sid, s in sorted(sounds.items()):
            if s.kind == 'midi':
                with open(os.path.join(a.smf, f'snd{sid:02d}.mid'), 'wb') as fh:
                    fh.write(s.smf)
        print(f'smf -> {a.smf}')
    if a.emit:
        emit(sounds, a.emit, '// DO NOT' + ' COMMIT: generated by tools/pop_sound.py from the archives.')
        print('wrote', a.emit)
    if a.selftest or a.write_golden:
        line = digest(sounds)
        if a.write_golden:
            with open(GOLDEN, 'w', encoding='utf-8', newline='\n') as fh:
                fh.write(line + '\n')
            print('wrote', GOLDEN)
        else:
            want = open(GOLDEN, encoding='utf-8').read().strip()
            if want != line:
                print(f'pop_sound selftest: FAIL\n  golden {want}\n  got    {line}')
                return 1
            print(f'pop_sound selftest: ok ({len(sounds)} sounds)')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
