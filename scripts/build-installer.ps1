param(
    [string]$Version = "1.0.0",
    [string]$IsccPath = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

& cmd.exe /c "scripts\build-win7-x86.cmd"
if ($LASTEXITCODE -ne 0) {
    throw "Win7 build, compatibility gate, or unit tests failed."
}

$exe = Join-Path $root "dist\ZaYuCursorHalo.exe"
if (-not (Test-Path -LiteralPath $exe)) {
    throw "Missing $exe"
}

if (-not $IsccPath) {
    $IsccPath = $env:INNO_SETUP_ISCC
}
if (-not $IsccPath) {
    $candidates = @(
        (Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"),
        (Join-Path ${env:ProgramFiles} "Inno Setup 6\ISCC.exe"),
        (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"),
        (Join-Path $root "tools\innosetup\ISCC.exe")
    )
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate)) {
            $IsccPath = $candidate
            break
        }
    }
}
if (-not $IsccPath -or -not (Test-Path -LiteralPath $IsccPath)) {
    throw "ISCC.exe not found. Install Inno Setup 6.2+ or pass -IsccPath <path>."
}
$iscc = (Resolve-Path -LiteralPath $IsccPath).Path

$releaseDir = Join-Path $root "release"
if (-not (Test-Path -LiteralPath $releaseDir)) {
    New-Item -ItemType Directory -Path $releaseDir -Force | Out-Null
}

$script = Join-Path $root "installer\ZaYuCursorHalo.iss"
& $iscc "/DMyAppVersion=$Version" "/DSourceDir=$root\dist" "/DOutputDir=$releaseDir" $script
if ($LASTEXITCODE -ne 0) {
    throw "Inno Setup compile failed."
}

$installer = Join-Path $releaseDir "ZaYuCursorHalo-Setup-$Version-win7-x86.exe"
if (-not (Test-Path -LiteralPath $installer)) {
    throw "Installer was not created: $installer"
}
$hash = (Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash
$size = (Get-Item -LiteralPath $installer).Length

Write-Host ""
Write-Host "Installer: $installer"
Write-Host "Size:      $size bytes"
Write-Host "SHA256:    $hash"
Write-Host "The installer is per-user (no administrator required) and targets Windows 7 SP1+."
