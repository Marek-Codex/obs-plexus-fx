<#
.SYNOPSIS
    Release build for OBS Plexus FX (Rust staticlib + C++17 libobs plugin + fx_check verifier, zero Qt6).
#>
[CmdletBinding()]
param(
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RepoRoot ".build\msvc"

if (-not (Test-Path (Join-Path $RepoRoot ".deps\obs\lib\obs.lib"))) {
    & (Join-Path $PSScriptRoot "bootstrap-deps.ps1")
}

$env:PATH = "$env:USERPROFILE\.cargo\bin;" + $env:PATH
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) { throw "Visual Studio 2022 BuildTools (VCTools) not found." }
$vsDevCmd = Join-Path $vsPath "Common7\Tools\VsDevCmd.bat"

if (-not $SkipTests) {
    Write-Host "[build] Running Rust workspace tests & clippy..."
    cmd /c "cd /d `"$RepoRoot`" && `"$vsDevCmd`" -arch=amd64 -host_arch=amd64 >nul && cargo test --workspace --target x86_64-pc-windows-msvc && cargo clippy --workspace --all-targets -- -D warnings"
    if ($LASTEXITCODE -ne 0) { throw "cargo test/clippy failed" }
}

Write-Host "[build] Building Rust release staticlib (obs-fx-ffi)..."
cmd /c "cd /d `"$RepoRoot`" && `"$vsDevCmd`" -arch=amd64 -host_arch=amd64 >nul && cargo build -p obs-fx-ffi --target x86_64-pc-windows-msvc --release"
if ($LASTEXITCODE -ne 0) { throw "cargo build failed" }

$cmakeExe = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$ninjaExe = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
if (-not (Test-Path $cmakeExe)) { $cmakeExe = "cmake" }
if (-not (Test-Path $ninjaExe)) { $ninjaExe = "ninja" }

Write-Host "[build] Configuring CMake (Ninja + MSVC)..."
cmd /c "`"$vsDevCmd`" -arch=amd64 -host_arch=amd64 >nul && `"$cmakeExe`" -S `"$RepoRoot`" -B `"$BuildDir`" -G Ninja -DCMAKE_MAKE_PROGRAM=`"$ninjaExe`" -DCMAKE_BUILD_TYPE=Release"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

Write-Host "[build] Compiling obs-plexus-fx.dll and fx_check.exe..."
cmd /c "`"$vsDevCmd`" -arch=amd64 -host_arch=amd64 >nul && `"$cmakeExe`" --build `"$BuildDir`" --target obs-plexus-fx fx_check --parallel"
if ($LASTEXITCODE -ne 0) { throw "CMake build failed" }

$dll = Join-Path $BuildDir "obs-plexus-fx.dll"
if (-not (Test-Path $dll)) { throw "Expected DLL missing: $dll" }
$item = Get-Item $dll
Write-Host ("[build] SUCCESS -> {0} ({1:N0} bytes)" -f $item.FullName, $item.Length)
