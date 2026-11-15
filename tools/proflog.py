#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""Read a PROFLOG=1 build's frame-time log out of an SRAM dump.

    python3 tools/proflog.py SAVE [--vs OTHER] [--stopwatch SECONDS] [--events N]

A PROFLOG=1 cartridge (platform/lp_proflog.c) logs every game and cutscene
frame's time into the cart's SRAM; with FULLRUN=1 it plays the whole game
by itself. Dump the SRAM (or take LoopyMSE's .sav) and run this.

  --vs OTHER       compare with another log of the same build: whether
                   each level was played identically (its frames' hash)
                   and the times side by side, segment by segment and
                   room entry by room entry. SAVE is taken as the
                   console's, OTHER as LoopyMSE's.
  --stopwatch S    the seconds a stopwatch measured between the first and
                   the last press of A: the console's clock is checked
                   against it.
  --events N       how many of the slowest events to list (default 25).

The log is found by its magic, "PPLG", anywhere in the file, so a dump
with a header of its own works; a dump whose 16-bit words are swapped is
recognised and swapped back. Values are big-endian (SH-1).

Times are taken on the 2 ms tick: each is its length rounded down to the
tick, so a time printed here is the middle of its tick (+1 ms) and
averages carry the same correction. A game frame's budget is 83.3 ms
(100 ms while the kid's sword is out); a field is 16.7 ms.
"""
import struct
import sys

MAGIC = b"PPLG"
HDR = ">4sHHHHHHHHIII"
MARK = ">HHI"
SEG = ">HHHHIIIIIIIIIHH8H"
EVT = ">HBBIHHHH"
HIST = ["<18", "<34", "<50", "<68", "<84", "<100", "<134", ">=134"]
MARK_NAMES = {1: "A pressed", 2: "the whole game played (the ending starts)",
              3: "the name entry", 4: "a level restarted"}


def kind_name(k):
    if k == 0:
        return "title and demo"
    if 1 <= k <= 15:
        return "level %d" % k
    if k == 0x1E:
        return "time-out scene"
    if k == 0x1F:
        return "ending scene"
    if k == 0x20:
        return "intro scene"
    if k > 0x20:
        return "scene before level %d" % (k - 0x20)
    return "kind %#x" % k


def find_log(data):
    at = data.find(MAGIC)
    if at >= 0:
        return data, at
    if len(data) % 2:
        data += b"\0"
    sw = bytearray(len(data))
    sw[0::2] = data[1::2]
    sw[1::2] = data[0::2]
    sw = bytes(sw)
    at = sw.find(MAGIC)
    if at >= 0:
        print("(the dump's 16-bit words were swapped; read swapped back)")
        return sw, at
    sys.exit("no PPLG log in this file: not a PROFLOG=1 build's SRAM?")


def read(path):
    data, at = find_log(open(path, "rb").read())
    (magic, version, tick_us, seg_cap, nseg, evt_cap, nevt, mark_cap, nmark,
     lost, flags, now) = struct.unpack_from(HDR, data, at)
    if version != 1:
        sys.exit("log version %d: this reader knows 1" % version)
    off = at + struct.calcsize(HDR)
    marks = [struct.unpack_from(MARK, data, off + i * 8) for i in range(nmark)]
    off += mark_cap * 8
    segs = []
    for i in range(nseg):
        v = struct.unpack_from(SEG, data, off + i * 64)
        segs.append(dict(kind=v[0], late=v[1], entries=v[2], frames=v[4],
                         first=v[5], last=v[6], core=v[7], blit=v[8], total=v[9],
                         budget3=v[10], bytes=v[11], hash=v[12], max_core=v[13],
                         max_total=v[14], hist=list(v[15:23])))
    off += seg_cap * 64
    evts = []
    for i in range(nevt):
        k, fl, room, frame, core, blit, total, budget3 = struct.unpack_from(EVT, data, off + i * 16)
        evts.append(dict(kind=k, flags=fl, room=room, frame=frame, core=core,
                         blit=blit, total=total, budget3=budget3))
    tick = tick_us / 1000.0
    return dict(tick=tick, flags=flags, now=now, lost=lost, marks=marks,
                segs=segs, evts=evts, evt_cap=evt_cap)


def ms(ticks, tick, mid=True):
    return (ticks + (0.5 if mid else 0)) * tick


def clock(ticks, tick):
    s = ticks * tick / 1000.0
    return "%d:%05.2f" % (s // 60, s % 60)


def avg(s, key, tick, mid=True):
    n = s["frames"]
    return ms(s[key] / n, tick, mid) if n else 0.0


def evt_label(e):
    what = []
    if e["flags"] & 4:
        what.append("level load")
    if e["flags"] & 1:
        what.append("room %d entered" % e["room"])
    if e["flags"] & 2:
        what.append("late")
    return ", ".join(what)


def report(log, nev, stopwatch):
    t = log["tick"]
    print("log ran %s by the console's clock; %s" % (
        clock(log["now"], t),
        "the whole game was played" if log["flags"] & 1 else "the run did not reach the ending"))
    if log["flags"] & 2:
        print("A LEVEL RESTARTED: the run left its script there (see the marks)")
    print()
    print("marks:")
    for what, arg, tk in log["marks"]:
        print("  %s  %s%s" % (clock(tk, t), MARK_NAMES.get(what, "mark %d" % what),
                              (" (level %d)" % arg) if what == 4 else ""))
    presses = [tk for what, _, tk in log["marks"] if what == 1]
    if len(presses) >= 2:
        span = (presses[-1] - presses[0]) * t / 1000.0
        print("  first to last press of A: %.2f s by the console's clock" % span)
        if stopwatch:
            err = (span - stopwatch) / stopwatch * 100.0
            print("  the stopwatch said %.2f s: the console's clock is %+.3f%% off"
                  " (a stopwatch press is good to about 0.2 s)" % (stopwatch, err))
    print()
    print("segments (ms a frame; core = logic and drawing, blit = to the VDP,"
          " total = to the frame's display):")
    print("%-26s %6s %6s %6s %6s %6s %6s %6s %5s %5s %6s" % (
        "segment", "frames", "core", "blit", "total", "budget", "maxcor", "maxtot",
        "late", "rooms", "KB/fr"))
    for s in log["segs"]:
        n = s["frames"]
        print("%-26s %6d %6.1f %6.1f %6.1f %6.1f %6.0f %6.0f %5d %5d %6.1f" % (
            kind_name(s["kind"]), n, avg(s, "core", t), avg(s, "blit", t, False),
            avg(s, "total", t), (s["budget3"] / n / 3.0 * t) if n else 0,
            ms(s["max_core"], t), ms(s["max_total"], t), s["late"], s["entries"],
            s["bytes"] / n / 1024.0 if n else 0))
    print()
    print("total time per frame, by fields of 16.7 ms (ms):")
    print("%-26s " % "segment" + " ".join("%6s" % h for h in HIST))
    for s in log["segs"]:
        print("%-26s " % kind_name(s["kind"]) + " ".join("%6d" % h for h in s["hist"]))
    ev = log["evts"]
    print()
    print("%d events kept%s" % (len(ev), (", %d more lost past the cap of %d"
                                         % (log["lost"], log["evt_cap"])) if log["lost"] else ""))
    entries = sorted(ms(e["total"], t) for e in ev if e["flags"] & 1)
    if entries:
        print("room entries: %d, total %.0f ms median, %.0f min, %.0f max; %d over the budget" % (
            len(entries), entries[len(entries) // 2], entries[0], entries[-1],
            sum(1 for e in ev if e["flags"] & 1 and e["flags"] & 2)))
    loads = sorted(ms(e["total"], t) for e in ev if e["flags"] & 4)
    if loads:
        print("level loads: %d, %.0f ms median, %.0f max" % (len(loads), loads[len(loads) // 2], loads[-1]))
    print()
    print("the %d slowest events:" % nev)
    for e in sorted(ev, key=lambda e: -e["total"])[:nev]:
        print("  %-22s frame %5d  core %5.0f  blit %4.0f  total %5.0f ms  %s" % (
            kind_name(e["kind"]), e["frame"], ms(e["core"], t), ms(e["blit"], t, False),
            ms(e["total"], t), evt_label(e)))


def compare(con, emu):
    t = con["tick"]
    print()
    print("console against LoopyMSE (ms a frame; ratio = console / LoopyMSE):")
    print("%-26s %6s %6s %5s %7s %7s %6s %7s %7s %6s" % (
        "segment", "frames", "", "same", "core c", "core e", "ratio", "total c", "total e", "late c/e"))
    emu_segs = {s["kind"]: s for s in emu["segs"]}
    for s in con["segs"]:
        o = emu_segs.get(s["kind"])
        if not o:
            print("%-26s %6d  (not in the other log)" % (kind_name(s["kind"]), s["frames"]))
            continue
        same = "yes" if s["hash"] == o["hash"] and s["frames"] == o["frames"] else "NO"
        if not (1 <= s["kind"] <= 15):
            same = "-"
        fr = "%d" % s["frames"] if s["frames"] == o["frames"] else "%d/%d" % (s["frames"], o["frames"])
        cc, ce = avg(s, "core", t), avg(o, "core", t)
        print("%-26s %13s %5s %7.1f %7.1f %6.2f %7.1f %7.1f %3d/%d" % (
            kind_name(s["kind"]), fr, same, cc, ce, cc / ce if ce else 0,
            avg(s, "total", t), avg(o, "total", t), s["late"], o["late"]))
    pairs = {}
    for e in emu["evts"]:
        pairs[(e["kind"], e["frame"], e["flags"] & 5)] = e
    rows = []
    for e in con["evts"]:
        o = pairs.get((e["kind"], e["frame"], e["flags"] & 5))
        if o and e["flags"] & 5:
            rows.append((e, o))
    if rows:
        r = sorted(ms(e["total"], t) / ms(o["total"], t) for e, o in rows)
        print()
        print("room entries and level loads in both logs: %d; console / LoopyMSE total:"
              " %.2f median, %.2f min, %.2f max" % (len(rows), r[len(r) // 2], r[0], r[-1]))


def main():
    args = sys.argv[1:]
    vs = stopwatch = None
    nev = 25
    paths = []
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--vs":
            vs = args[i + 1]
            i += 2
        elif a == "--stopwatch":
            stopwatch = float(args[i + 1])
            i += 2
        elif a == "--events":
            nev = int(args[i + 1])
            i += 2
        elif a.startswith("--"):
            sys.exit(__doc__)
        else:
            paths.append(a)
            i += 1
    if len(paths) != 1:
        sys.exit(__doc__)
    log = read(paths[0])
    report(log, nev, stopwatch)
    if vs:
        compare(log, read(vs))


if __name__ == "__main__":
    main()
