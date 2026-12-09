#!/bin/bash
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Build the ROM.
#
# Locates the Wonderful Toolchain in either of the two places it normally
# lives, then builds. When the source tree is on a Windows drive (/mnt/...),
# the build runs against a WSL-native copy instead: drvfs is slow enough
# that copying the tree twice is still faster than compiling on it.
#
# Usage: scripts/build.sh [make args...]
#   With no arguments it is a release build, and also fills release/.
#
set -e

for d in /opt/wonderful "$HOME/wonderful"; do
    if [ -x "$d/toolchain/gcc-sh-elf/bin/sh-elf-gcc" ]; then
        WF="$d"
        break
    fi
done

if [ -z "$WF" ]; then
    echo "Wonderful Toolchain not found in /opt/wonderful or \$HOME/wonderful." >&2
    echo "Run scripts/setup-toolchain.sh first." >&2
    exit 1
fi

SRC="$(cd "$(dirname "$0")/.." && pwd)"

# GNU make 4.3+ (grouped targets); on macOS that is Homebrew's gmake.
MAKE="$(command -v gmake || command -v make || true)"

# The tools the build needs, checked here so a missing or old one is named
# instead of failing somewhere inside make. (README.md, "What you need".)
need() {
    echo "$1" >&2
    echo "See README.md, \"What you need\"." >&2
    exit 1
}
[ -n "$MAKE" ] || need "GNU make not found (4.3 or newer is needed)."
MAKEVER="$("$MAKE" --version 2>/dev/null | sed -n '1s/^GNU Make \([0-9]*\)\.\([0-9]*\).*/\1 \2/p')"
[ -n "$MAKEVER" ] || need "$MAKE is not GNU make; GNU make 4.3 or newer is needed (on macOS: brew install make, which installs gmake)."
set -- $MAKEVER "$@"
if [ "$1" -lt 4 ] || { [ "$1" -eq 4 ] && [ "$2" -lt 3 ]; }; then
    need "GNU make $1.$2 found at $MAKE; 4.3 or newer is needed (on macOS: brew install make, which installs gmake)."
fi
shift 2
command -v python3 >/dev/null || need "python3 not found (3.11 or newer is needed)."
python3 -c 'import sys; sys.exit(sys.version_info < (3, 11))' ||
    need "$(python3 --version 2>&1) found; Python 3.11 or newer is needed."
command -v dd >/dev/null || need "dd not found (coreutils)."

# The disc's directory, made absolute so the extractor finds it from the
# WSL-native work copy too (a fresh flag sentinel there makes make run the
# extraction again; a few seconds, and it keeps one rule for both trees).
export POP_DOS_DIR="$(realpath "${POP_DOS_DIR:-$SRC/../resources}")"

# Extract the disc's assets first, here in the source tree. The make args
# go to this step too, so a switch that changes extraction is not silently
# ignored.
"$MAKE" -C "$SRC" gen "$@"

case "$SRC" in
    /mnt/*)
        command -v rsync >/dev/null ||
            need "rsync not found (sudo apt install rsync): a tree on a Windows drive is built from a copy it makes."
        WORK="$HOME/.cache/loopy-prince-build"
        mkdir -p "$WORK"
        # Deliberately not --delete: obj/ lives here and is what makes an
        # incremental build incremental.
        rsync -a --exclude obj/ --exclude build/ --exclude '.git/' \
              "$SRC/" "$WORK/"
        "$MAKE" -C "$WORK" WONDERFUL_TOOLCHAIN="$WF" "$@"
        mkdir -p "$SRC/obj"
        for f in LoopyPrince.bin LoopyPrince-little-endian.bin obj/LoopyPrince.elf; do
            [ -f "$WORK/$f" ] && cp "$WORK/$f" "$SRC/$f"
        done
        ;;
    *)
        "$MAKE" -C "$SRC" WONDERFUL_TOOLCHAIN="$WF" "$@"
        ;;
esac

# A plain release build (no arguments) also files its ROM under release/
# by the No-Intro convention, the version from the newest v* tag (the one
# the splash shows): the native image, and the little-endian one of the
# same name in release/LittleEndian-for-MAME/. Builds with any switch are
# test builds and leave release/ alone.
[ "$#" -eq 0 ] || exit 0
TITLE="Prince of Persia (USA)"
VER="$(sed -n 's/^#define POP_VERSION "\(.*\)"$/\1/p' "$SRC/src/pop_gen/pop_version.h")"
[ -n "$VER" ] || VER=v0.0
NAME="$TITLE ($VER) (Aftermarket) (Unl).bin"
LE="$SRC/release/LittleEndian-for-MAME"
mkdir -p "$LE"
# An older version's copies go, each by its name, so the folder holds one.
for f in "$SRC/release/$TITLE (v"*") (Aftermarket) (Unl).bin" \
         "$LE/$TITLE (v"*") (Aftermarket) (Unl).bin"; do
    if [ -f "$f" ] && [ "$(basename "$f")" != "$NAME" ]; then
        rm -f -- "$f"
    fi
done
cp "$SRC/LoopyPrince.bin" "$SRC/release/$NAME"
cp "$SRC/LoopyPrince-little-endian.bin" "$LE/$NAME"
echo "release/$NAME (and release/LittleEndian-for-MAME/)"
echo "Made from your copy of the game: for your own cartridge, not to share."

# Whether this is the released ROM, byte for byte (tools/pop_releases.txt).
SUM="$(sha1sum "$SRC/LoopyPrince.bin" | cut -d' ' -f1)"
REL="$(awk -v s="$SUM" '$1 !~ /^#/ && $2 == s { print $1; exit }' "$SRC/tools/pop_releases.txt")"
if [ -n "$REL" ]; then
    echo "Identical to the released $REL ROM (sha1 $SUM)."
elif grep -q "^$VER " "$SRC/tools/pop_releases.txt"; then
    RELGCC="$(awk -v v="$VER" '$1 == v { print $3; exit }' "$SRC/tools/pop_releases.txt")"
    GCC="$("$WF/toolchain/gcc-sh-elf/bin/sh-elf-gcc" -dumpfullversion 2>/dev/null)"
    echo "Not identical to the released $VER ROM (sha1 $SUM). That is expected"
    echo "if the source has changed since $VER. If it has not, the likely"
    echo "cause is another sh-elf-gcc: $VER was built with $RELGCC, this with $GCC."
fi
