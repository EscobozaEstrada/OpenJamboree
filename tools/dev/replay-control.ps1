[CmdletBinding(DefaultParameterSetName='Keys')]
param(
    [Parameter(Mandatory)]
    [string]$GameDir,
    [Parameter(Mandatory, ParameterSetName='Keys')]
    [ValidatePattern('^(?:0x[0-9a-f]{1,2})(?:\+0x[0-9a-f]{1,2})*$')]
    [string]$Keys,
    [Parameter(ParameterSetName='Keys')]
    [ValidateRange(20, 5000)]
    [int]$HoldMs=200,
    [Parameter(ParameterSetName='Keys')]
    [ValidateRange(1, 30)]
    [int]$Repeat=1,
    [Parameter(Mandatory, ParameterSetName='Shot')]
    [switch]$Shot,
    [Parameter(Mandatory, ParameterSetName='Close')]
    [switch]$Close,
    [Parameter(ParameterSetName='Close')]
    [switch]$Wait
)
$ErrorActionPreference = 'Stop'
$work = (Resolve-Path -LiteralPath (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) '_work')).Path
$prefix = $work + [IO.Path]::DirectorySeparatorChar
$replay = Get-Item -LiteralPath $GameDir
if (!$replay.PSIsContainer -or !$replay.FullName.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Expected an isolated replay under the checkout''s _work directory'
}
for ($dir=$replay; $dir.FullName.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase); $dir=$dir.Parent) {
    if ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'The replay path contains a link' }
}
$name = if (Test-Path -LiteralPath (Join-Path $replay.FullName 'Jamboree.exe') -PathType Leaf) { 'Jamboree' } else { 'Recomp' }
$exe = Join-Path $replay.FullName "$name.exe"
$replayProcesses = @(Get-Process -Name $name -ErrorAction SilentlyContinue | Where-Object Path -eq $exe)
$processes = @($replayProcesses | Where-Object MainWindowHandle -ne ([IntPtr]::Zero))
if ($processes.Count -ne 1) { throw 'Expected exactly one running window for this replay' }
$process = $processes[0]
$log = Join-Path $replay.FullName "$name.log"
$logFile = Get-Item -LiteralPath $log
if ($logFile.LastWriteTimeUtc -lt $process.StartTime.ToUniversalTime() -or
    !(Select-String -LiteralPath $log -SimpleMatch 'background mode (off-screen' -Quiet)) {
    throw 'This replay must be running in background mode'
}

if (!('ReplayControl' -as [type])) {
    Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class ReplayControl {
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr window, uint message, IntPtr key, IntPtr data);
    [DllImport("user32.dll")] public static extern uint MapVirtualKeyW(uint code, uint type);
}
'@
}
$window = $process.MainWindowHandle
if ($Close) {
    if (![ReplayControl]::PostMessageW($window, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)) { throw 'Could not close the replay window' }
    if ($Wait) {
        # A relaunched window can exit before its parent. Give both the same shutdown deadline.
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        foreach ($replayProcess in $replayProcesses) {
            $remaining = [Math]::Max(0, 10000 - $deadline.ElapsedMilliseconds)
            if (!$replayProcess.WaitForExit([int]$remaining)) { throw 'The replay did not exit within 10 seconds' }
        }
        # The runtime rotates this log at launch. A renderer worker can finish logging after Exit.
        if (!(Select-String -LiteralPath $log -Pattern '^(?:\[\s*\d+(?:\.\d+)?\]\s*)?Exit\.$' -Quiet)) {
            throw 'The replay log does not show a clean exit'
        }
    }
    return
}
if ($Shot) {
    $captures = Join-Path $replay.FullName 'captures'
    if ((Test-Path -LiteralPath $captures) -and
        ((Get-Item -LiteralPath $captures).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'The replay capture path is a link'
    }
    $before = @(Get-ChildItem -LiteralPath $captures -Filter 'F7_*.png' -Name -ErrorAction SilentlyContinue)
    $Keys = '0x76'
    $HoldMs = 100
}
$codes = @($Keys.Split('+') | ForEach-Object { [Convert]::ToInt32($_, 16) } | Select-Object -Unique)
for ($i=0; $i -lt $Repeat; $i++) {
    if ($process.HasExited) { throw 'The replay closed before the input finished' }
    try {
        foreach ($code in $codes) {
            $scan = [ReplayControl]::MapVirtualKeyW($code, 0)
            if (![ReplayControl]::PostMessageW($window, 0x100, [IntPtr]$code, [IntPtr](1 -bor ($scan -shl 16)))) {
                throw 'Could not send key to the replay window'
            }
        }
        Start-Sleep -Milliseconds $HoldMs
    } finally {
        foreach ($code in $codes) {
            $scan = [ReplayControl]::MapVirtualKeyW($code, 0)
            [ReplayControl]::PostMessageW($window, 0x101, [IntPtr]$code, [IntPtr]([int64]0xC0000001 -bor ($scan -shl 16))) | Out-Null
        }
    }
    if ($i + 1 -lt $Repeat) { Start-Sleep -Milliseconds 650 }
}
if ($Shot) {
    $deadline = (Get-Date).AddSeconds(6)
    do {
        $file = Get-ChildItem -LiteralPath $captures -Filter 'F7_*.png' -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Length -and $_.Name -notlike '*.window.png' -and $_.Name -notin $before } |
            Select-Object -First 1
        if ($file) {
            # A completed PNG ends in IEND. The screenshot file is visible while the runtime writes it.
            try {
                $png = [IO.File]::OpenRead($file.FullName)
                try {
                    if ($png.Length -ge 12) {
                        $png.Position = $png.Length - 8
                        $trailer = New-Object byte[] 4
                        if ($png.Read($trailer, 0, 4) -eq 4 -and [Text.Encoding]::ASCII.GetString($trailer) -eq 'IEND') {
                            Write-Output $file.FullName
                            return
                        }
                    }
                } finally { $png.Dispose() }
            } catch [IO.IOException] {}
        }
        Start-Sleep -Milliseconds 100
    } while ((Get-Date) -lt $deadline)
    throw 'The replay did not produce a complete F7 capture'
}
