#!/usr/bin/env python3
"""lps_check.py -- hold a MIDI stream to the rules this synth actually enforces.

    python3 tools/lps_check.py out/basic.wirelog
    python3 tools/lps_check.py out/*.wirelog --tick-hz 500

Takes wirelogs (or evlogs, with --evlog) and checks the invariants that separate
"plays correctly on a Loopy" from "looks like reasonable MIDI". Most of these
would pass on a General MIDI device and fail here.

Exit status is 1 if any check fails. Warnings do not fail the run; they are things
that are legal but almost always unintended.

Licence: GPL-2.0-or-later. See LICENSE.
"""

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lps_decode import read_wirelog, decode  # noqa: E402

NOTE_LO, NOTE_HI = 36, 96

# Raw voices per channel in each mode, halved (or quartered) by voices-per-note.
# Duplicated from lps_inst.h rather than parsed out of it, because this tool has
# to work on a stream captured from something that is not our library at all.
RAW_VOICES = {
    "4ch": (12, 8, 4, 8),
    "3ch_rhythm": (12, 8, 4, 0),
    "3ch": (12, 8, 4, 0),
    "1ch": (24, 0, 0, 0),
}


class Report:
    def __init__(self):
        self.fails = []
        self.warns = []

    def fail(self, msg):
        self.fails.append(msg)

    def warn(self, msg):
        self.warns.append(msg)


def load_layered(path):
    """Which programs cost double. Without programs.json we cannot know, and a
    polyphony check that assumes every preset is cheap would pass content that
    overruns the chip -- so say so rather than guessing."""
    try:
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError):
        return None
    return {p["prog"] for p in data["programs"] if p["layered"]}


