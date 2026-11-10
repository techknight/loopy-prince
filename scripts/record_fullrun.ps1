# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Record a FULLRUN=1 cartridge playing the whole game in LoopyMSE: the
# emulator runs with --verbose (its log is the run's record for
# tools/fullrun_compare.py) while an OBS instance records LoopyMSE's own
# window and sound through ObsCtl (a script that takes "setup EXE", "start"
# and "stop"). The recording stops TailSeconds after the run's end marker
# (0xE417, the ending starting; the hall of fame's name entry after it waits
# for the pad). No keys are sent and the window is never focused or raised.
#
# Take the shared LoopyMSE lock first (G:\Locks\README.md).
#
#   ./scripts/record_fullrun.ps1 -Rom build\fullrun.bin -Log build\fullrun.log -ObsCtl ..\notes\obsctl.py
param(
    [Parameter(Mandatory = $true)][string]$Rom,
    [Parameter(Mandatory = $true)][string]$Log,
    [Parameter(Mandatory = $true)][string]$ObsCtl,
    [string]$LoopyMSEPath = $env:LOOPYMSE_PATH,
    [int]$MaxSeconds = 5400,
    [int]$TailSeconds = 60
)

$romFull = (Resolve-Path -LiteralPath $Rom -ErrorAction Stop).Path
$ctl = (Resolve-Path -LiteralPath $ObsCtl -ErrorAction Stop).Path
$logFull = if ([System.IO.Path]::IsPathRooted($Log)) { $Log } else { Join-Path (Get-Location).Path $Log }
if (-not $LoopyMSEPath) { $LoopyMSEPath = Join-Path $PSScriptRoot "..\..\emu" }
$exe = Join-Path $LoopyMSEPath "LoopyMSE.exe"

python $ctl nodevices
$p = Start-Process -FilePath $exe -WorkingDirectory $LoopyMSEPath `
    -ArgumentList "--verbose", "--cart", "`"$romFull`"" `
    -RedirectStandardOutput $logFull -RedirectStandardError "$logFull.err" `
    -PassThru -NoNewWindow
try {
    Start-Sleep -Seconds 1
    python $ctl setup LoopyMSE.exe
    python $ctl start
    $t0 = Get-Date
    $end = $null
    while (((Get-Date) - $t0).TotalSeconds -lt $MaxSeconds) {
        Start-Sleep -Seconds 5
        if ($p.HasExited) { Write-Output "the emulator exited"; break }
        if (-not $end) {
            $hit = Select-String -LiteralPath $logFull -Pattern "BM0_BUFFER_CTRL: E417" -SimpleMatch |
                Select-Object -Last 1
            # the end marker with no record after it (a record's word can be E417 too)
            if ($hit) {
                $after = Select-String -LiteralPath $logFull -Pattern "BM0_BUFFER_CTRL: FEED" -SimpleMatch |
                    Select-Object -Last 1
                if (-not $after -or $after.LineNumber -lt $hit.LineNumber) { $end = Get-Date }
            }
        } elseif (((Get-Date) - $end).TotalSeconds -ge $TailSeconds) {
            break
        }
    }
    python $ctl stop
    Write-Output ("run " + $(if ($end) { "ended" } else { "did not end" }) + " after " + [int]((Get-Date) - $t0).TotalSeconds + " s")
} finally {
    if (-not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
}
