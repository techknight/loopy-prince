#!/usr/bin/env python3
# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
"""The one way into the user's copy of Prince of Persia.

Every tool that reads anything from the game imports this module; nothing
else opens the files.  Each file is identified by its SHA-1 -- names and
directory layout are irrelevant -- and the set is refused, naming what was
found and what was expected, unless it is the one release this port is
built from: the v1.3 DOS release of 1992-04-02.  tools/pop_manifest.json
(names, sizes, SHA-1s -- no content) is the identity.

    from pop_files import Files
    files = Files.open()             # POP_DOS_DIR, default ../resources
    data = files.read('KID.DAT')
    exe  = files.exe()               # the uncracked PRINCE.EXE bytes

    python3 tools/pop_files.py --list
    python3 tools/pop_files.py --info
    python3 tools/pop_files.py --extract build/dos [NAME ...]
    python3 tools/pop_files.py --write-manifest EXE_SHA1

Sources accepted: a directory (searched recursively) or a .zip archive
(searched recursively, zips inside it included), or a directory containing
such a .zip; and floppy disk images (.img, .ima, .vfd, .dsk: FAT12) given
directly or found in either, whose files are read as if copied out (a
two-disk set's images in one directory make one copy).  Two copies of the same file (a cracked and an uncracked
executable, a duplicate DAT in another folder) are fine: the manifest names
the hash that counts.

The executable: the manifest pins the uncracked EXE (UNCRCKD.EXE in the
distribution this was built against); the cracked variants that ship next
to it are accepted with a warning, because their code differs only at the
copy-protection branch and the port skips that level anyway.  Which bytes
differ is recorded in the notes, not here.
"""
import hashlib
import io
import json
import os
import struct
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
MANIFEST_PATH = os.path.join(HERE, 'pop_manifest.json')

# The one release. Version string and dates as the files carry them.
RELEASE = 'Prince of Persia (DOS) v1.3, files dated 1992-04-02'

# The files the port reads, in the order they are worth listing.
NEEDED = [
    'PRINCE.EXE',
    'PRINCE.DAT', 'KID.DAT', 'GUARD.DAT', 'FAT.DAT', 'SKEL.DAT', 'SHADOW.DAT',
    'VIZIER.DAT', 'PV.DAT', 'VDUNGEON.DAT', 'VPALACE.DAT', 'TITLE.DAT',
    'LEVELS.DAT', 'GUARD1.DAT', 'GUARD2.DAT',
    'MIDISND1.DAT', 'MIDISND2.DAT', 'DIGISND1.DAT', 'DIGISND2.DAT',
    'DIGISND3.DAT', 'IBM_SND1.DAT', 'IBM_SND2.DAT',
]

# Executables the port accepts in place of the uncracked one, by SHA-1:
# the same v1.3 code with the copy-protection branch patched.
CRACKED_EXES = {
    '7210611da2ce0ca979eed16da881d52581bae5b4': 'PRINCE.EXE (cracked, 2 bytes differ)',
    'a0988951f372c69f6f09cad672f1c5fe05eccdc3': 'PRINCE_.EXE (cracked, 13 bytes differ)',
}

# Files of other releases that identify them, so the refusal can say which.
OTHER_RELEASES = {
    'c980f942fc7ad27cd42a40a64c75ba1d43513947': 'the 1990-08-23 release (PRINCE.EXE, 122,135 bytes)',
    '3ed9ac0d6483cfc3ffea3d5abf98983bd999c053': 'the 1990-08-23 release (PRINCE1.EXE, cracked)',
    # on TOSEC's disk images of the 1990 releases (v1.1 [a]; the French v1.0)
    'f2c77cffe75d6483a6f8346be48a0cc7d7297d2e': 'a 1990 release (PRINCE.EXE, 122,167 bytes)',
    'c9d4527fe3914b75be556c49baf06ef0583120d2': 'the French 1990 release (PRINCE.EXE, 122,295 bytes)',
}


class FilesError(Exception):
    """A problem with the game files; the message says exactly what."""


