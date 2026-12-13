param(
    [Parameter(Mandatory=$true)]
    [string]$GameDir,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[a-z0-9][a-z0-9-]*$')]
    [string]$Checkpoint,
    [string]$CheckpointLibrary = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$work = (Resolve-Path -LiteralPath (Join-Path $root '_work')).Path
$replay = Get-Item -LiteralPath $GameDir
$workPrefix = $work + [IO.Path]::DirectorySeparatorChar
if (!$replay.PSIsContainer -or !$replay.FullName.StartsWith($workPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Capture a checkpoint from an isolated replay under the checkout''s _work directory'
}
$game = if (Test-Path -LiteralPath (Join-Path $replay.FullName 'Jamboree.ini') -PathType Leaf) { 'Jamboree' } else { 'Recomp' }
if (!(Test-Path -LiteralPath (Join-Path $replay.FullName "$game.ini") -PathType Leaf)) {
    throw 'No replay configuration found'
}
$save = Get-Item -LiteralPath (Join-Path $replay.FullName "${game}_data/save/user")
if (!$save.PSIsContainer) { throw 'The replay save path is not a directory' }
for ($dir = $save; $dir.FullName.StartsWith($workPrefix, [StringComparison]::OrdinalIgnoreCase); $dir = $dir.Parent) {
    if ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Replay directory is a link: $($dir.FullName)" }
}
function Assert-ClosedReplay {
    $exe = Join-Path $replay.FullName "$game.exe"
    $running = Get-Process -Name $game -ErrorAction SilentlyContinue
    if ($exe -in $running.Path) {
        throw 'Close the replay before capturing a checkpoint'
    }
    $lastLine = Get-Content -LiteralPath (Join-Path $replay.FullName "$game.log") -Tail 5 |
        Where-Object { $_.Trim() } | Select-Object -Last 1
    if ($lastLine -notmatch '(?:^|\]\s*)Exit\.$') { throw 'The replay log does not show a clean exit' }
}
Assert-ClosedReplay

$library = if ($CheckpointLibrary) { (Resolve-Path -LiteralPath $CheckpointLibrary).Path } else { Join-Path $work 'save-library' }
$checkpoints = Join-Path $library 'checkpoints'
$target = Join-Path $checkpoints $Checkpoint
if (Test-Path -LiteralPath $target) { throw "Checkpoint already exists: $Checkpoint" }
$names = 'bqSaveData', 'bqSaveData2'
$hashes = [ordered]@{}
foreach ($name in $names) {
    $file = Get-Item -LiteralPath (Join-Path $save.FullName $name)
    if ($file.PSIsContainer -or !$file.Length -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Invalid replay save: $name"
    }
    $hashes[$name] = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
}

$staging = Join-Path $checkpoints ([IO.Path]::GetRandomFileName())
New-Item -ItemType Directory -Path $staging -ErrorAction Stop | Out-Null
try {
    foreach ($name in $names) {
        Copy-Item -LiteralPath (Join-Path $save.FullName $name) -Destination $staging
    }
    Assert-ClosedReplay
    foreach ($name in $names) {
        $sourceHash = (Get-FileHash -LiteralPath (Join-Path $save.FullName $name) -Algorithm SHA256).Hash
        $stagedHash = (Get-FileHash -LiteralPath (Join-Path $staging $name) -Algorithm SHA256).Hash
        if ($sourceHash -ne $hashes[$name] -or $stagedHash -ne $hashes[$name]) {
            throw "Replay save changed during checkpoint capture: $name"
        }
    }
    $metadata = [ordered]@{ origin = $replay.Name; sha256 = $hashes } | ConvertTo-Json
    [IO.File]::WriteAllText((Join-Path $staging 'meta.json'), $metadata)
    [IO.Directory]::Move($staging, $target)
} finally {
    if (Test-Path -LiteralPath $staging -PathType Container) {
        foreach ($name in $names + 'meta.json') {
            $file = Join-Path $staging $name
            if (Test-Path -LiteralPath $file -PathType Leaf) { Remove-Item -LiteralPath $file }
        }
        Remove-Item -LiteralPath $staging
    }
}
Write-Output $target
