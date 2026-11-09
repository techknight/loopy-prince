# Prince of Persia for the Casio Loopy
# Copyright (C) 2026 Derek Quenneville
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Run an AUTOPILOT=1 cartridge in LoopyMSE until its script reaches the
# level's exit (the trace register's 0xE417) or -MaxSeconds pass, keeping
# the emulator's log for tools/autopilot_compare.py. No keys are sent and
# the window is never focused or raised.
#
# Take the shared LoopyMSE lock first (G:\Locks\README.md).
#
# Usage:
#   ./scripts/autopilot_run.ps1 -Rom build\ap_l1.bin -Log build\ap_l1.log [-MaxSeconds 400]

param(
    [Parameter(Mandatory = $true)]
    [string]$Rom,
    [Parameter(Mandatory = $true)]
    [string]$Log,
    [string]$LoopyMSEPath = $env:LOOPYMSE_PATH,
    [int]$MaxSeconds = 400
)

$romFull = (Resolve-Path -LiteralPath $Rom -ErrorAction Stop).Path
$logFull = if ([System.IO.Path]::IsPathRooted($Log)) { $Log } else { Join-Path (Get-Location).Path $Log }
if (-not $LoopyMSEPath) { $LoopyMSEPath = Join-Path $PSScriptRoot "..\..\emu" }
$exe = Join-Path $LoopyMSEPath "LoopyMSE.exe"
if (-not (Test-Path $exe)) {
    Write-Error "LoopyMSE.exe not found in '$LoopyMSEPath'. Pass -LoopyMSEPath or set LOOPYMSE_PATH."
    exit 1
}

$p = Start-Process -FilePath $exe -WorkingDirectory $LoopyMSEPath `
    -ArgumentList "--verbose", "--cart", "`"$romFull`"" `
    -RedirectStandardOutput $logFull -RedirectStandardError "$logFull.err" `
    -PassThru -NoNewWindow
if (-not $p) { exit 1 }
try {
    $t0 = Get-Date
    $done = $false
    while (-not $done -and ((Get-Date) - $t0).TotalSeconds -lt $MaxSeconds) {
        Start-Sleep -Seconds 5
        if ($p.HasExited) { Write-Output "the emulator exited (code $($p.ExitCode))"; break }
        # the exit marker: the script is over
        $hit = Select-String -Path $logFull -Pattern "BM0_BUFFER_CTRL: E417" -SimpleMatch -Quiet
        if ($hit) { $done = $true }
    }
    $secs = [int]((Get-Date) - $t0).TotalSeconds
    if ($done) { Write-Output "exit marker seen after $secs s" }
    else { Write-Output "no exit marker after $secs s" }
} finally {
    if (-not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
}
