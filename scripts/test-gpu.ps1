<#
.SYNOPSIS
    Runs headless real-D3D11 libobs verification (fx_check.exe) against obs-plexus-fx.dll and data\.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RepoRoot ".build\msvc"
$Exe = Join-Path $BuildDir "fx_check.exe"
$Dll = Join-Path $BuildDir "obs-plexus-fx.dll"
$Data = Join-Path $RepoRoot "data"

if (-not (Test-Path $Exe) -or -not (Test-Path $Dll)) {
    throw "Missing fx_check.exe or obs-plexus-fx.dll. Run scripts\build.ps1 first."
}

$ObsRoot = if ($env:OBS_ROOT) { $env:OBS_ROOT } else { "C:\Program Files\obs-studio" }
$env:OBS_ROOT = $ObsRoot
$env:PATH = "$ObsRoot\bin\64bit;$env:PATH"

& $Exe $Dll $Data
exit $LASTEXITCODE