def find_dir():
    d = os.environ.get('POP_DOS_DIR')
    if not d:
        d = os.path.join(REPO, '..', 'resources')
    return os.path.abspath(d)


def _sha1(data):
    return hashlib.sha1(data).hexdigest()


class _Entry:
    """One candidate file: where it is and how to read it."""

    def __init__(self, name, where, size, reader):
        self.name = name        # upper-case base name
        self.where = where      # human-readable location
        self.size = size
        self._reader = reader
        self._sha1 = None

    def read(self):
        return self._reader()

    @property
    def sha1(self):
        if self._sha1 is None:
            self._sha1 = _sha1(self.read())
        return self._sha1


# Floppy disk images (TOSEC's .img and the like): raw FAT12 volumes. The
# boot sector's layout is used when it is sane; an image without one (some
# dumps of the original disks) is read with the standard layout for its
# size: bytes/sector, sectors/cluster, reserved sectors, FATs, root
# entries, sectors/FAT.
IMAGE_EXTS = ('.IMG', '.IMA', '.VFD', '.DSK')
FLOPPY_LAYOUTS = {
    163840: (512, 1, 1, 2, 64, 1),          # 160 KB
    184320: (512, 1, 1, 2, 64, 2),          # 180 KB
    327680: (512, 2, 1, 2, 112, 1),         # 320 KB
    368640: (512, 2, 1, 2, 112, 2),         # 360 KB
    737280: (512, 2, 1, 2, 112, 3),         # 720 KB
    1228800: (512, 1, 1, 2, 224, 7),        # 1.2 MB
    1474560: (512, 1, 1, 2, 224, 9),        # 1.44 MB
    2949120: (512, 2, 1, 2, 240, 9),        # 2.88 MB
}


