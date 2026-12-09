#!/bin/bash
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The reading loop: diff Ghidra's function list (build/decomp/functions.txt,
# from tools/ghidra/import.ps1) against what the notes cite, and refresh
# the seed census. Everything under build/ is derived from the game and
# stays there (gitignored); the notes live outside the repository
# (../notes/docs).
#
# Usage: scripts/dis.sh
#
set -e
SRC="$(cd "$(dirname "$0")/.." && pwd)"
cd "$SRC"
PY="${PYTHON:-python3}"

if [ ! -f build/decomp/functions.txt ]; then
    echo "no build/decomp/functions.txt: run tools/ghidra/import.ps1 first" >&2
    exit 1
fi

"$PY" tools/x86_seed.py
echo
"$PY" tools/cited.py build/decomp/functions.txt ../notes/docs/*.md README.md | head -40
