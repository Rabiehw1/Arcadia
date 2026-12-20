# SPDX-License-Identifier: GPL-2.0-or-later
# Check the real Windows property and process contract without starting a stream.
param(
    [string]$Publisher="cmake-build-win/arcadia-tv-tests.exe",
    [string]$Observer="../Helios/cmake-build-win/test-tv-game.exe"
)
$ErrorActionPreference="Stop"
$library=(Resolve-Path -LiteralPath $Publisher).Path
$info=[Diagnostics.ProcessStartInfo]::new((Resolve-Path -LiteralPath $Observer).Path)
$info.Arguments="--observe"
$info.UseShellExecute=$false
$info.CreateNoWindow=$true
$info.WindowStyle="Hidden"
$info.Environment["HELIOS_TV_LAUNCHER"]=$library
$info.RedirectStandardOutput=$true
$worker=[Diagnostics.Process]::Start($info)
try {
    Start-Sleep -Milliseconds 200
    & $library --publish
    if ($LASTEXITCODE -ne 0) { throw "Library test failed with $LASTEXITCODE" }
    if (!$worker.WaitForExit(9500) -or $worker.ExitCode -ne 0) { throw "Helios missed a TV handoff" }
    $worker.StandardOutput.ReadToEnd()
} finally {
    $worker.Dispose()
}
