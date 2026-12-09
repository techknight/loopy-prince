#!/usr/bin/env python3
"""lps_decode.py -- turn a stream of MIDI bytes into decoded events.

    python3 tools/lps_decode.py run.wirelog -o run.evlog
    python3 tools/lps_decode.py run.wirelog --stats

Input is a wirelog: one `t_ms HEX` line per byte, `#` comments ignored. That is
what the host harness writes and what tools/lps_capture.py recovers from an
emulator run, so the same decoder serves both.

Output is an evlog:

    # t_ms ch event arg
    0  0 program 108
    12 0 on 64
    260 0 off 64

Why the evlog is derived rather than emitted
--------------------------------------------
It would be easy to have the driver log "note on ch0 64" directly. Then there
would be two places that know what a note-on is -- the code that writes bytes and
the code that writes the log -- and they could disagree. Deriving the evlog from
the bytes means the byte stream is the single source of truth, and this decoder
is the one thing that can be wrong about it. It can be tested independently, and
is: the retail-game census runs real BIOS-authored streams through it.

The state machine mirrors UPD937_Core::process_midi_now (loopysound.cpp:156-236),
including the parts that are arguably wrong but are what the hardware does:

  - Running status is honoured; a data byte with no prior status is dropped.
  - Real-time bytes F8-FF are ignored and do NOT clear running status.
  - Other system messages (F0-F7) DO clear running status.
  - Note-on with velocity 0 is a note-off. This is the normal encoding here.
  - Program change and channel pressure take one data byte; everything else two.
  - Only CC 0x40 does anything. Every other controller is reported as ignored,
    because a controller in the stream is almost always a mistake worth seeing.

Licence: GPL-2.0-or-later. See LICENSE.
"""

import argparse
import sys
from collections import Counter

NOTE_LO, NOTE_HI = 36, 96


def read_wirelog(path):
    """Return (pairs, units) where pairs is [(t, byte)].

    `units` is "ms" for a host log and "byte_index" for one recovered from an
    emulator run -- the emulator does not timestamp its serial output, so those
    logs carry a position instead. Callers must not compute rates from an index;
    doing so just restates the byte count as though it were a measurement."""
    out = []
    units = "ms"
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for lineno, line in enumerate(f, 1):
            if line.startswith("#!units="):
                units = line[len("#!units="):].strip()
                continue
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.split()
            try:
                if len(parts) >= 2:
                    out.append((int(parts[0]), int(parts[1], 16)))
                else:
                    out.append((None, int(parts[0], 16)))
            except ValueError:
                raise SystemExit("%s:%d: cannot parse %r" % (path, lineno, line))
    return out, units


class Decoder:
    """Byte-at-a-time MIDI parser matching the synth's own."""

    def __init__(self):
        self.status = 0
        self.running = 0
        self.params = []
        self.in_sysex = False
        self.events = []
        self.warnings = []

    def feed(self, t, b):
        if b >= 0x80:
            if b == 0xF0:
                self.in_sysex = True
            elif b == 0xF7:
                self.in_sysex = False
            if b < 0xF8:
                # Channel and system-common messages set status. Running status
                # only survives for channel messages (< 0xF0).
                self.status = b
                self.running = b if b < 0xF0 else 0
                self.params = []
            # F8-FF: real-time. Swallowed without disturbing anything.
            return

        if self.in_sysex:
            return
        if self.status == 0:
            self.warnings.append((t, "data byte %02X with no status" % b))
            return

        self.params.append(b)
        hi = self.status >> 4
        want = 1 if hi in (0xC, 0xD) else 2
        if len(self.params) < want:
            return

        ch = self.status & 0x0F
        p = self.params
        self.params = []

        if hi == 0x8:
            self._emit(t, ch, "off", p[0])
        elif hi == 0x9:
            self._emit(t, ch, "on" if p[1] > 0 else "off", p[0])
        elif hi == 0xB:
            if p[0] == 0x40:
                self._emit(t, ch, "sustain", 1 if p[1] >= 0x40 else 0)
            else:
                self._emit(t, ch, "cc_ignored", p[0])
                self.warnings.append(
                    (t, "CC %02X on ch%d does nothing on this synth" % (p[0], ch))
                )
        elif hi == 0xC:
            self._emit(t, ch, "program", p[0])
        elif hi == 0xE:
            # The synth reads the MSB only; the LSB is discarded. Report what the
            # synth will actually act on, not what was sent.
            self._emit(t, ch, "bend", p[1])
        elif hi == 0xA:
            self._emit(t, ch, "keypress_ignored", p[0])
        elif hi == 0xD:
            self._emit(t, ch, "chanpress_ignored", p[0])

        # Running status: after a complete channel message the status persists.
        self.status = self.running

    def _emit(self, t, ch, ev, arg):
        self.events.append((t, ch, ev, arg))


