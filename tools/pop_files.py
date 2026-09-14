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
such a .zip.  Two copies of the same file (a cracked and an uncracked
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
        out.append(_Entry(base, where, info.file_size,
                          (lambda zf=zf, info=info: zf.read(info))))


def _scan_dir(dirpath, out):
    for root, _dirs, names in os.walk(dirpath):
        for n in sorted(names):
            p = os.path.join(root, n)
            if n.lower().endswith('.zip'):
                _scan_zip(p, p, out)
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
        else:
            raise FilesError(
                f'{where} is neither a directory nor a .zip\n'
                f'  Point POP_DOS_DIR at the directory (or zip) holding your copy of\n'
                f'  {RELEASE}.')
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
            for e in self.entries:
                if e.name.endswith('.EXE') and e.sha1 in OTHER_RELEASES:
                    found.add(OTHER_RELEASES[e.sha1])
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
