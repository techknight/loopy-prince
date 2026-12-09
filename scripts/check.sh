#!/bin/bash
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Everything that must be green before a commit: the host build's selftests
# under the sanitisers, the committed goldens, and the guard against
# game-derived bytes in the tree. Extended as the milestones add checks
# (decoder selftests, cited.py non-regression).
#
# Usage: scripts/check.sh
#
set -e
SRC="$(cd "$(dirname "$0")/.." && pwd)"
cd "$SRC"

echo "== host selftest"
MAKE="$(command -v gmake || command -v make)"   # GNU make; gmake on macOS
"$MAKE" -s -f Makefile.host check

echo "== extraction against the game"
python3 tools/pop_files.py
python3 tools/pop_dat.py --selftest
python3 tools/pop_gfx.py --selftest
python3 tools/pop_levels.py --selftest
python3 tools/pop_tables.py --selftest
python3 tools/pop_seqtbl.py --selftest
python3 tools/pop_room.py --selftest
python3 tools/pop_sound.py --selftest
python3 tools/pop_audio.py --selftest --no-write
python3 tools/extract_pop.py --check

echo "== tree guard"
scripts/hooks/pre-commit --all

echo "== check.sh: all green"
