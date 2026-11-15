# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Run a PROFLOG=1 cartridge (with FULLRUN=1 it plays the whole game by
# itself) in LoopyMSE for a while, then close the emulator the way its
# window's close button does, so it writes the cart's SRAM to the .sav
# beside the ROM; tools/proflog.py reads that. A .sav left from an earlier
# run is deleted first: a finished run's log is kept across boots. No keys
# are sent and the window is never focused or raised.
#
# Take the shared LoopyMSE lock first (G:\Locks\README.md).
#
#   ./scripts/proflog_run.ps1 -Rom build\proflog.bin -Seconds 3000
param(
    [Parameter(Mandatory = $true)][string]$Rom,
    [int]$Seconds = 3000,
    [string]$LoopyMSEPath = $env:LOOPYMSE_PATH
)

$romFull = (Resolve-Path -LiteralPath $Rom -ErrorAction Stop).Path
$sav = [System.IO.Path]::ChangeExtension($romFull, ".sav")
if (-not $LoopyMSEPath) { $LoopyMSEPath = Join-Path $PSScriptRoot "..\..\emu" }
$exe = Join-Path $LoopyMSEPath "LoopyMSE.exe"
if (Test-Path -LiteralPath $sav) { Remove-Item -LiteralPath $sav }

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class ProflogWin {
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
"@

$p = Start-Process -FilePath $exe -WorkingDirectory $LoopyMSEPath `
    -ArgumentList "--cart", "`"$romFull`"" -PassThru
try {
    $t0 = Get-Date
    while (((Get-Date) - $t0).TotalSeconds -lt $Seconds -and -not $p.HasExited) {
        Start-Sleep -Seconds 5
    }
    if (-not $p.HasExited) {
        $p.Refresh()
        [void][ProflogWin]::PostMessage($p.MainWindowHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
        if (-not $p.WaitForExit(15000)) { Write-Output "the emulator did not close" }
    }
    Write-Output ("ran " + [int]((Get-Date) - $t0).TotalSeconds + " s")
} finally {
    if (-not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
}
if (Test-Path -LiteralPath $sav) { Write-Output "sav: $sav" } else { Write-Output "no .sav written" }
