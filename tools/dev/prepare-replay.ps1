param(
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[a-z0-9][a-z0-9-]*$')]
    [string]$Checkpoint,
    [string]$RuntimeDir = (Join-Path (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) '_work\save-library') 'playthrough'),
    [string]$CheckpointLibrary = '',
    [switch]$ShareBinaries,
    # Place the replay close enough to the checkout for Vulkan's live shader tool lookup.
    [switch]$AtWorkRoot,
    [ValidateSet('opengl', 'vulkan')]
    [string]$Renderer
)
$ErrorActionPreference = 'Stop'
# the save library (checkpoints, runs) is local data in _work/save-library, not in git
$lib = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) '_work\save-library'
$library = if ($CheckpointLibrary) { (Resolve-Path -LiteralPath $CheckpointLibrary).Path } else { $lib }
$source = Join-Path (Join-Path $library 'checkpoints') $Checkpoint
$metadata = Get-Content -LiteralPath (Join-Path $source 'meta.json') -Raw | ConvertFrom-Json
$runtime = (Resolve-Path -LiteralPath $RuntimeDir).Path
$name = if (Test-Path -LiteralPath (Join-Path $runtime 'Jamboree.exe') -PathType Leaf) { 'Jamboree' } else { 'Recomp' }
$required = @("$name.exe", "${name}_code.dll")
$optional = @("$name.hints", 'SDL3.dll', 'openjamboree_build.json')
foreach ($file in $required) {
    if (!(Test-Path -LiteralPath (Join-Path $runtime $file) -PathType Leaf)) { throw "Missing replay runtime file $file" }
}
$saveNames = @('bqSaveData', 'bqSaveData2')
foreach ($file in $saveNames) {
    $path = Join-Path $source $file
    if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $metadata.sha256.$file) {
        throw "Checkpoint checksum failed for $file"
    }
}
$config = Get-Content -LiteralPath (Join-Path $runtime "$name.ini")
$dumpSetting = @($config | Where-Object { $_ -match '^\s*game_dump\s*=' })
if ($dumpSetting.Count -ne 1) { throw 'The selected runtime must have one game_dump setting' }
$dumpPath = ($dumpSetting[0] -split '=', 2)[1].Trim()
if (-not [IO.Path]::IsPathRooted($dumpPath)) {
    $dumpPath = (Resolve-Path -LiteralPath (Join-Path $runtime $dumpPath)).Path
}
$config = $config | ForEach-Object { if ($_ -match '^\s*game_dump\s*=') { "game_dump=$dumpPath" } else { $_ } }

if ($Renderer) {
    $setting = "renderer=$($Renderer.ToLowerInvariant())"
    $config = @($config)
    if ($config -match '^\s*renderer\s*=') {
        $config = $config -replace '^\s*renderer\s*=.*$', $setting
    } else {
        $config += $setting
    }
}

$runs = if ($AtWorkRoot -or $Renderer -eq 'vulkan') { Split-Path -Parent $lib } else { Join-Path $lib 'runs' }
$leaf = "$Checkpoint-$(Get-Date -Format 'yyyyMMdd-HHmmssfff')"
$target = Join-Path $runs $leaf
if (Test-Path -LiteralPath $target) { throw "Replay folder already exists at $target" }
$targetSave = Join-Path $target "${name}_data/save/user"
New-Item -ItemType Directory -Path $targetSave -Force | Out-Null
foreach ($file in $required + $optional) {
    $path = Join-Path $runtime $file
    if ($file -in $optional -and -not (Test-Path -LiteralPath $path -PathType Leaf)) { continue }
    $destination = Join-Path $target $file
    if ($ShareBinaries -and ($file -in $required -or $file -eq 'SDL3.dll')) {
        New-Item -ItemType HardLink -Path $destination -Target $path | Out-Null
    } else {
        Copy-Item -LiteralPath $path -Destination $destination
    }
}
$config | Set-Content -LiteralPath (Join-Path $target "$name.ini") -Encoding UTF8
foreach ($file in $saveNames) {
    Copy-Item -LiteralPath (Join-Path $source $file) -Destination (Join-Path $targetSave $file)
}
Write-Output $target