def decode(pairs):
    d = Decoder()
    for t, b in pairs:
        d.feed(t, b)
    return d


def write_evlog(path, events):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# t_ms ch event arg\n")
        for t, ch, ev, arg in events:
            f.write("%s %d %s %d\n" % ("-" if t is None else t, ch, ev, arg))


def stats(d, pairs, units="ms"):
    """A census, not a validation -- lps_check.py does the validating. This is
    what you want when pointing the tool at a stream you did not generate."""
    ev = d.events
    print("bytes:  %d" % len(pairs))
    print("events: %d" % len(ev))
    if not ev:
        return

    kinds = Counter(e[2] for e in ev)
    print("kinds:  %s" % ", ".join("%s=%d" % kv for kv in sorted(kinds.items())))

    chans = Counter(e[1] for e in ev)
    print("channels used: %s" % ", ".join("ch%d=%d" % kv for kv in sorted(chans.items())))
    over = [c for c in chans if c > 3]
    if over:
        print("  WARNING: channels %s do not exist on this synth" % over)

    progs = sorted({e[3] for e in ev if e[2] == "program"})
    print("programs (%d distinct): %s" % (len(progs), progs))
    bad = [p for p in progs if p >= 110]
    if bad:
        print("  note: %s are >= 110 -- channel silence, not a patch change" % bad)

    notes = [e[3] for e in ev if e[2] in ("on", "off")]
    if notes:
        outside = sum(1 for n in notes if not NOTE_LO <= n <= NOTE_HI)
        print("note range: %d..%d" % (min(notes), max(notes)))
        if outside:
            print("  %d note(s) outside %d-%d -- the synth folds these by octaves"
                  % (outside, NOTE_LO, NOTE_HI))

    # Running status is the single biggest lever on wire cost, so measure whether
    # the source used it rather than assuming.
    status_bytes = sum(1 for _, b in pairs if b >= 0x80)
    msgs = len(ev)
    if msgs:
        print("status bytes: %d for %d messages (%.0f%% -- %s)" % (
            status_bytes, msgs, 100.0 * status_bytes / msgs,
            "running status in use" if status_bytes < msgs * 0.9 else "no running status"))

    if units == "byte_index":
        print("timing: unavailable (log is indexed by byte, not timestamped)")
    else:
        ts = [t for t, _ in pairs if t is not None]
        if len(ts) > 1 and ts[-1] > ts[0]:
            span = (ts[-1] - ts[0]) / 1000.0
            note = "" if units == "ms" else "  [frame resolution]"
            print("span: %.2f s, mean %.0f bytes/s (wire max 3125)%s"
                  % (span, len(pairs) / span, note))

    if d.warnings:
        seen = Counter(w for _, w in d.warnings)
        print("warnings:")
        for w, n in seen.most_common(8):
            print("  x%-5d %s" % (n, w))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wirelog")
    ap.add_argument("-o", "--out", help="write an evlog here")
    ap.add_argument("--stats", action="store_true", help="print a census of the stream")
    args = ap.parse_args()

    pairs, units = read_wirelog(args.wirelog)
    d = decode(pairs)

    if args.out:
        write_evlog(args.out, d.events)
        print("wrote %s (%d events from %d bytes)" % (args.out, len(d.events), len(pairs)))
    if args.stats or not args.out:
        stats(d, pairs, units)
    return 0


if __name__ == "__main__":
    sys.exit(main())
