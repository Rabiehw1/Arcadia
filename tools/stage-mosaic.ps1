# SPDX-License-Identifier: GPL-2.0-or-later
# Stage a user-provided development binary only in an isolated CMake preview.
param(
    [Parameter(Mandatory)][string]$Build,
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$Tag,
    [string]$Games,
    [string]$RuntimeDirectory
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $Build).Path
$exe=(Resolve-Path -LiteralPath $Executable).Path
if(!(Select-String -LiteralPath "$root\CMakeCache.txt" -Pattern '^ARCADIA_ISOLATED_PREVIEW:BOOL=ON$' -Quiet)){
    throw 'Use a dedicated Windows build configured with ARCADIA_ISOLATED_PREVIEW=ON.'
}
if(!(Test-Path -LiteralPath "$root\arcadia.exe" -PathType Leaf)){throw 'Build Arcadia first.'}
if((Split-Path $exe -Leaf) -ne 'mosaic.exe'){throw 'Expected a Mosaic desktop executable.'}
$profile=Get-Content -Raw -LiteralPath "$root\consoles\snes.json" | ConvertFrom-Json
if($profile.id -ne 'snes' -or !$profile.local_only -or $profile.exe -ne 'mosaic.exe'){throw 'Missing preview descriptor.'}
if($Games){$Games=(Resolve-Path -LiteralPath $Games).Path
    if(!(Test-Path -LiteralPath $Games -PathType Container)){throw 'Expected game folder.'}}
$dir=Join-Path $root 'consoles\snes'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$state=Join-Path $dir 'state.json'
$old=if(Test-Path -LiteralPath $state){Get-Content -Raw -LiteralPath $state | ConvertFrom-Json}
$id=[guid]::NewGuid().ToString('N')
$slot=New-Item -ItemType Directory -Path "$dir\install-$id"
Copy-Item -LiteralPath $exe -Destination $slot.FullName
if((Get-FileHash -LiteralPath $exe).Hash -ne (Get-FileHash -LiteralPath "$slot\mosaic.exe").Hash){throw 'Copy mismatch.'}
if($RuntimeDirectory){
    foreach($name in "libwinpthread-1.dll","libstdc++-6.dll","libgcc_s_seh-1.dll"){
        Copy-Item -LiteralPath (Join-Path $RuntimeDirectory $name) -Destination $slot.FullName
    }
}
$next=@{current=@{id=$id;tag=$Tag;package=$profile.package};previous=$old.current}
$utf8=New-Object System.Text.UTF8Encoding($false)
$tmp="$state.$id.tmp"
[IO.File]::WriteAllText($tmp,($next|ConvertTo-Json -Depth 4),$utf8)
if($old){[IO.File]::Replace($tmp,$state,"$state.$id.backup")}else{[IO.File]::Move($tmp,$state)}
# Existing library preferences belong to the user.
if($Games -and !(Test-Path -LiteralPath "$root\arcadia.json")){
    $library=@{folders=@{snes=@($Games)};download_covers=$false}
    [IO.File]::WriteAllText("$root\arcadia.json",($library|ConvertTo-Json -Depth 5),$utf8)
}
$slot.FullName