def _scan_image(img, label, out):
    """Every file of a FAT12 floppy image, its folders searched too."""
    bps, spc, res, nfats, nroot = struct.unpack_from('<HBHBH', img, 11)
    spf = struct.unpack_from('<H', img, 22)[0]
    if not (bps in (512, 1024) and spc in (1, 2, 4, 8) and nfats in (1, 2) and nroot and spf):
        if len(img) not in FLOPPY_LAYOUTS:
            return                          # not a floppy image this can read
        bps, spc, res, nfats, nroot, spf = FLOPPY_LAYOUTS[len(img)]
    fat = img[res * bps:(res + spf) * bps]
    root = (res + nfats * spf) * bps
    data = root + nroot * 32
    csize = spc * bps

    def clusters(c):
        seen = set()
        while 2 <= c < 0xFF0 and c not in seen and c * 3 // 2 + 1 < len(fat):
            seen.add(c)
            yield c
            v = struct.unpack_from('<H', fat, c * 3 // 2)[0]
            c = v >> 4 if c & 1 else v & 0xFFF

    def read(c, size=None):
        b = b''.join(img[data + (k - 2) * csize:data + (k - 1) * csize] for k in clusters(c))
        return b if size is None else b[:size]

    def walk(raw, path, depth):
        for i in range(0, len(raw) - 31, 32):
            e = raw[i:i + 32]
            if e[0] == 0:
                break
            if e[0] == 0xE5 or e[11] == 0x0F or e[11] & 0x08:
                continue                    # deleted, a long name, the label
            name = e[0:8].decode('latin-1').rstrip()
            ext = e[8:11].decode('latin-1').rstrip()
            name = (name + ('.' + ext if ext else '')).upper()
            if name in ('.', '..'):
                continue
            clus = struct.unpack_from('<H', e, 26)[0]
            size = struct.unpack_from('<I', e, 28)[0]
            if e[11] & 0x10:
                if depth < 8:
                    walk(read(clus), path + name + '/', depth + 1)
                continue
            out.append(_Entry(name, label + '!' + path + name, size,
                              (lambda c=clus, s=size: read(c, s) if s else b'')))

    walk(img[root:data], '', 0)


def _scan_zip(path, label, out):
    zf = zipfile.ZipFile(path)
    for info in zf.infolist():
        if info.is_dir():
            continue
        base = os.path.basename(info.filename).upper()
        where = label + '!' + info.filename
        if base.endswith('.ZIP'):
            # A zip inside a zip (eXoDOS keeps the game one level down).
            _scan_zip(io.BytesIO(zf.read(info)), where, out)
            continue
        if base.endswith(IMAGE_EXTS):
            _scan_image(zf.read(info), where, out)
            continue
        out.append(_Entry(base, where, info.file_size,
                          (lambda zf=zf, info=info: zf.read(info))))


def _scan_dir(dirpath, out):
    for root, _dirs, names in os.walk(dirpath):
        for n in sorted(names):
            p = os.path.join(root, n)
            if n.lower().endswith('.zip'):
                _scan_zip(p, p, out)
            elif n.upper().endswith(IMAGE_EXTS):
                with open(p, 'rb') as fh:
                    _scan_image(fh.read(), p, out)
            else:
                out.append(_Entry(n.upper(), p, os.path.getsize(p),
                                  (lambda p=p: open(p, 'rb').read())))


class Files:
    def __init__(self, source, entries):
        self.source = source
        self.entries = entries          # every candidate found
        self.chosen = {}                # NEEDED name -> _Entry
        self.exe_note = None            # set when a cracked EXE stood in

    @classmethod
    def open(cls, where=None, verify=True):
        where = where or find_dir()
        entries = []
        if os.path.isdir(where):
            _scan_dir(where, entries)
        elif os.path.isfile(where) and where.lower().endswith('.zip'):
            _scan_zip(where, where, entries)
        elif os.path.isfile(where) and where.upper().endswith(IMAGE_EXTS):
            with open(where, 'rb') as fh:
                _scan_image(fh.read(), where, entries)
        else:
            raise FilesError(
                f'{where} is neither a directory, a .zip nor a disk image\n'
                f'  Point POP_DOS_DIR at the directory, zip or disk image holding your\n'
                f'  copy of {RELEASE} (a two-disk set: a directory with both images).')
        files = cls(where, entries)
        if verify:
            if not os.path.isfile(MANIFEST_PATH):
                raise FilesError(f'{os.path.relpath(MANIFEST_PATH, REPO)} is missing')
            files.verify_manifest(MANIFEST_PATH)
        return files

    def candidates(self, name):
        return [e for e in self.entries if e.name == name.upper()]

    def verify_manifest(self, path):
        with open(path, 'r', encoding='utf-8') as fh:
            want = json.load(fh)
        missing = []
        for w in want['files']:
            name = w['name']
            hit = None
            for e in self.candidates(name):
                if e.size == w['size'] and e.sha1 == w['sha1']:
                    hit = e
                    break
            if hit is None and name == 'PRINCE.EXE':
                # Any .EXE with the right hash counts (UNCRCKD.EXE is the
                # distribution's name for the uncracked one), then a crack.
                for e in self.entries:
                    if e.name.endswith('.EXE') and e.size == w['size'] and e.sha1 == w['sha1']:
                        hit = e
                        break
                if hit is None:
                    for e in self.entries:
                        if e.name.endswith('.EXE') and e.sha1 in CRACKED_EXES:
                            hit = e
                            self.exe_note = (f'using {e.where}: {CRACKED_EXES[e.sha1]}; '
                                             f'the uncracked executable is preferred')
                            break
            if hit is None:
                missing.append(w)
            else:
                self.chosen[name] = hit
        if missing:
            found = set()
            exe_want = next((w for w in want['files'] if w['name'] == 'PRINCE.EXE'), None)
            for e in self.entries:
                if not e.name.endswith('.EXE'):
                    continue
                if e.sha1 in OTHER_RELEASES:
                    found.add(OTHER_RELEASES[e.sha1])
                elif (e.name.startswith('PRINCE') and exe_want is not None
                      and e.sha1 != exe_want['sha1'] and e.sha1 not in CRACKED_EXES):
                    # a program of the game this does not know: not v1.3
                    found.add(f'{e.name} of another release ({e.size:,} bytes; '
                              f'v1.3\'s is {exe_want["size"]:,})')
            lines = [f'{self.source}: not a complete copy of {RELEASE}.',
                     '  Missing (by SHA-1; names do not matter):']
            for w in missing:
                lines.append(f'    {w["name"]:14} {w["size"]:8d}  {w["sha1"]}')
            if found:
                lines.append('  Found instead: ' + '; '.join(sorted(found)))
                lines.append('  This port is built from v1.3 only.')
            raise FilesError('\n'.join(lines))
        return True

    # --- reading ---------------------------------------------------------

    def read(self, name):
        key = name.upper()
        if key in self.chosen:
            return self.chosen[key].read()
        c = self.candidates(key)
        if not c:
            raise FilesError(f'{name}: not among the game files in {self.source}')
        return c[0].read()

    def exe(self):
        return self.read('PRINCE.EXE')

    def files(self):
        return [(n, self.chosen[n]) for n in NEEDED if n in self.chosen]

    # --- manifest --------------------------------------------------------

    def manifest(self, canonical_exe_sha1):
        out = []
        for name in NEEDED:
            cands = self.candidates(name)
            if name == 'PRINCE.EXE':
                cands = [e for e in self.entries
                         if e.name.endswith('.EXE') and e.sha1 == canonical_exe_sha1]
                if not cands:
                    raise FilesError(f'no executable with SHA-1 {canonical_exe_sha1}')
            if not cands:
                raise FilesError(f'{name}: not found in {self.source}')
            e = cands[0]
            out.append({'name': name, 'size': e.size, 'sha1': e.sha1})
        return {'release': RELEASE, 'files': out}


# --- CLI ---------------------------------------------------------------------

def main(argv):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--dir', help='directory or zip holding the game '
                    '(else POP_DOS_DIR, else ../resources)')
    ap.add_argument('--list', action='store_true', help='list the files the port uses and where each was found')
    ap.add_argument('--info', action='store_true', help='print the release and the executable in use')
    ap.add_argument('--extract', metavar='DIR', help='write the files (all, or the NAMEs given) into DIR')
    ap.add_argument('--write-manifest', metavar='EXE_SHA1',
                    help=f'write {os.path.relpath(MANIFEST_PATH, REPO)} from the files found; '
                         f'the argument is the SHA-1 of the executable to pin')
    ap.add_argument('names', nargs='*')
    a = ap.parse_args(argv)
    try:
        files = Files.open(a.dir, verify=a.write_manifest is None)
        if a.write_manifest is not None:
            m = files.manifest(a.write_manifest)
            with open(MANIFEST_PATH, 'w', encoding='utf-8', newline='\n') as fh:
                fh.write(json.dumps(m, indent=1) + '\n')
            print(f'wrote {MANIFEST_PATH} ({len(m["files"])} files)')
            return 0
    except FilesError as e:
        print(f'pop_files: {e}', file=sys.stderr)
        return 2
    if a.info:
        print(f'{"source":10} {files.source}')
        print(f'{"release":10} {RELEASE}')
        print(f'{"exe":10} {files.chosen["PRINCE.EXE"].where}'
              + (f'  ({files.exe_note})' if files.exe_note else '  (uncracked)'))
    if a.list:
        for name, e in files.files():
            print(f'{name:14} {e.size:8d}  {e.sha1}  {e.where}')
    if a.extract:
        os.makedirs(a.extract, exist_ok=True)
        for name, e in files.files():
            if a.names and name not in a.names:
                continue
            with open(os.path.join(a.extract, name), 'wb') as fh:
                fh.write(e.read())
            print(f'{name:14} {e.size:8d}')
    if not (a.info or a.list or a.extract):
        print(f'ok: {RELEASE} ({len(files.chosen)} files, from {files.source})'
              + (f'\nnote: {files.exe_note}' if files.exe_note else ''))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
