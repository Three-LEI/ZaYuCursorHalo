param(
    [string]$Version = "1.0.0",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if (-not $SkipBuild) {
    & cmd.exe /c "scripts\build-win7-x86.cmd"
    if ($LASTEXITCODE -ne 0) {
        throw "Win7 build/gate/tests failed."
    }
}

$exe = Join-Path $root "dist\ZaYuCursorHalo.exe"
if (-not (Test-Path -LiteralPath $exe)) {
    throw "Missing $exe"
}

$releaseDir = Join-Path $root "release"
$stage = Join-Path $releaseDir "ZaYuCursorHalo-v$Version-win7-x86"
$zip = Join-Path $releaseDir "ZaYuCursorHalo-v$Version-win7-x86-portable.zip"
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Copy-Item -LiteralPath $exe -Destination (Join-Path $stage "ZaYuCursorHalo.exe")
$tests = Join-Path $root "dist\ZaYuCursorHaloTests.exe"
if (Test-Path -LiteralPath $tests) {
    Copy-Item -LiteralPath $tests -Destination (Join-Path $stage "ZaYuCursorHaloTests.exe")
}
foreach ($file in @("README.md", "BUILD.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md")) {
    Copy-Item -LiteralPath (Join-Path $root $file) -Destination (Join-Path $stage $file)
}
Copy-Item -LiteralPath (Join-Path $root "docs") -Destination (Join-Path $stage "docs") -Recurse

Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip -CompressionLevel Optimal
$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
$size = (Get-Item -LiteralPath $zip).Length

Write-Host ""
Write-Host "Portable package: $zip"
Write-Host "SHA256:           $hash"
Write-Host ("Size:             {0:N0} bytes" -f $size)
Write-Host "Use scripts\build-installer.ps1 for the Inno Setup installer."
