<#
.SYNOPSIS
    Builds, GPU-verifies, PE-audits, and packages OBS Plexus FX (OBS 33+ flattened ZIP + Inno Setup 6 installer + SHA256SUMS.txt).
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [switch]$SkipGpuTest
)

$ErrorActionPreference = "Stop"
$Version = "1.0.0"
$Root = Split-Path -Parent $PSScriptRoot
$DistDir = Join-Path $Root "dist"
$StageRoot = Join-Path $DistDir "stage"
$PluginStage = Join-Path $StageRoot "obs-plexus-fx"
$LocaleStage = Join-Path $PluginStage "data\locale"
$ShadersStage = Join-Path $PluginStage "data\shaders"
$ExamplesStage = Join-Path $ShadersStage "examples"
$BuildDll = Join-Path $Root ".build\msvc\obs-plexus-fx.dll"

if (-not $SkipBuild) {
    Write-Host "==> Building release artifacts..."
    & (Join-Path $Root "scripts\build.ps1")
    if ($LASTEXITCODE -ne 0) { throw "Build failed" }
}
if (-not (Test-Path $BuildDll)) { throw "Missing built DLL at $BuildDll" }

if (-not $SkipGpuTest) {
    Write-Host "==> Running headless D3D11 libobs GPU verification..."
    & (Join-Path $Root "scripts\test-gpu.ps1")
    if ($LASTEXITCODE -ne 0) { throw "GPU verification failed" }
}

if (Test-Path $DistDir) {
    Remove-Item -Recurse -Force $DistDir
}
New-Item -ItemType Directory -Force -Path $PluginStage, $LocaleStage, $ShadersStage, $ExamplesStage | Out-Null

Copy-Item -Path $BuildDll -Destination (Join-Path $PluginStage "obs-plexus-fx.dll") -Force
Copy-Item -Path (Join-Path $Root "data\locale\en-US.ini") -Destination (Join-Path $LocaleStage "en-US.ini") -Force
Copy-Item -Path (Join-Path $Root "data\shaders\*.effect") -Destination $ShadersStage -Force
if (Test-Path (Join-Path $Root "data\shaders\examples")) {
    Copy-Item -Path (Join-Path $Root "data\shaders\examples\*.shader") -Destination $ExamplesStage -Force
}
Copy-Item -Path (Join-Path $Root "LICENSE") -Destination (Join-Path $StageRoot "LICENSE") -Force

$StagedShaders = Get-ChildItem -Path $ShadersStage -Filter "*.effect" -File
if ($StagedShaders.Count -ne 7) {
    throw "Expected 7 staged .effect shaders, found $($StagedShaders.Count)"
}
$StagedExamples = Get-ChildItem -Path $ExamplesStage -Filter "*.shader" -File -ErrorAction SilentlyContinue
Write-Host "    Staged $($StagedShaders.Count) HLSL .effect shaders and $($StagedExamples.Count) example .shader templates."

# PE export / import audit
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$dumpbin = Get-ChildItem -Path (Join-Path $vsPath "VC\Tools\MSVC") -Recurse -Filter "dumpbin.exe" -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match "Hostx64\\x64\\dumpbin\.exe$" } |
    Select-Object -First 1 -ExpandProperty FullName

if ($dumpbin) {
    Write-Host "==> Auditing PE exports and imports..."
    $DllPath = Join-Path $PluginStage "obs-plexus-fx.dll"
    $Exports = & $dumpbin /NOLOGO /EXPORTS $DllPath
    $RequiredExports = @(
        "obs_module_set_pointer",
        "obs_module_ver",
        "obs_module_load",
        "obs_module_unload",
        "obs_module_set_locale",
        "obs_module_free_locale",
        "obs_module_get_string",
        "obs_module_author",
        "obs_module_name",
        "obs_module_description"
    )
    foreach ($sym in $RequiredExports) {
        if (-not ($Exports | Select-String -SimpleMatch $sym)) {
            throw "Missing required export in obs-plexus-fx.dll: $sym"
        }
    }
    Write-Host "    Verified $($RequiredExports.Count)/$($RequiredExports.Count) required OBS exports."

    $Forbidden = @("VCRUNTIME140D.dll", "ucrtbased.dll", "Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll", "Qt6Svg.dll")
    $Imports = & $dumpbin /NOLOGO /DEPENDENTS $DllPath
    foreach ($bad in $Forbidden) {
        if ($Imports | Select-String -SimpleMatch $bad) {
            throw "Forbidden DLL dependency '$bad' found in obs-plexus-fx.dll"
        }
    }
    Write-Host "    Verified 0 forbidden DLL imports (zero Qt6, zero debug CRT)."
} else {
    Write-Warning "dumpbin.exe not found; skipping PE audit."
}

Write-Host "==> Creating portable zip..."
$ZipPath = Join-Path $DistDir "obs-plexus-fx-$Version-windows-x64.zip"
Compress-Archive -Path $PluginStage, (Join-Path $StageRoot "LICENSE") -DestinationPath $ZipPath -CompressionLevel Optimal

Write-Host "==> Compiling Inno Setup 6 installer..."
$Iscc = @(
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $Iscc) { throw "Inno Setup 6 (ISCC.exe) not found." }
& $Iscc "/DAppVersion=$Version" "/DStageRoot=$StageRoot" "/DOutputDir=$DistDir" (Join-Path $PSScriptRoot "obs-plexus-fx.iss")
if ($LASTEXITCODE -ne 0) { throw "ISCC failed" }

if (Test-Path $StageRoot) { Remove-Item -Recurse -Force $StageRoot }

Write-Host "==> Writing SHA256SUMS.txt..."
$SumFile = Join-Path $DistDir "SHA256SUMS.txt"
Get-ChildItem -Path $DistDir -File | Where-Object { $_.Name -ne "SHA256SUMS.txt" } | Sort-Object Name | ForEach-Object {
    $hash = (Get-FileHash -Path $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $($_.Name)"
} | Set-Content -Path $SumFile -Encoding ASCII

Write-Host "==> Packaging complete:"
Get-ChildItem -Path $DistDir -File | Sort-Object Name | ForEach-Object {
    Write-Host ("    {0} ({1:N0} bytes)" -f $_.Name, $_.Length)
}
