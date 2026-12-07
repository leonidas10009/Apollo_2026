<#
.SYNOPSIS
    Build the Apollo NSIS installer and portable ZIP from an existing build.

.DESCRIPTION
    This script does not compile, sign, install or deploy anything. It expects
    an already configured build directory with `sunshine` and
    `test_sunshine` built. It produces:

      Apollo-<version>-win64-setup.exe
      Apollo-<version>-win64-portable.zip
      SHA256SUMS-<version>.txt

    The NSIS component policy (Apollo HID opt-in, development-certificate
    guard) comes from the CMake configure step; do not edit the generated
    installer after this script runs.

.PARAMETER BuildDir
    CMake build directory, for example `cmake-build-release`.

.PARAMETER OutputDir
    Artifact directory. Defaults to the sibling `dist` directory. It must not
    point at the live deployment folder (`..\Release`), which is ACL-protected.

.PARAMETER CMake
    CMake executable. Defaults to `cmake` from PATH.

.PARAMETER SkipInstaller
    Do not build/copy the NSIS installer.

.PARAMETER SkipPortable
    Do not build/copy the portable ZIP.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\package-release.ps1 `
      -BuildDir .\cmake-build-release -CMake "C:\msys64\ucrt64\bin\cmake.exe"
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$BuildDir,
    [string]$OutputDir = '',
    [string]$CMake = 'cmake',
    [switch]$SkipInstaller,
    [switch]$SkipPortable
)

$ErrorActionPreference = 'Stop'

$build = (Resolve-Path -LiteralPath $BuildDir).Path
$hostExe = Join-Path $build 'apollo.exe'
$testExe = Join-Path $build 'tests\test_sunshine.exe'
if (-not (Test-Path -LiteralPath $hostExe) -or -not (Test-Path -LiteralPath $testExe)) {
    throw "Build is incomplete: run 'cmake --build $build --target sunshine test_sunshine' first."
}
$versionPath = Join-Path $build 'version'
if (-not (Test-Path -LiteralPath $versionPath)) {
    throw "Version file not found: $versionPath. Build the host first."
}
$rawVersion = (Get-Content -LiteralPath $versionPath -Raw).Trim()
if ($rawVersion -notmatch '^(\d+\.\d+\.\d+)') {
    throw "Unsupported version string in ${versionPath}: '$rawVersion'"
}
$version = $Matches[1]

if (-not $OutputDir) {
    $OutputDir = Join-Path (Split-Path -Parent $PSScriptRoot) '..\dist'
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$OutputDir = (Resolve-Path -LiteralPath $OutputDir).Path

$artifacts = @()

if (-not $SkipInstaller) {
    if (-not (Get-Command makensis.exe -ErrorAction SilentlyContinue)) {
        throw "makensis.exe was not found in PATH. Run this script from the MSYS2 UCRT64 shell or add <msys64>\ucrt64\bin to PATH."
    }
    Write-Host "Building NSIS installer for $version..."
    & $CMake --build $build --target package
    if ($LASTEXITCODE -ne 0) {
        throw "CPack failed with exit code $LASTEXITCODE"
    }
    $builtInstaller = Join-Path $build 'cpack_artifacts\Apollo.exe'
    if (-not (Test-Path -LiteralPath $builtInstaller)) {
        throw "CPack did not produce $builtInstaller"
    }
    $installer = Join-Path $OutputDir "Apollo-$version-win64-setup.exe"
    Copy-Item -LiteralPath $builtInstaller -Destination $installer -Force
    $artifacts += $installer
}

if (-not $SkipPortable) {
    $staging = Join-Path $build "portable-$version"
    $portableRoot = Join-Path $staging 'Apollo'
    if (Test-Path -LiteralPath $staging) {
        Remove-Item -LiteralPath $staging -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $portableRoot | Out-Null
    Write-Host "Installing portable tree for $version..."
    # Match the NSIS package: CPack strips installed binaries (CPACK_STRIP_FILES),
    # and an unstripped dxgi-info.exe alone adds roughly 70 MB to the ZIP.
    & $CMake --install $build --prefix $portableRoot --config Release --strip
    if ($LASTEXITCODE -ne 0) {
        throw "cmake --install failed with exit code $LASTEXITCODE"
    }
    $zip = Join-Path $OutputDir "Apollo-$version-win64-portable.zip"
    if (Test-Path -LiteralPath $zip) {
        Remove-Item -LiteralPath $zip -Force
    }
    Compress-Archive -Path $portableRoot -DestinationPath $zip -CompressionLevel Optimal
    $artifacts += $zip
}

$hashFile = Join-Path $OutputDir "SHA256SUMS-$version.txt"
$lines = foreach ($artifact in $artifacts) {
    $hash = (Get-FileHash -LiteralPath $artifact -Algorithm SHA256).Hash.ToLowerInvariant()
    "{0}  {1}" -f $hash, (Split-Path -Leaf $artifact)
}
Set-Content -LiteralPath $hashFile -Value $lines -Encoding ASCII

Write-Host ''
Write-Host "Release artifacts ($version):"
foreach ($artifact in $artifacts) {
    $item = Get-Item -LiteralPath $artifact
    Write-Host ("  {0}  {1} bytes" -f $item.Name, $item.Length)
}
Write-Host "  $hashFile"
Write-Host ''
Write-Host 'Artifacts are unsigned. Sign the installer/portable ZIP before public distribution.'
