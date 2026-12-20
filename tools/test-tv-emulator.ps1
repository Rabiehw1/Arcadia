# SPDX-License-Identifier: GPL-2.0-or-later
# Run with PowerShell 7. Each invocation owns one game and a fresh profile.
# Never aim input at the desktop or an already-running emulator.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PreviewRoot,
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9-]+$')][string]$Console,
    [Parameter(Mandatory)][string]$Game,
    [Parameter(Mandatory)][string]$Sender,
    [ValidateRange(2,120)][int]$WarmupSeconds=9,
    [switch]$DuringOpening,
    [switch]$CheckReturn,
    [switch]$CheckResume,
    [switch]$RenderPanel,
    [ValidateRange(3,12)][int]$ReturnSteps=4,
    [string]$CaptureTool,
    [string]$SnapshotEncoder,
    [switch]$Visible
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $PreviewRoot).Path
$gamePath=(Resolve-Path -LiteralPath $Game).Path
$probe=(Resolve-Path -LiteralPath $Sender).Path
$profile=Join-Path $root "consoles/$Console"
$desc=Get-Content -LiteralPath "$profile.json" -Raw | ConvertFrom-Json
$state=(Get-Content -LiteralPath "$profile/state.json" -Raw | ConvertFrom-Json).current
if ($desc.id -cne $Console -or $state.id -notmatch '^[0-9a-f]{32}$' -or $desc.exe -notmatch '^[a-zA-Z0-9_-]+\.exe$') {throw 'Invalid console or install'}
$dir=Join-Path $profile "install-$($state.id)"
$exe=(Resolve-Path -LiteralPath (Join-Path $dir $desc.exe)).Path
if ($CaptureTool) {
    $capture=(Resolve-Path -LiteralPath $CaptureTool).Path
    $encoder=(Resolve-Path -LiteralPath $SnapshotEncoder).Path
}
$run=Join-Path ([IO.Path]::GetTempPath()) ("arcadia-tv-$Console-"+[guid]::NewGuid().ToString('N'))
$data=Join-Path $run 'data'
$logs=Join-Path $run 'logs'
foreach($folder in $data,$logs){[IO.Directory]::CreateDirectory($folder)|Out-Null}
foreach($file in $desc.initial_files.psobject.Properties){
    $path=[IO.Path]::GetFullPath((Join-Path $data $file.Name))
    if(!$path.StartsWith("$data\",[StringComparison]::OrdinalIgnoreCase)){throw 'Profile path escapes test data'}
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))|Out-Null
    $body=$file.Value -replace '(?im)^([_a-z ]*fullscreen[a-z_ ]*[ \t]*[:=][ \t]*)true[ \t]*$','${1}false'
    $body=$body -replace '(?im)^fullscreen = yes','fullscreen = no'
    [IO.File]::WriteAllText($path,$body)
}
if (!('ArcadiaTestWindow' -as [type])) {
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class ArcadiaTestWindow {
    public delegate bool Callback(IntPtr h, IntPtr data);
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int left,top,right,bottom; }
    [DllImport("user32.dll")] static extern bool EnumWindows(Callback fn, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint id);
    [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr h,int n);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h,out Rect r);
    [DllImport("user32.dll")] static extern IntPtr MonitorFromWindow(IntPtr h,uint flags);
    [DllImport("user32.dll")] static extern bool GetMonitorInfo(IntPtr h,ref Info i);
    [StructLayout(LayoutKind.Sequential)] struct Info { public int size; public Rect mon,work; public uint flags; }
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern bool PostMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint kind);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,Callback fn,IntPtr data);
    public static IntPtr Panel(uint pid, IntPtr parent) {
        long best=0; IntPtr result=parent;
        if (parent==IntPtr.Zero) return parent;
        EnumChildWindows(parent,(h,d)=>{
            uint owner;
            Rect r;
            if (GetWindowThreadProcessId(h,out owner)!=0 && pid==owner && IsWindowVisible(h) && GetWindowRect(h,out r)) {
                long area=(long)(r.right-r.left)*(r.bottom-r.top);
                if (area>=best) {best=area;result=h;}
            }
            return true;
        },IntPtr.Zero);
        return result;
    }
    public static bool SendKey(uint pid, IntPtr h, uint key, bool down) {
        uint owner;
        if(h==IntPtr.Zero || GetWindowThreadProcessId(h,out owner)==0 || owner!=pid) return false;
        uint state = 1u | (MapVirtualKey(key,0) << 16);
        if(key==40) state |= 0x01000000u;
        if(!down) state |= 0xc0000000u;
        return PostMessage(h,down?0x100u:0x101u,(IntPtr)key,(IntPtr)(int)state);
    }
    public static void RequestClose(uint pid) {
        var h = Largest(pid,false);
        uint owner;
        if (h!=IntPtr.Zero && GetWindowThreadProcessId(h,out owner)!=0 && owner==pid)
            PostMessage(h,0x10,IntPtr.Zero,IntPtr.Zero);
    }
    public static IntPtr Largest(uint pid,bool visible) {
        long best=0; IntPtr result=IntPtr.Zero;
        EnumWindows((h,d)=>{
            uint owner; GetWindowThreadProcessId(h,out owner);
            Rect r;
            if (pid==owner && (!visible || IsWindowVisible(h)) && GetWindowRect(h,out r)) {
                long area=(long)(r.right-r.left)*(r.bottom-r.top);
                if (area>best) {best=area;result=h;}
            }
            return true;
        },IntPtr.Zero);
        return result;
    }
    public static bool Borderless(IntPtr h) {
        Rect r; Info i=new Info(); i.size=Marshal.SizeOf(typeof(Info));
        return GetWindowRect(h,out r) && GetMonitorInfo(MonitorFromWindow(h,2),ref i)
            && (i.flags&1)!=0 && (GetWindowLong(h,-16)&0xc00000)==0 && r.left==i.mon.left && r.right==i.mon.right
            && r.top==i.mon.top && r.bottom==i.mon.bottom;
    }
}
'@
}
$info=[Diagnostics.ProcessStartInfo]::new($exe)
$info.WorkingDirectory=$dir
$info.UseShellExecute=$false
$info.CreateNoWindow=$true
if(!$Visible){$info.WindowStyle='Hidden'}
$info.Environment['ARCADIA_TV_SESSION']='1'
if ($Console -eq 'xbox') { $info.Environment['COPPERMINE_SHOT_DIR']=$run }
$argvList=@($desc.args)+@($desc.tv_fullscreen_args | Where-Object { $_ })
if ($DuringOpening) {
    if (!(Test-Path -LiteralPath "$dir/data/arcadia-startup-v1")){throw 'Build does not delegate the opening'}
    $argvList+=@('--arcadia-startup-v1',"$root\assets\branding\power-on.mp4",'0')
}
$argvList+=@($desc.game_args)
foreach($piece in $argvList){
    $info.ArgumentList.Add($piece.Replace('{game}',$gamePath).Replace('{data}',$data).Replace('{logs}',$logs).Replace('{install}',$dir))
}
Write-Host "Isolated test directory $run"
function Send-Disconnect {
    $until=[DateTime]::UtcNow.AddSeconds(35)
    do {
        if($child.HasExited){throw "Game exited with $($child.ExitCode)"}
        & $probe $child.Id
        if ($LASTEXITCODE -eq 0){return}
        Start-Sleep -Milliseconds 150
    }while([DateTime]::UtcNow -lt $until)
    throw 'No pause listener in the game process'
}
function Send-MenuKey([uint32]$Key) {
    if ($child.HasExited) {throw 'Game closed before Return to library'}
    $window=[ArcadiaTestWindow]::Largest($child.Id,$Visible.IsPresent)
    if ($RenderPanel) { $window=[ArcadiaTestWindow]::Panel($child.Id,$window) }
    foreach ($pressed in $true,$false){
        if (![ArcadiaTestWindow]::SendKey($child.Id,$window,$Key,$pressed)) {
            # An SDL menu can destroy its HWND on Enter down, before key up.
            if ($Key -eq 13 -and !$pressed -and $child.WaitForExit(3000)) {return}
            throw 'Lost test window'
        }
        Start-Sleep -Milliseconds 105
    }
    Start-Sleep -Milliseconds 110
}
function Save-Window([string]$label){
    if ($child.HasExited) {throw 'Game exited unexpectedly'}
    if ($label -ne 'before') {
        # A pending auto-reset signal means the native receiver did not consume
        # it in time. This zero-time wait clears only that failed test request.
        $event=[Threading.EventWaitHandle]::OpenExisting("Local\Arcadia.GameMenu.Pause.v1.$($child.Id)")
        try {
            if ($event.WaitOne(0)) {throw "Native menu loop did not consume $label"}
        } finally { $event.Dispose() }
    }
    $h=[ArcadiaTestWindow]::Largest($child.Id,$Visible.IsPresent)
    if (!$h.ToInt64()) {throw 'No game window'}
    $full=[ArcadiaTestWindow]::Borderless($h)
    Write-Host "$Console $label borderless=$full"
    if ($Console -eq 'xbox') {
        # Coppermine supports capturing its own framebuffer even when hidden.
        [IO.File]::WriteAllText("$run/shot.req",'')
        $expiry=[DateTime]::UtcNow.AddSeconds(3)
        while((Test-Path -LiteralPath "$run/shot.req") -and [DateTime]::UtcNow -lt $expiry){
            Start-Sleep -Milliseconds 50
        }
        if (Test-Path -LiteralPath "$run/shot.ppm"){
            Move-Item -LiteralPath "$run/shot.ppm" -Destination "$run/$label.ppm"
            if($encoder){& $encoder -loglevel error -i "$run/$label.ppm" -vf 'scale=560:-2' -frames:v 1 "$run/$label.png"}
        }
    } elseif ($capture -and $Visible) {
        $out=Join-Path $run $label
        $snap=Start-Process $capture -WindowStyle Hidden -ArgumentList @(('"'+$out+'"'),'2',$h.ToInt64(),$child.Id) -Wait -PassThru
        if($snap.ExitCode -ne 0 -or !(Test-Path "$out.bgr") -or !(Get-Item "$out.bgr").Length){throw 'No game-window frame'}
        $dims=(Get-Content "$out.frames" -First 1).Split(' ')
        & $encoder -loglevel error -f rawvideo -pixel_format bgra -video_size "$($dims[0])x$($dims[1])" -i "$out.bgr" -vf 'scale=560:-2' -frames:v 1 "$out.png"
        if($LASTEXITCODE){throw 'Frame conversion failed'}
    }
    if(!$full){throw 'Game window does not cover the primary monitor without a caption'}
}
$child=[Diagnostics.Process]::Start($info)
try {
    if ($DuringOpening) { Send-Disconnect }
    Start-Sleep -Seconds $WarmupSeconds
    if (!$DuringOpening) { Save-Window 'before'; Send-Disconnect }
    Start-Sleep -Milliseconds 1800
    Save-Window 'pause'
    if ($CheckResume) {
        Send-MenuKey 13
        Start-Sleep -Milliseconds 2200
        Save-Window 'resumed'
        Send-Disconnect
        Start-Sleep -Milliseconds 1800
        Save-Window 'reopened'
    }
    if ($CheckReturn) {
        # Begin partway through the menu. A second pause must retain the selection.
        Send-MenuKey 40
        Send-MenuKey 40
    }
    Send-Disconnect
    Start-Sleep -Milliseconds 1500
    Save-Window 'repeat'
    Write-Host 'Disconnect events delivered and consumed. Inspect menu and gameplay evidence before certifying.'
    if ($CheckReturn) {
        for ($step=2; $step -lt $ReturnSteps; ++$step) { Send-MenuKey 40 }
        Send-MenuKey 13
        if (!$child.WaitForExit(15000) -or $child.ExitCode -ne 0) {
            throw 'Could not verify the Return to library exit through directed keyboard input'
        }
        Write-Host "$Console clean menu exit after second request"
    }
} finally {
    if(!$child.HasExited){
        [ArcadiaTestWindow]::RequestClose($child.Id)
        if(!$child.WaitForExit(5000)){
            Write-Warning 'Test process did not close normally. Ending only this isolated process.'
            $child.Kill()
            [void]$child.WaitForExit(5000)
        }
    }
    $child.Dispose()
}
$setting=$desc.settings.fullscreen
if ($setting -and $desc.settings.file) {
    $savedPath=Join-Path $data $desc.settings.file
    $keyPattern=[regex]::Escape($setting.key)
    if (Test-Path -LiteralPath $savedPath) {
        $on="(?im)^\s*$keyPattern\s*[:=]\s*(true|yes|on|1)\b"
        if ((Get-Content -Raw -LiteralPath $savedPath) -match $on) {
            throw 'TV launch changed the desktop fullscreen preference'
        }
    }
}
