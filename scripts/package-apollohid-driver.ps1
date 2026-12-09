<#
.SYNOPSIS
    Build and package Apollo HID from its private driver repository.

.DESCRIPTION
    Rebuilds the UMDF2 package from the Apollo HID source repository using its
    production control-interface ACL, validates it, then adds Apollo's
    install/uninstall scripts and nefcon tool. The driver binaries are never
    copied from Apollo's legacy src_assets package snapshot.

.PARAMETER DriverRepo
    Apollo HID source repository. Defaults to the sibling `apollo HID` folder.

.PARAMETER BuildDir
    Existing MSVC + WDK CMake build directory, absolute or relative to
    DriverRepo. Defaults to cmake-build-apollo-hid-msvc-acl.

.PARAMETER CMake
    CMake executable used to rebuild apollohid_package.

.PARAMETER OutputDir
    Destination directory. Defaults to Apollo's dist directory.
#>
[CmdletBinding()]
param(
    [string]$DriverRepo = '',
    [string]$BuildDir = 'cmake-build-apollo-hid-msvc-acl',
    [string]$CMake = 'cmake',
    [string]$OutputDir = ''
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$workspaceRoot = Split-Path -Parent (Split-Path -Parent $repoRoot)
if (-not $DriverRepo) {
    $DriverRepo = Join-Path $workspaceRoot 'apollo HID'
}
$DriverRepo = (Resolve-Path -LiteralPath $DriverRepo).Path

if ([IO.Path]::IsPathRooted($BuildDir)) {
    $driverBuild = [IO.Path]::GetFullPath($BuildDir)
} else {
    $driverBuild = [IO.Path]::GetFullPath((Join-Path $DriverRepo $BuildDir))
}
$cachePath = Join-Path $driverBuild 'CMakeCache.txt'
if (-not (Test-Path -LiteralPath $cachePath -PathType Leaf)) {
    throw "CMake build directory is not configured: $driverBuild. Configure it with MSVC, WDK, APOLLO_HID_BUILD_DRIVER=ON and APOLLO_HID_PRODUCTION_ACL=ON."
}
$cache = Get-Content -LiteralPath $cachePath -Raw
$homeMatch = [regex]::Match($cache, '(?m)^CMAKE_HOME_DIRECTORY:INTERNAL=(.+)$')
$configuredRoot = if ($homeMatch.Success) { [IO.Path]::GetFullPath($homeMatch.Groups[1].Value) } else { '' }
if (-not $configuredRoot -or -not $configuredRoot.Equals($DriverRepo, [StringComparison]::OrdinalIgnoreCase)) {
    throw "Build directory '$driverBuild' is not configured from the requested Apollo HID repository '$DriverRepo'."
}
if ($cache -notmatch '(?m)^APOLLO_HID_BUILD_DRIVER:BOOL=ON\r?$') {
    throw 'The Apollo HID build must have APOLLO_HID_BUILD_DRIVER=ON.'
}
if ($cache -notmatch '(?m)^APOLLO_HID_PRODUCTION_ACL:BOOL=ON\r?$') {
    throw 'The release driver must be built with APOLLO_HID_PRODUCTION_ACL=ON.'
}

Write-Host "Building Apollo HID driver from $DriverRepo..."
& $CMake --build $driverBuild --target apollohid_package --config Release
if ($LASTEXITCODE -ne 0) {
    throw "Apollo HID driver build failed with exit code $LASTEXITCODE"
}

$packageDir = Join-Path $driverBuild 'driver\package'
$checker = Join-Path $DriverRepo 'scripts\check-driver-package.ps1'
if (-not (Test-Path -LiteralPath $checker -PathType Leaf)) {
    throw "Driver package checker was not found: $checker"
}
& $checker -PackageDir $packageDir -ProductionAcl

# Sign the freshly rebuilt binaries without installing them or changing trust
# stores. The private repo's release signer verifies the signatures and creates
# the catalog after the DLLs have been signed.
$signer = Join-Path $DriverRepo 'scripts\sign-release.ps1'
if (-not (Test-Path -LiteralPath $signer -PathType Leaf)) {
    throw "Driver package signer was not found: $signer"
}
$certificateStore = 'Cert:\CurrentUser\My'
$developmentCertificate = Get-ChildItem $certificateStore |
    Where-Object { $_.Subject -like 'CN=Apollo HID*Development' -and $_.HasPrivateKey } |
    Sort-Object NotAfter -Descending |
    Select-Object -First 1
if ($null -eq $developmentCertificate) {
    $certificateStore = 'Cert:\LocalMachine\My'
    $developmentCertificate = Get-ChildItem $certificateStore |
        Where-Object { $_.Subject -like 'CN=Apollo HID*Development' -and $_.HasPrivateKey } |
        Sort-Object NotAfter -Descending |
        Select-Object -First 1
}
if ($null -eq $developmentCertificate) {
    throw 'No Apollo HID development signing certificate with a private key exists in CurrentUser\My or LocalMachine\My.'
}
$signOutputDir = Join-Path ([IO.Path]::GetTempPath()) "apollohid-signing-$([Guid]::NewGuid().ToString('N'))"
try {
    & $signer -PackageDir $packageDir `
        -CertificateThumbprint $developmentCertificate.Thumbprint `
        -MachineStore:($certificateStore -eq 'Cert:\LocalMachine\My') `
        -OutputDir $signOutputDir
} finally {
    if (Test-Path -LiteralPath $signOutputDir) {
        Remove-Item -LiteralPath $signOutputDir -Recurse -Force
    }
}

$driverHeader = Join-Path $DriverRepo 'include\apollo\hid\version.hpp'
$hostHeader = Join-Path $repoRoot 'libs\apollo-hid\include\apollo\hid\version.hpp'
$driverInf = Join-Path $packageDir 'apollohid.inf'
$installScript = Join-Path $repoRoot 'src_assets\windows\drivers\apollohid\install.bat'
$uninstallScript = Join-Path $repoRoot 'src_assets\windows\drivers\apollohid\uninstall.bat'
$nefcon = Join-Path $repoRoot 'src_assets\windows\drivers\sudovda\nefconc.exe'
$required = @(
    $driverHeader,
    $hostHeader,
    $driverInf,
    (Join-Path $packageDir 'apollohid.cat'),
    (Join-Path $packageDir 'apollohid_umdf.dll'),
    (Join-Path $packageDir 'apollo_xusb360.dll'),
    $installScript,
    $uninstallScript,
    $nefcon
)
foreach ($file in $required) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "Apollo HID release package is missing a required source/build file: $file"
    }
}

$headerText = Get-Content -LiteralPath $driverHeader -Raw
if ($headerText -notmatch '(?m)^#define APOLLO_HID_VERSION_STRING "([\d.]+)"\r?$') {
    throw "Apollo HID client/core version is missing from $driverHeader"
}
$driverClientVersion = $Matches[1]
$hostHeaderText = Get-Content -LiteralPath $hostHeader -Raw
if ($hostHeaderText -notmatch '(?m)^#define APOLLO_HID_VERSION_STRING "([\d.]+)"\r?$') {
    throw "Apollo HID client/core version is missing from $hostHeader"
}
$hostClientVersion = $Matches[1]
if ($driverClientVersion -ne $hostClientVersion) {
    throw "Private driver client/core version ($driverClientVersion) does not match Apollo's vendored client/core ($hostClientVersion)."
}
if ($headerText -notmatch '(?m)^#define APOLLO_HID_DRIVER_VERSION_STRING "([\d.]+)"\r?$') {
    throw "Apollo HID driver version is missing from $driverHeader"
}
$driverVersion = $Matches[1]
$infText = Get-Content -LiteralPath $driverInf -Raw
if ($infText -notmatch '(?im)^\s*DriverVer\s*=\s*[^,\r\n]+,\s*([\d.]+)\s*$') {
    throw "Apollo HID INF has no valid DriverVer: $driverInf"
}
if ($Matches[1] -ne $driverVersion) {
    throw "Private repo version ($driverVersion) does not match built INF version ($($Matches[1]))."
}

$packageFiles = @(
    'apollohid.inf',
    'apollohid.cat',
    'apollohid_umdf.dll',
    'apollo_xusb360.dll'
)
foreach ($dllName in @('apollohid_umdf.dll', 'apollo_xusb360.dll')) {
    $dllPath = Join-Path $packageDir $dllName
    $dllVersion = (Get-Item -LiteralPath $dllPath).VersionInfo.FileVersion.Trim()
    if ($dllVersion -ne $driverVersion) {
        throw "Built $dllName version ($dllVersion) does not match private repo version ($driverVersion)."
    }
}

$staging = Join-Path ([IO.Path]::GetTempPath()) "apollohid-package-$([Guid]::NewGuid().ToString('N'))"
if (-not $OutputDir) {
    $OutputDir = Join-Path $repoRoot 'dist'
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$OutputDir = (Resolve-Path -LiteralPath $OutputDir).Path
$driverZip = Join-Path $OutputDir 'Apollo-HID-Driver-win64.zip'
$checksumFile = Join-Path $OutputDir 'SHA256SUMS-Apollo-HID-Driver.txt'
$releaseManifest = Join-Path $OutputDir 'Apollo-HID-Driver-release.json'

try {
    New-Item -ItemType Directory -Force -Path $staging | Out-Null
    foreach ($fileName in $packageFiles) {
        Copy-Item -LiteralPath (Join-Path $packageDir $fileName) -Destination $staging
    }
    Export-Certificate -Cert $developmentCertificate `
        -FilePath (Join-Path $staging 'apollohid-dev.cer') -Force | Out-Null
    Copy-Item -LiteralPath $installScript -Destination $staging
    Copy-Item -LiteralPath $uninstallScript -Destination $staging
    Copy-Item -LiteralPath $nefcon -Destination $staging

    Set-Content -LiteralPath (Join-Path $staging 'VERSION') -Value $driverVersion -Encoding ASCII
    $manifestFiles = $packageFiles + @('apollohid-dev.cer', 'VERSION', 'install.bat', 'uninstall.bat', 'nefconc.exe')
    $manifestLines = foreach ($fileName in $manifestFiles) {
        $hash = (Get-FileHash -LiteralPath (Join-Path $staging $fileName) -Algorithm SHA256).Hash.ToLowerInvariant()
        "$hash  $fileName"
    }
    Set-Content -LiteralPath (Join-Path $staging 'SHA256SUMS.txt') -Value $manifestLines -Encoding ASCII

    $readme = @"
# Apollo HID driver $driverVersion (Windows x64)

This package was built from the Apollo HID source repository at:
$DriverRepo

The host client/core remains integrated in Apollo. Install this driver only if
you select `gamepad_driver = apollohid`. Close Apollo before installing or
uninstalling the driver.

## Install

Run `install.bat` from an elevated Command Prompt. This development-signed
package requires the explicit command `install.bat --allow-dev-cert`, which
imports the package certificate into the local machine trust stores.

## Uninstall

Run `uninstall.bat` from an elevated Command Prompt. Removing the driver does
not uninstall Apollo or prevent its host service from starting.

Verify the archive with the release asset `SHA256SUMS-Apollo-HID-Driver.txt`;
verify the extracted package files with `SHA256SUMS.txt`.
"@
    Set-Content -LiteralPath (Join-Path $staging 'README.md') -Value $readme -Encoding UTF8

    if (Test-Path -LiteralPath $driverZip) {
        Remove-Item -LiteralPath $driverZip -Force
    }
    Compress-Archive -Path (Join-Path $staging '*') -DestinationPath $driverZip -CompressionLevel Optimal
    $driverHash = (Get-FileHash -LiteralPath $driverZip -Algorithm SHA256).Hash.ToLowerInvariant()
    Set-Content -LiteralPath $checksumFile -Value "$driverHash  Apollo-HID-Driver-win64.zip" -Encoding ASCII
    $manifest = [ordered]@{
        schema_version = 1
        driver_version = $driverVersion
        package_file = 'Apollo-HID-Driver-win64.zip'
        package_sha256 = $driverHash
        package_size = (Get-Item -LiteralPath $driverZip).Length
    }
    Set-Content -LiteralPath $releaseManifest -Value ($manifest | ConvertTo-Json) -Encoding ASCII
} finally {
    if (Test-Path -LiteralPath $staging) {
        Remove-Item -LiteralPath $staging -Recurse -Force
    }
}

Write-Host "Packaged Apollo HID $driverVersion from private repository: $driverZip"
Write-Host "Release manifest: $releaseManifest"
Write-Output $driverZip
