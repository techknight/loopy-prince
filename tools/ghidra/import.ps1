# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Headless Ghidra over the unpacked PRINCE.EXE: import it with the MZ
# loader as 16-bit real-mode x86, seed the entries the notes know, analyse,
# and export decompiled C, a listing and a gap report into build/decomp
# (gitignored: all of it is derived from the game).
#
# Ghidra and a JDK 21 are not part of this repository. Defaults look for
# them beside it (..\..\ghidra\ghidra_*, ..\..\jdk\jdk-*); override with
# -Ghidra / -Jdk or the GHIDRA_HOME / JAVA_HOME environment variables.
#
#   ./tools/ghidra/import.ps1            # first run: import + analyse + export
#   ./tools/ghidra/import.ps1 -Export    # rerun the export on the saved project
#   ./tools/ghidra/import.ps1 -Reseed    # re-run SeedEntries on the saved project, then export
#   ./tools/ghidra/import.ps1 -Fix       # FixNearCalls on the saved project, re-analyse (then -Export)
#
# A first import is: import.ps1; import.ps1 -Fix; import.ps1 -Export --
# the near-call fix changes the flow, and the export must follow the
# re-analysis of what it exposed.
#
param(
    [string]$Ghidra = $env:GHIDRA_HOME,
    [string]$Jdk = $env:JAVA_HOME,
    [switch]$Export,
    [switch]$Reseed,
    [switch]$Fix
)

$repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$work = Join-Path $repo ".."
if (-not $Ghidra) { $Ghidra = (Get-ChildItem (Join-Path $work "ghidra") -Directory -Filter "ghidra_*" | Select-Object -First 1).FullName }
if (-not $Jdk)    { $Jdk    = (Get-ChildItem (Join-Path $work "jdk")    -Directory -Filter "jdk-*"    | Select-Object -First 1).FullName }
if (-not (Test-Path (Join-Path $Ghidra "support\analyzeHeadless.bat"))) { Write-Error "Ghidra not found at '$Ghidra'"; exit 1 }
if (-not (Test-Path (Join-Path $Jdk "bin\java.exe"))) { Write-Error "JDK not found at '$Jdk'"; exit 1 }
$env:JAVA_HOME = $Jdk
$env:PATH = "$Jdk\bin;$env:PATH"

$bin = Join-Path $repo "build\prince_unpacked.exe"
if (-not (Test-Path $bin)) {
    python (Join-Path $repo "tools\pop_unpack.py") | Out-Null
}
$proj = Join-Path $repo "build\ghidra"
New-Item -ItemType Directory -Force $proj | Out-Null
$decomp = Join-Path $repo "build\decomp"
$scripts = Join-Path $repo "tools\ghidra"
# The hand-written entries, then the near-call targets tools/x86_seed.py
# found missing from the listing (build/decomp/seeds_calls.txt, when it
# exists): import, run scripts/dis.sh, re-run with -Reseed, repeat until
# the census finds nothing missing.
$entries = (Join-Path $repo "tools\x86_entries.txt") + ";" + (Join-Path $repo "build\decomp\seeds_calls.txt")

Push-Location $repo
try {
    $headless = Join-Path $Ghidra "support\analyzeHeadless.bat"
    if ($Export) {
        & $headless $proj prince -process prince_unpacked.exe -noanalysis -scriptPath $scripts `
            -postScript ExportDecomp.java $decomp -postScript ExportGaps.java $decomp
    } elseif ($Fix) {
        & $headless $proj prince -process prince_unpacked.exe -scriptPath $scripts `
            -postScript FixNearCalls.java
    } elseif ($Reseed) {
        # SeedEntries runs again after the analysis: the "non-returning
        # functions" analyzer re-flags what !returns cleared, so the
        # correction has to be the last word before the export.
        & $headless $proj prince -process prince_unpacked.exe -scriptPath $scripts `
            -preScript SeedEntries.java $entries `
            -postScript SeedEntries.java $entries `
            -postScript ExportDecomp.java $decomp -postScript ExportGaps.java $decomp
    } else {
        & $headless $proj prince -import $bin -overwrite `
            -loader MzLoader `
            -processor "x86:LE:16:Real Mode" -cspec default -scriptPath $scripts `
            -preScript SeedEntries.java $entries `
            -postScript ExportDecomp.java $decomp -postScript ExportGaps.java $decomp
    }
} finally {
    Pop-Location
}
