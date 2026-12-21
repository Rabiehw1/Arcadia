# SPDX-License-Identifier: GPL-2.0-or-later
# Checks one completed, unskipped Windows launch (the latest per game system).
# Use alongside the fullscreen recording and speaker checks in power-on.md.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ConsoleRoot,
    [ValidateSet('xbox','saturn','dreamcast','ps1','n64','gamecube','wii','ps2','ps3')][string[]]$Systems = @('xbox','saturn','dreamcast','ps1','n64','gamecube','wii')
)
$ErrorActionPreference = 'Stop'
foreach ($system in $Systems) {
    $logs = Join-Path $ConsoleRoot "$system/logs"
    $lines = @(Get-Content -LiteralPath (Join-Path $logs 'power-on.log'))
    $i = $lines.Count - 1
    while ($i -ge 0 -and $lines[$i] -notmatch ' (intro-delegated|intro-pending|intro-disabled) ') { $i-- }
    if ($i -lt 0) { throw "$system has no launch" }
    $app = @($lines[$i..($lines.Count-1)] | ForEach-Object {
        if ($_ -notmatch '^(\d+) ([a-z-]+) (\d+)$') { throw "Invalid launcher event $_" }
        [pscustomobject]@{ Tick=[long]$Matches[1]; Event=$Matches[2]; Process=[long]$Matches[3] }
    })
    if (($app.Event -join ' ') -ne 'intro-delegated controls-released emulator-start emulator-visible cover-down') {
        throw "$system unexpected launcher sequence $($app.Event)"
    }
    $child = $app[2].Process
    if (!$child -or $child -ne $app[3].Process -or $child -ne $app[4].Process -or
        $app[2].Tick -lt $app[1].Tick -or $app[4].Tick -lt $app[3].Tick) { throw "$system bad ownership or input order" }
    if ($system -eq 'n64') {
        $movie = @(Get-Content -LiteralPath (Join-Path $logs 'reality.log') | ForEach-Object {
            if ($_ -match 'Power On ([a-z-]+) tick=(\d+) window=(\d+)') {
                [pscustomobject]@{ Tick=[long]$Matches[2]; Event=$Matches[1]; Window=$Matches[3] }
            }
        })
        if (@($movie.Window | Select-Object -Unique).Count -ne 1 -or
            ($movie.Event -join ' ') -notmatch '^film-start boot-start (frame-ready |sound-ready )?film-ended audio-closed controls-released game-ready game-frame$') {
            throw 'Unexpected Reality startup'
        }
    } else {
        $movie = @(Get-Content -LiteralPath (Join-Path $logs 'startup.log') | ForEach-Object {
            if ($_ -match '^(\d+) ([a-z-]+) (\d+)$' -and [long]$Matches[3] -eq $child -and [long]$Matches[1] -ge $app[2].Tick) {
                [pscustomobject]@{ Tick=[long]$Matches[1]; Event=$Matches[2] }
            }
        })
        if (($movie.Event -join ' ') -ne 'boot-start film-start film-ended audio-closed controls-released game-ready') {
            throw "$system missing, duplicated or skipped opening $($movie.Event)"
        }
    }
    $start = ($movie | Where-Object Event -eq 'film-start').Tick
    $end = ($movie | Where-Object Event -eq 'film-ended').Tick
    if ($start -lt $app[2].Tick -or $end-$start -lt 8980 -or $end-$start -gt 9500) { throw "$system bad intro timing" }
    for ($j=1; $j -lt $movie.Count; $j++) {
        if ($movie[$j].Tick -lt $movie[$j-1].Tick) { throw "$system invalid handoff order" }
    }
    [pscustomobject]@{ System=$system; Process=$child; IntroMs=$end-$start; ReleaseMs=$movie[-1].Tick-$end }
}