def check(events, pairs, units, r, mode="4ch", layered=None, tick_hz=500,
          window_ms=100, truncated=False):
    caps = RAW_VOICES[mode]

    sounding = {ch: {} for ch in range(4)}  # note -> t of the note-on
    stranded = {ch: [] for ch in range(4)}  # doubled notes awaiting a channel clear
    prog = {ch: None for ch in range(4)}
    redundant = []
    events_seen = []
    peak = {ch: 0 for ch in range(4)}
    peak_at = {ch: (0, None) for ch in range(4)}

    for t, ch, kind, arg in events:
        events_seen.append((t, ch, kind, arg))
        if ch > 3:
            r.fail("t=%s: channel %d does not exist on this synth" % (t, ch))
            continue

        if kind == "on":
            # 1. A duplicate note-on allocates a second voice that no note-off
            #    can ever reach: the synth's note-off stops at the first match.
            #
            #    But it is not automatically a bug. Doubling a note is how these
            #    games make one sound louder than another, given binary velocity
            #    and no volume controller -- 39% of the retail effects surveyed
            #    do it (docs/retail-sfx.md). What makes it safe is that a program
            #    change afterwards kills every voice on the channel, layered
            #    copies included.
            #
            #    So the fault is not the duplicate. The fault is a duplicate that
            #    nothing ever cleans up, and that cannot be judged until the
            #    channel is either cleared or the log ends. Recorded here,
            #    resolved on a program change, and failed at the end if still
            #    outstanding.
            if arg in sounding[ch]:
                stranded[ch].append((t, arg, sounding[ch][arg]))
            sounding[ch][arg] = t

            if not NOTE_LO <= arg <= NOTE_HI:
                folded = arg
                while folded < NOTE_LO:
                    folded += 12
                while folded > NOTE_HI:
                    folded -= 12
                r.warn("t=%s: ch%d note %d is outside %d-%d; the synth will play "
                       "%d instead" % (t, ch, arg, NOTE_LO, NOTE_HI, folded))

            n = len(sounding[ch])
            if n > peak[ch]:
                peak[ch] = n
                peak_at[ch] = (t, prog[ch])

        elif kind == "off":
            # 2. A note-off for something that is not sounding is at best waste
            #    and at worst harmful: if another part has since taken the channel
            #    and is holding that pitch, this silences the wrong sound.
            if arg not in sounding[ch]:
                r.fail("t=%s: ch%d note-off for %d, which is not sounding"
                       % (t, ch, arg))
            else:
                del sounding[ch][arg]

        elif kind == "program":
            # 3. Program change is a channel-wide silence, not a patch swap. Any
            #    note-off that follows for a note it killed is a stale reference.
            #    Modelling that here is what makes check 2 meaningful across a
            #    program change.
            if arg >= 110:
                # Not a patch: the synth silences and then rejects it. Legal, and
                # the cheapest panic available -- but the instrument is unchanged.
                pass
            elif prog[ch] == arg:
                # Re-sending the current program is the effects-channel idiom:
                # it clears whatever was sounding AND selects the timbre, for two
                # bytes. Only worth warning about when nothing follows it, which
                # means the channel was silenced for nothing. Deferred, because
                # that cannot be known until the next event on this channel.
                redundant.append((t, ch, arg, len(events_seen)))
                prog[ch] = arg
            else:
                prog[ch] = arg
            sounding[ch].clear()
            # A program change kills every voice on the channel, so any doubled
            # note it was holding is now accounted for.
            stranded[ch] = []

        elif kind == "cc_ignored":
            r.warn("t=%s: ch%d CC %d does nothing on this synth (only CC 0x40 "
                   "is decoded)" % (t, ch, arg))
        elif kind in ("keypress_ignored", "chanpress_ignored"):
            r.warn("t=%s: ch%d %s is not implemented by this synth"
                   % (t, ch, kind.replace("_ignored", "")))

    # 4. Anything still held at the end of the log is a note that outlives the
    #    program. On this synth nothing decays it back to silence.
    #
    #    Unless the log was cut short. An emulator capture is a fixed slice of a
    #    ROM that is still running, so it will normally end mid-note -- failing on
    #    that would just be reporting where the stopwatch landed.
    note_end = r.warn if truncated else r.fail
    for ch in range(4):
        for note, since in sorted(sounding[ch].items()):
            note_end("stream ends with ch%d note %d still sounding (since t=%s)"
                     % (ch, note, since))
        # Doubled notes that were never cleared. These are the real fault: the
        # extra voice is unreachable by note number and nothing killed it.
        for t, note, first in stranded[ch]:
            note_end("t=%s: ch%d note %d struck again while sounding (since %s) "
                     "and the channel was never cleared afterwards -- the second "
                     "voice can never be turned off" % (t, ch, note, first))

    # A redundant program change that nothing follows silenced the channel for
    # nothing. One that IS followed by a note is the clear-and-select idiom.
    for t, ch, arg, idx in redundant:
        follows = any(e[1] == ch and e[2] == "on" and (e[0] or 0) - (t or 0) <= 200
                      for e in events_seen[idx:])
        if not follows:
            r.warn("t=%s: ch%d re-sent program %d with no note after it -- that "
                   "is a ~6 ms channel silence for nothing" % (t, ch, arg))

    # 5. Polyphony, evaluated against the program in force at the moment of the
    #    peak -- not a static number, because a layered preset costs double and
    #    twelve of the 110 presets are layered.
    for ch in range(4):
        if not peak[ch]:
            continue
        t, p = peak_at[ch]
        if layered is None:
            vpn = 2
            qualifier = " (assuming no layered preset; programs.json not found)"
        else:
            vpn = 4 if (p is not None and p in layered) else 2
            qualifier = " with program %s%s" % (p, " [LAYERED]" if vpn == 4 else "")
        cap = caps[ch] // vpn
        if peak[ch] > cap + 1:
            r.fail("t=%s: ch%d reached %d simultaneous notes against a cap of "
                   "%d%s -- the synth will steal voices audibly"
                   % (t, ch, peak[ch], cap, qualifier))
        elif peak[ch] > cap:
            r.warn("t=%s: ch%d reached %d simultaneous notes against a cap of "
                   "%d%s -- one over; the synth steals round-robin"
                   % (t, ch, peak[ch], cap, qualifier))

    # 6. Wire budget. One byte leaves per tick, so a window that holds more bytes
    #    than it has ticks is impossible on hardware -- if a log shows it, the log
    #    came from a model that is wrong about pacing.
    #
    #    Only meaningful at true millisecond resolution. A VSYNC-derived log
    #    buckets a whole frame into one timestamp, so every frame would look like
    #    an impossible burst; hence the units test rather than just `if pairs`.
    if units == "ms" and pairs:
        allowed = int(tick_hz * window_ms / 1000.0)
        times = [t for t, _ in pairs if t is not None]
        if times:
            i = 0
            worst = 0
            worst_at = 0
            for j, t in enumerate(times):
                while times[i] <= t - window_ms:
                    i += 1
                n = j - i + 1
                if n > worst:
                    worst, worst_at = n, t
            if worst > allowed:
                r.fail("t=%d: %d bytes in a %d ms window, but a %d Hz tick can "
                       "only carry %d -- this stream cannot be transmitted"
                       % (worst_at, worst, window_ms, tick_hz, allowed))

    return peak


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("logs", nargs="+")
    ap.add_argument("--mode", default="4ch", choices=sorted(RAW_VOICES))
    ap.add_argument("--tick-hz", type=int, default=500)
    ap.add_argument("--programs", default=None,
                    help="programs.json (default: alongside this script)")
    ap.add_argument("-q", "--quiet", action="store_true",
                    help="suppress warnings; failures are always shown")
    ap.add_argument("--truncated", action="store_true",
                    help="the log is a slice of a still-running program, so "
                         "notes held at the end are expected. Use for emulator "
                         "captures; never for host runs, which drain first.")
    args = ap.parse_args()

    progs_path = args.programs or os.path.join(
        os.path.dirname(os.path.abspath(__file__)), "programs.json")
    layered = load_layered(progs_path)
    if layered is None:
        print("note: %s not found -- polyphony checked without layered-preset "
              "costs. Run tools/lps_romscan.py to fix." % progs_path,
              file=sys.stderr)

    status = 0
    for path in args.logs:
        pairs, units = read_wirelog(path)
        d = decode(pairs)
        r = Report()
        peak = check(d.events, pairs, units, r, mode=args.mode,
                     layered=layered, tick_hz=args.tick_hz,
                     truncated=args.truncated)

        name = os.path.basename(path)
        if r.fails:
            status = 1
            for m in r.fails:
                print("FAIL %s: %s" % (name, m), file=sys.stderr)
        if r.warns and not args.quiet:
            for m in r.warns:
                print("warn %s: %s" % (name, m), file=sys.stderr)
        if not r.fails:
            print("ok   %s: %d bytes, %d events, peak poly %s"
                  % (name, len(pairs), len(d.events),
                     "/".join(str(peak[c]) for c in range(4))))
    return status


if __name__ == "__main__":
    sys.exit(main())
